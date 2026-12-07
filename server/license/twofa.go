package main

// Admin two-factor authentication handlers.
//
// Login is two-step when 2FA is enrolled (dashboard enrollment or
// HELIUM_LICENSE_ADMIN_TOTP_SECRET): the password step issues a short-lived
// "pending2fa" session that cannot access the admin API; POST
// /admin/login/2fa with a TOTP or recovery code upgrades it to a full
// session. With HELIUM_LICENSE_REQUIRE_2FA=1 and no enrollment, the
// password step issues an "enroll" session that can only reach the
// security endpoints until enrollment is confirmed.

import (
	"errors"
	"net/http"
	"strings"
	"time"
)

const (
	sessionScopeFull    = "full"
	sessionScopePending = "pending2fa"
	sessionScopeEnroll  = "enroll"

	pending2FATTL    = 5 * time.Minute
	enrollSessionTTL = 15 * time.Minute
	pendingEnrollTTL = 10 * time.Minute
)

// twoFactorState snapshots the effective 2FA configuration.
type twoFactorState struct {
	enabled        bool
	envProvisioned bool
	secret         string
	recoveryLeft   int
	enrolledAt     int64
}

func (s *server) twoFactorState() twoFactorState {
	st := twoFactorState{envProvisioned: s.cfg.AdminTOTPSecret != ""}
	s.store.view(func(d *storeData) {
		if d.Admin2FA != nil {
			st.recoveryLeft = len(d.Admin2FA.RecoveryHashes)
			st.enrolledAt = d.Admin2FA.EnrolledAt
			if d.Admin2FA.Enabled {
				st.enabled = true
				st.secret = d.Admin2FA.Secret
			}
		}
	})
	if st.envProvisioned {
		st.enabled = true
		st.secret = s.cfg.AdminTOTPSecret
	}
	return st
}

// verifySecondFactor checks a TOTP or recovery code and atomically records
// consumption (replay watermark / recovery-code removal) plus audit detail.
// It returns false for any invalid, replayed, or already-used code.
func (s *server) verifySecondFactor(code string) bool {
	state := s.twoFactorState()
	if !state.enabled {
		return false
	}
	now := s.now()
	normalized := normalizeDigits(code)
	// A 6-digit numeric code is TOTP; anything else is tried as a
	// recovery code.
	if len(normalized) == totpDigits && isAllDigits(normalized) {
		step, ok := verifyTOTP(state.secret, normalized, now)
		if !ok {
			return false
		}
		accepted := false
		err := s.store.mutate(func(d *storeData) error {
			if d.Admin2FA == nil {
				d.Admin2FA = &Admin2FA{}
			}
			if step <= d.Admin2FA.LastUsedStep {
				return nil // replay
			}
			d.Admin2FA.LastUsedStep = step
			accepted = true
			return nil
		})
		return err == nil && accepted
	}
	accepted := false
	err := s.store.mutate(func(d *storeData) error {
		if consumeRecoveryCodeLocked(d, code) {
			accepted = true
			auditLocked(d, now, "admin", "admin.2fa_recovery_used", "")
		}
		return nil
	})
	return err == nil && accepted
}

func isAllDigits(s string) bool {
	for _, r := range s {
		if r < '0' || r > '9' {
			return false
		}
	}
	return len(s) > 0
}

func (s *server) setSessionCookie(w http.ResponseWriter, r *http.Request, scope string, ttl time.Duration) (string, error) {
	cookieValue, csrf, err := s.makeSession(scope, ttl)
	if err != nil {
		return "", err
	}
	http.SetCookie(w, &http.Cookie{
		Name:     sessionCookie,
		Value:    cookieValue,
		Path:     "/",
		HttpOnly: true,
		SameSite: http.SameSiteLaxMode,
		Secure:   requestIsHTTPS(r),
		MaxAge:   int(ttl.Seconds()),
	})
	return csrf, nil
}

type login2FARequest struct {
	Code string `json:"code"`
}

// handleAdminLogin2FA completes a pending login with the second factor.
func (s *server) handleAdminLogin2FA(w http.ResponseWriter, r *http.Request) {
	if !s.loginLimiter.allow(s.clientIP(r)) {
		writeError(w, http.StatusTooManyRequests, "rate_limited")
		return
	}
	sess, ok := s.parseSession(r)
	if !ok || sess.Scope != sessionScopePending {
		writeError(w, http.StatusUnauthorized, "two_factor_not_pending")
		return
	}
	if !s.checkCSRF(w, r, sess) {
		return
	}
	var req login2FARequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if !s.verifySecondFactor(req.Code) {
		time.Sleep(250 * time.Millisecond)
		s.audit("admin", "admin.login_2fa_failed", "ip="+s.clientIP(r))
		writeError(w, http.StatusUnauthorized, "invalid_code")
		return
	}
	csrf, err := s.setSessionCookie(w, r, sessionScopeFull, sessionTTL)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	s.audit("admin", "admin.login", "ip="+s.clientIP(r)+" 2fa=ok")
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "csrf_token": csrf})
}

// --- security settings API (تنظیمات امنیت) ---

func (s *server) adminSecurityStatus(w http.ResponseWriter, r *http.Request) {
	st := s.twoFactorState()
	writeJSON(w, http.StatusOK, map[string]any{
		"ok":                       true,
		"two_factor_enabled":       st.enabled,
		"two_factor_required":      s.cfg.Require2FA,
		"env_provisioned":          st.envProvisioned,
		"recovery_codes_remaining": st.recoveryLeft,
		"enrolled_at":              st.enrolledAt,
	})
}

type twoFactorActionRequest struct {
	Password string `json:"password"`
	Code     string `json:"code"`
}

// admin2FAEnroll starts (or restarts) enrollment: verifies the password
// (plus the current code when already enrolled), stores a pending secret,
// and returns it once with the otpauth URI and QR matrix for display.
func (s *server) admin2FAEnroll(w http.ResponseWriter, r *http.Request) {
	var req twoFactorActionRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if !s.checkAdminPassword(req.Password) {
		time.Sleep(250 * time.Millisecond)
		writeError(w, http.StatusUnauthorized, "invalid_credentials")
		return
	}
	st := s.twoFactorState()
	if st.envProvisioned {
		writeError(w, http.StatusConflict, "env_provisioned")
		return
	}
	if st.enabled && !s.verifySecondFactor(req.Code) {
		time.Sleep(250 * time.Millisecond)
		writeError(w, http.StatusUnauthorized, "invalid_code")
		return
	}
	secret, err := generateTOTPSecret()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	now := s.now()
	err = s.store.mutate(func(d *storeData) error {
		if d.Admin2FA == nil {
			d.Admin2FA = &Admin2FA{}
		}
		d.Admin2FA.PendingSecret = secret
		d.Admin2FA.PendingExpires = now + int64(pendingEnrollTTL.Seconds())
		auditLocked(d, now, "admin", "admin.2fa_enroll_started", "")
		return nil
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	uri := otpauthURI(secret)
	matrix, err := qrEncode(uri)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	// The secret is returned only here, during enrollment.
	writeJSON(w, http.StatusOK, map[string]any{
		"ok":          true,
		"secret":      secret,
		"otpauth_uri": uri,
		"qr_rows":     qrMatrixRows(matrix),
	})
}

// admin2FAConfirm activates the pending enrollment after a valid code and
// returns one-time recovery codes (shown once, stored hashed).
func (s *server) admin2FAConfirm(w http.ResponseWriter, r *http.Request) {
	var req twoFactorActionRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	now := s.now()
	var pending string
	var expires int64
	s.store.view(func(d *storeData) {
		if d.Admin2FA != nil {
			pending = d.Admin2FA.PendingSecret
			expires = d.Admin2FA.PendingExpires
		}
	})
	if pending == "" || expires <= now {
		writeError(w, http.StatusBadRequest, "no_pending_enrollment")
		return
	}
	step, ok := verifyTOTP(pending, req.Code, now)
	if !ok {
		time.Sleep(250 * time.Millisecond)
		s.audit("admin", "admin.2fa_confirm_failed", "ip="+s.clientIP(r))
		writeError(w, http.StatusUnauthorized, "invalid_code")
		return
	}
	plain, hashes, err := generateRecoveryCodes()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	err = s.store.mutate(func(d *storeData) error {
		if d.Admin2FA == nil || d.Admin2FA.PendingSecret != pending ||
			d.Admin2FA.PendingExpires <= now {
			return errNotFound
		}
		d.Admin2FA.Enabled = true
		d.Admin2FA.Secret = pending
		d.Admin2FA.PendingSecret = ""
		d.Admin2FA.PendingExpires = 0
		d.Admin2FA.RecoveryHashes = hashes
		d.Admin2FA.LastUsedStep = step
		d.Admin2FA.EnrolledAt = now
		auditLocked(d, now, "admin", "admin.2fa_enabled", "")
		return nil
	})
	if errors.Is(err, errNotFound) {
		writeError(w, http.StatusBadRequest, "no_pending_enrollment")
		return
	}
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	resp := map[string]any{"ok": true, "recovery_codes": plain}
	// A forced-enrollment session is upgraded to a full session now.
	if sess, ok := s.parseSession(r); ok && sess.Scope == sessionScopeEnroll {
		csrf, err := s.setSessionCookie(w, r, sessionScopeFull, sessionTTL)
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		resp["csrf_token"] = csrf
	}
	writeJSON(w, http.StatusOK, resp)
}

// admin2FADisable turns 2FA off; requires password + current code.
func (s *server) admin2FADisable(w http.ResponseWriter, r *http.Request) {
	var req twoFactorActionRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if s.twoFactorState().envProvisioned {
		writeError(w, http.StatusConflict, "env_provisioned")
		return
	}
	if !s.checkAdminPassword(req.Password) {
		time.Sleep(250 * time.Millisecond)
		writeError(w, http.StatusUnauthorized, "invalid_credentials")
		return
	}
	if !s.verifySecondFactor(req.Code) {
		time.Sleep(250 * time.Millisecond)
		writeError(w, http.StatusUnauthorized, "invalid_code")
		return
	}
	now := s.now()
	err := s.store.mutate(func(d *storeData) error {
		d.Admin2FA = nil
		auditLocked(d, now, "admin", "admin.2fa_disabled", "")
		return nil
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

// admin2FARegenerateRecovery replaces recovery codes; requires password +
// current code. New codes are shown once.
func (s *server) admin2FARegenerateRecovery(w http.ResponseWriter, r *http.Request) {
	var req twoFactorActionRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if !s.twoFactorState().enabled {
		writeError(w, http.StatusBadRequest, "two_factor_not_enabled")
		return
	}
	if !s.checkAdminPassword(req.Password) {
		time.Sleep(250 * time.Millisecond)
		writeError(w, http.StatusUnauthorized, "invalid_credentials")
		return
	}
	if !s.verifySecondFactor(req.Code) {
		time.Sleep(250 * time.Millisecond)
		writeError(w, http.StatusUnauthorized, "invalid_code")
		return
	}
	plain, hashes, err := generateRecoveryCodes()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	now := s.now()
	err = s.store.mutate(func(d *storeData) error {
		if d.Admin2FA == nil {
			d.Admin2FA = &Admin2FA{}
		}
		d.Admin2FA.RecoveryHashes = hashes
		auditLocked(d, now, "admin", "admin.2fa_recovery_regenerated", "")
		return nil
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "recovery_codes": plain})
}

func isSecurityPath(path string) bool {
	return path == "security" || strings.HasPrefix(path, "security/")
}
