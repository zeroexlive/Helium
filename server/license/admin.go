package main

import (
	"crypto/hmac"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"errors"
	"net/http"
	"net/url"
	"sort"
	"strconv"
	"strings"
	"time"
)

// --- admin session ---
//
// Cookie value: base64url(payloadJSON) "." base64url(HMAC-SHA256(secret,
// payload)). Payload carries expiry and the CSRF token. The cookie is
// HttpOnly + SameSite=Lax (+ Secure when the request arrived over HTTPS).

const sessionCookie = "helium_admin_session"
const sessionTTL = 12 * time.Hour

type sessionPayload struct {
	Exp   int64  `json:"exp"`
	CSRF  string `json:"csrf"`
	Scope string `json:"scope,omitempty"` // full | pending2fa | enroll | affiliate
	// Affiliate sessions only:
	AffiliateID string `json:"affiliate_id,omitempty"`
	Version     int64  `json:"version,omitempty"`
}

func (s *server) makeSession(scope string, ttl time.Duration) (cookieValue, csrf string, err error) {
	csrf, err = randomToken(32)
	if err != nil {
		return "", "", err
	}
	if scope == "" {
		scope = sessionScopeFull
	}
	payload, err := json.Marshal(sessionPayload{
		Exp:   s.cfg.Now().Add(ttl).Unix(),
		CSRF:  csrf,
		Scope: scope,
	})
	if err != nil {
		return "", "", err
	}
	return s.signSessionPayload(payload), csrf, nil
}

func (s *server) signSessionPayload(payload []byte) string {
	mac := hmac.New(sha256.New, s.sessionSecret)
	mac.Write(payload)
	return base64.RawURLEncoding.EncodeToString(payload) + "." +
		base64.RawURLEncoding.EncodeToString(mac.Sum(nil))
}

func (s *server) parseSession(r *http.Request) (sessionPayload, bool) {
	p, ok := s.parseSessionCookie(r, sessionCookie)
	// An affiliate session value copied into the admin cookie name
	// must never authenticate as admin.
	if !ok || p.Scope == sessionScopeAffiliate || p.AffiliateID != "" {
		return sessionPayload{}, false
	}
	return p, true
}

func (s *server) parseSessionCookie(r *http.Request, name string) (sessionPayload, bool) {
	var p sessionPayload
	cookie, err := r.Cookie(name)
	if err != nil || cookie.Value == "" {
		return p, false
	}
	parts := strings.Split(cookie.Value, ".")
	if len(parts) != 2 {
		return p, false
	}
	payload, err := base64.RawURLEncoding.DecodeString(parts[0])
	if err != nil {
		return p, false
	}
	sig, err := base64.RawURLEncoding.DecodeString(parts[1])
	if err != nil {
		return p, false
	}
	mac := hmac.New(sha256.New, s.sessionSecret)
	mac.Write(payload)
	if !hmac.Equal(sig, mac.Sum(nil)) {
		return p, false
	}
	if err := json.Unmarshal(payload, &p); err != nil {
		return p, false
	}
	if p.Exp <= s.now() || p.CSRF == "" {
		return p, false
	}
	return p, true
}

func requestIsHTTPS(r *http.Request) bool {
	if r.TLS != nil {
		return true
	}
	return strings.EqualFold(r.Header.Get("X-Forwarded-Proto"), "https")
}

func (s *server) checkAdminPassword(password string) bool {
	if password == "" {
		return false
	}
	if s.cfg.AdminPasswordHash != "" && verifyPasswordHash(s.cfg.AdminPasswordHash, password) {
		return true
	}
	if s.cfg.AdminToken != "" && constantTimeStringEqual(password, s.cfg.AdminToken) {
		return true
	}
	if s.cfg.Dev && s.cfg.AdminPasswordHash == "" && s.cfg.AdminToken == "" {
		return constantTimeStringEqual(password, "admin")
	}
	return false
}

func (s *server) handleAdminPage(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.Header().Set("Cache-Control", "no-store")
	w.Header().Set("Content-Security-Policy",
		"default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(dashboardHTML))
}

type loginRequest struct {
	Password string `json:"password"`
}

func (s *server) handleAdminLogin(w http.ResponseWriter, r *http.Request) {
	if !s.loginLimiter.allow(s.clientIP(r)) {
		writeError(w, http.StatusTooManyRequests, "rate_limited")
		return
	}
	var req loginRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if !s.checkAdminPassword(req.Password) {
		// Small fixed delay blunts online guessing on top of rate limit.
		time.Sleep(250 * time.Millisecond)
		s.audit("admin", "admin.login_failed", "ip="+s.clientIP(r))
		writeError(w, http.StatusUnauthorized, "invalid_credentials")
		return
	}
	state := s.twoFactorState()
	if state.enabled {
		// Password accepted; a second factor is still required. The
		// pending session cannot access the admin API.
		csrf, err := s.setSessionCookie(w, r, sessionScopePending, pending2FATTL)
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		s.audit("admin", "admin.login_2fa_pending", "ip="+s.clientIP(r))
		writeJSON(w, http.StatusOK, map[string]any{
			"ok": true, "two_factor_required": true, "csrf_token": csrf,
		})
		return
	}
	if s.cfg.Require2FA {
		// Enrollment is mandatory before any admin API access.
		csrf, err := s.setSessionCookie(w, r, sessionScopeEnroll, enrollSessionTTL)
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		s.audit("admin", "admin.login_enroll_required", "ip="+s.clientIP(r))
		writeJSON(w, http.StatusOK, map[string]any{
			"ok": true, "enrollment_required": true, "csrf_token": csrf,
		})
		return
	}
	csrf, err := s.setSessionCookie(w, r, sessionScopeFull, sessionTTL)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	s.audit("admin", "admin.login", "ip="+s.clientIP(r))
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "csrf_token": csrf})
}

func (s *server) handleAdminLogout(w http.ResponseWriter, r *http.Request) {
	// Logout is a mutation: require CSRF when a session exists. Without a
	// session it is a harmless no-op that still clears the cookie.
	if sess, ok := s.parseSession(r); ok {
		if !s.checkCSRF(w, r, sess) {
			return
		}
		s.audit("admin", "admin.logout", "")
	}
	http.SetCookie(w, &http.Cookie{
		Name:     sessionCookie,
		Value:    "",
		Path:     "/",
		HttpOnly: true,
		SameSite: http.SameSiteLaxMode,
		Secure:   requestIsHTTPS(r),
		MaxAge:   -1,
	})
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

func (s *server) handleAdminMe(w http.ResponseWriter, r *http.Request) {
	sess, ok := s.parseSession(r)
	if !ok {
		writeJSON(w, http.StatusOK, map[string]any{"ok": true, "authenticated": false})
		return
	}
	switch sess.Scope {
	case sessionScopePending:
		writeJSON(w, http.StatusOK, map[string]any{
			"ok": true, "authenticated": false, "two_factor_required": true,
			"csrf_token": sess.CSRF,
		})
	case sessionScopeEnroll:
		writeJSON(w, http.StatusOK, map[string]any{
			"ok": true, "authenticated": false, "enrollment_required": true,
			"csrf_token": sess.CSRF,
		})
	default:
		writeJSON(w, http.StatusOK, map[string]any{
			"ok": true, "authenticated": true, "csrf_token": sess.CSRF,
			"two_factor_enabled": s.twoFactorState().enabled,
		})
	}
}

func (s *server) checkCSRF(w http.ResponseWriter, r *http.Request, sess sessionPayload) bool {
	token := r.Header.Get("X-CSRF-Token")
	if token == "" || !constantTimeStringEqual(token, sess.CSRF) {
		writeError(w, http.StatusForbidden, "csrf_failed")
		return false
	}
	// Defense in depth: if an Origin header is present it must match Host.
	if origin := r.Header.Get("Origin"); origin != "" {
		if u, err := url.Parse(origin); err != nil || u.Host != r.Host {
			writeError(w, http.StatusForbidden, "csrf_failed")
			return false
		}
	}
	return true
}

func (s *server) audit(actor, action, detail string) {
	now := s.now()
	_ = s.store.mutate(func(d *storeData) error {
		auditLocked(d, now, actor, action, detail)
		return nil
	})
}

// --- admin JSON API ---

func (s *server) handleAdminAPI(w http.ResponseWriter, r *http.Request) {
	sess, ok := s.parseSession(r)
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	if r.Method != http.MethodGet && r.Method != http.MethodHead {
		if !s.checkCSRF(w, r, sess) {
			return
		}
	}
	path := strings.TrimPrefix(r.URL.Path, "/admin/api/")
	parts := strings.Split(strings.Trim(path, "/"), "/")
	if sess.Scope == sessionScopePending {
		writeError(w, http.StatusUnauthorized, "two_factor_required")
		return
	}
	if sess.Scope == sessionScopeEnroll && !isSecurityPath(path) {
		writeError(w, http.StatusForbidden, "enrollment_required")
		return
	}

	switch {
	case path == "security" && r.Method == http.MethodGet:
		s.adminSecurityStatus(w, r)
	case path == "security/2fa/enroll" && r.Method == http.MethodPost:
		s.admin2FAEnroll(w, r)
	case path == "security/2fa/confirm" && r.Method == http.MethodPost:
		s.admin2FAConfirm(w, r)
	case path == "security/2fa/disable" && r.Method == http.MethodPost:
		s.admin2FADisable(w, r)
	case path == "security/2fa/recovery" && r.Method == http.MethodPost:
		s.admin2FARegenerateRecovery(w, r)
	case path == "stats" && r.Method == http.MethodGet:
		s.adminStats(w, r)
	case path == "businesses" && r.Method == http.MethodGet:
		s.adminBusinesses(w, r)
	case len(parts) == 2 && parts[0] == "businesses" && r.Method == http.MethodGet:
		s.adminBusinessDetail(w, r, parts[1])
	case path == "licenses" && r.Method == http.MethodGet:
		s.adminLicenses(w, r)
	case path == "licenses" && r.Method == http.MethodPost:
		s.adminCreateLicense(w, r)
	case len(parts) == 3 && parts[0] == "licenses" && r.Method == http.MethodPost:
		s.adminLicenseAction(w, r, parts[1], parts[2])
	case path == "activations" && r.Method == http.MethodGet:
		s.adminActivations(w, r)
	case path == "trial-claims" && r.Method == http.MethodGet:
		s.adminTrialClaims(w, r)
	case len(parts) == 3 && parts[0] == "trial-claims" && parts[2] == "reset" && r.Method == http.MethodPost:
		s.adminResetTrialClaim(w, r, parts[1])
	case path == "notifications" && r.Method == http.MethodGet:
		s.adminNotifications(w, r)
	case path == "notifications" && r.Method == http.MethodPost:
		s.adminCreateNotification(w, r)
	case len(parts) == 3 && parts[0] == "notifications" && r.Method == http.MethodPost:
		s.adminNotificationAction(w, r, parts[1], parts[2])
	case path == "affiliates" && r.Method == http.MethodGet:
		s.adminAffiliates(w, r)
	case path == "affiliates" && r.Method == http.MethodPost:
		s.adminCreateAffiliate(w, r)
	case len(parts) == 3 && parts[0] == "affiliates" && r.Method == http.MethodPost:
		s.adminAffiliateAction(w, r, parts[1], parts[2])
	case path == "commissions" && r.Method == http.MethodGet:
		s.adminCommissions(w, r)
	case len(parts) == 3 && parts[0] == "commissions" && r.Method == http.MethodPost:
		s.adminCommissionAction(w, r, parts[1], parts[2])
	case len(parts) == 3 && parts[0] == "businesses" && parts[2] == "affiliate" && r.Method == http.MethodPost:
		s.adminBusinessAffiliate(w, r, parts[1])
	case path == "audit" && r.Method == http.MethodGet:
		s.adminAudit(w, r)
	default:
		writeError(w, http.StatusNotFound, "not_found")
	}
}

func pagination(r *http.Request) (limit, offset int) {
	limit = 100
	if v, err := strconv.Atoi(r.URL.Query().Get("limit")); err == nil && v > 0 {
		limit = v
	}
	if limit > 500 {
		limit = 500
	}
	if v, err := strconv.Atoi(r.URL.Query().Get("offset")); err == nil && v > 0 {
		offset = v
	}
	return limit, offset
}

func pageSlice[T any](in []T, limit, offset int) []T {
	if offset >= len(in) {
		return []T{}
	}
	end := offset + limit
	if end > len(in) {
		end = len(in)
	}
	return in[offset:end]
}

func (s *server) adminStats(w http.ResponseWriter, r *http.Request) {
	now := s.now()
	stats := map[string]any{"ok": true, "server_time": now, "public_key": s.pubB64}
	s.store.view(func(d *storeData) {
		var licActive, licRevoked, licDisabled, trials, notifActive int
		var licActivePaid, licActiveTrial int
		var seen24h, seen7d int
		for _, l := range d.Licenses {
			switch l.Status {
			case "active":
				licActive++
				if l.Kind == "trial" {
					licActiveTrial++
				} else {
					licActivePaid++
				}
			case "revoked":
				licRevoked++
			case "disabled":
				licDisabled++
			}
			if l.Kind == "trial" {
				trials++
			}
		}
		for _, b := range d.Businesses {
			if b.LastSeen >= now-86400 {
				seen24h++
			}
			if b.LastSeen >= now-7*86400 {
				seen7d++
			}
		}
		for _, n := range d.Notifications {
			if n.Active {
				notifActive++
			}
		}
		stats["businesses"] = len(d.Businesses)
		stats["businesses_seen_24h"] = seen24h
		stats["businesses_seen_7d"] = seen7d
		stats["licenses"] = len(d.Licenses)
		stats["licenses_active"] = licActive
		stats["licenses_revoked"] = licRevoked
		stats["licenses_disabled"] = licDisabled
		stats["trials"] = trials
		stats["activations"] = len(d.Activations)
		stats["trial_claims"] = len(d.TrialClaims)
		claimsActive := 0
		for _, c := range d.TrialClaims {
			if effectiveTrialClaimStatus(c, now) == "active" {
				claimsActive++
			}
		}
		stats["trial_claims_active"] = claimsActive
		stats["notifications_active"] = notifActive
		stats["notifications"] = len(d.Notifications)
		stats["affiliates"] = len(d.Affiliates)
		var commPending, commPaid int64
		for _, c := range d.Commissions {
			if c.Status == "pending" || c.Status == "approved" {
				commPending += c.AmountMinor
			}
			if c.Status == "paid" {
				commPaid += c.AmountMinor
			}
		}
		stats["commissions_pending_minor"] = commPending
		stats["commissions_paid_minor"] = commPaid
		stats["licenses_active_paid"] = licActivePaid
		stats["licenses_active_trial"] = licActiveTrial
		// Daily series for the overview charts: one bucket per UTC day for
		// the last 365 days (oldest first, today last). The dashboard
		// aggregates these into Jalali months client-side, so bucketing
		// here stays timezone-simple and exact.
		const days = 365
		todayStart := now - now%86400
		type dayBucket struct {
			Day         int64 `json:"day"`
			Businesses  int   `json:"businesses"`
			Licenses    int   `json:"licenses"`
			Activations int   `json:"activations"`
			Trials      int   `json:"trials"`
		}
		series := make([]dayBucket, days)
		for i := range series {
			series[i].Day = todayStart - int64(days-1-i)*86400
		}
		bucket := func(ts int64) int {
			if ts <= 0 {
				return -1
			}
			idx := days - 1 - int((todayStart-ts)/86400)
			if ts > todayStart+86399 || idx < 0 || idx >= days {
				return -1
			}
			return idx
		}
		for _, b := range d.Businesses {
			if i := bucket(b.FirstSeen); i >= 0 {
				series[i].Businesses++
			}
		}
		for _, l := range d.Licenses {
			if i := bucket(l.CreatedAt); i >= 0 {
				series[i].Licenses++
			}
		}
		for _, a := range d.Activations {
			if i := bucket(a.IssuedAt); i >= 0 {
				series[i].Activations++
			}
		}
		for _, c := range d.TrialClaims {
			if i := bucket(c.ClaimedAt); i >= 0 {
				series[i].Trials++
			}
		}
		stats["series_daily"] = series
		// Latest audit events for the overview activity table.
		type activity struct {
			At     int64  `json:"at"`
			Action string `json:"action"`
			Detail string `json:"detail,omitempty"`
		}
		entries := make([]*AuditEntry, len(d.Audit))
		copy(entries, d.Audit)
		sort.SliceStable(entries, func(i, j int) bool { return entries[i].At > entries[j].At })
		recent := make([]activity, 0, 10)
		for _, e := range entries {
			if len(recent) >= 10 {
				break
			}
			recent = append(recent, activity{At: e.At, Action: e.Action, Detail: e.Detail})
		}
		stats["recent_activity"] = recent
	})
	writeJSON(w, http.StatusOK, stats)
}

func businessMatches(b *Business, q string) bool {
	if q == "" {
		return true
	}
	hay := strings.ToLower(strings.Join([]string{
		b.ID, b.DeviceID, b.BusinessFingerprint, b.Name, b.OwnerName,
		b.Username, b.Phone, b.TaxID, b.Address, b.Status, b.LicenseID,
		b.DeviceFingerprint, strings.Join(b.DeviceSignals, " "),
		strings.Join(b.BusinessIdentityHashes, " "),
	}, " "))
	return strings.Contains(hay, q)
}

func (s *server) adminBusinesses(w http.ResponseWriter, r *http.Request) {
	q := strings.ToLower(strings.TrimSpace(r.URL.Query().Get("q")))
	limit, offset := pagination(r)
	var all []*Business
	s.store.view(func(d *storeData) {
		for _, b := range sortedBusinesses(d.Businesses) {
			if businessMatches(b, q) {
				cp := *b
				all = append(all, &cp)
			}
		}
	})
	if all == nil {
		all = []*Business{}
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "businesses": pageSlice(all, limit, offset),
	})
}

func (s *server) adminBusinessDetail(w http.ResponseWriter, r *http.Request, id string) {
	var biz *Business
	var acts []*Activation
	var lics []*License
	s.store.view(func(d *storeData) {
		if b := findBusinessByID(d, id); b != nil {
			cp := *b
			biz = &cp
			for _, a := range d.Activations {
				if a.BusinessID == id || a.BusinessFingerprint == b.BusinessFingerprint {
					ac := *a
					acts = append(acts, &ac)
					if l := findLicenseByID(d, a.LicenseID); l != nil {
						lc := *l
						lc.CodeHash = "" // never expose hashes to the dashboard
						lics = append(lics, &lc)
					}
				}
			}
		}
	})
	if biz == nil {
		writeError(w, http.StatusNotFound, "not_found")
		return
	}
	if acts == nil {
		acts = []*Activation{}
	}
	if lics == nil {
		lics = []*License{}
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "business": biz, "activations": acts, "licenses": lics,
	})
}

type licenseOut struct {
	License
	ActivationsCount int    `json:"activations_count"`
	LatestExpiresAt  int64  `json:"latest_expires_at,omitempty"`
	AffiliateName    string `json:"affiliate_name,omitempty"`
	// CreatorType: "admin" | "affiliate" | "system" (trial).
	CreatorType string `json:"creator_type"`
	CreatorName string `json:"creator_name"`
}

func licenseViews(d *storeData) []licenseOut {
	out := []licenseOut{}
	for _, l := range d.Licenses {
		cp := *l
		cp.CodeHash = "" // hash only in store, never sent to dashboard
		acts := activationsForLicense(d, l.ID)
		var latest int64
		for _, a := range acts {
			if a.ExpiresAt > latest {
				latest = a.ExpiresAt
			}
		}
		v := licenseOut{License: cp, ActivationsCount: len(acts), LatestExpiresAt: latest}
		if a := findAffiliateByID(d, l.AffiliateID); a != nil {
			v.AffiliateName = a.Name
		}
		switch {
		case l.CreatedByAffiliateID != "":
			v.CreatorType = "affiliate"
			v.CreatorName = "همکار فروش"
			if a := findAffiliateByID(d, l.CreatedByAffiliateID); a != nil {
				v.CreatorName = a.Name
			}
		case l.Kind == "trial":
			v.CreatorType = "system"
			v.CreatorName = "سامانه"
		default:
			v.CreatorType = "admin"
			v.CreatorName = "مدیر"
		}
		out = append(out, v)
	}
	sort.Slice(out, func(i, j int) bool { return out[i].CreatedAt > out[j].CreatedAt })
	return out
}

func (s *server) adminLicenses(w http.ResponseWriter, r *http.Request) {
	limit, offset := pagination(r)
	affiliateID := strings.TrimSpace(r.URL.Query().Get("affiliate_id"))
	creator := strings.TrimSpace(r.URL.Query().Get("creator"))
	var all []licenseOut
	s.store.view(func(d *storeData) {
		for _, v := range licenseViews(d) {
			if affiliateID != "" && v.AffiliateID != affiliateID &&
				v.CreatedByAffiliateID != affiliateID {
				continue
			}
			if creator != "" && v.CreatorType != creator {
				continue
			}
			all = append(all, v)
		}
	})
	if all == nil {
		all = []licenseOut{}
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "licenses": pageSlice(all, limit, offset),
	})
}

type createLicenseRequest struct {
	Plan           string `json:"plan"`
	DurationDays   int    `json:"duration_days"`
	MaxActivations int    `json:"max_activations"`
	Note           string `json:"note"`
	AffiliateID    string `json:"affiliate_id"`
	PriceMinor     int64  `json:"price_minor"`
}

// normalizeCreateLicenseRequest applies the shared admin/affiliate
// license-creation defaults and bounds. Note is the client/buyer note.
func normalizeCreateLicenseRequest(req *createLicenseRequest) bool {
	req.Plan = strings.TrimSpace(req.Plan)
	if req.Plan == "" {
		req.Plan = "pro"
	}
	if len(req.Plan) > 64 || len(req.Note) > 500 {
		return false
	}
	if req.DurationDays == 0 {
		req.DurationDays = 365
	}
	if req.DurationDays < 1 || req.DurationDays > 36500 {
		return false
	}
	if req.MaxActivations == 0 {
		req.MaxActivations = 1
	}
	if req.MaxActivations < 1 || req.MaxActivations > 10000 {
		return false
	}
	req.AffiliateID = strings.TrimSpace(req.AffiliateID)
	if req.PriceMinor < 0 || req.PriceMinor > 1_000_000_000_000_000 {
		return false
	}
	return true
}

func (s *server) adminCreateLicense(w http.ResponseWriter, r *http.Request) {
	var req createLicenseRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if !normalizeCreateLicenseRequest(&req) {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	code, err := generateLicenseCode()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	now := s.now()
	var created License
	err = s.store.mutate(func(d *storeData) error {
		if req.AffiliateID != "" && findAffiliateByID(d, req.AffiliateID) == nil {
			return errInvalidRequest
		}
		lic := &License{
			ID:             nextID(d, "lic"),
			CodeHash:       hashCode(code),
			CodeHint:       code[len(code)-4:],
			Plan:           req.Plan,
			Kind:           "paid",
			DurationDays:   req.DurationDays,
			MaxActivations: req.MaxActivations,
			Status:         "active",
			Note:           strings.TrimSpace(req.Note),
			AffiliateID:    req.AffiliateID,
			PriceMinor:     req.PriceMinor,
			CreatedAt:      now,
			UpdatedAt:      now,
		}
		d.Licenses = append(d.Licenses, lic)
		auditLocked(d, now, "admin", "license.create",
			"license="+lic.ID+" plan="+lic.Plan)
		created = *lic
		created.CodeHash = ""
		return nil
	})
	if errors.Is(err, errInvalidRequest) {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	// The plaintext code is returned exactly once, here. Only its hash is
	// stored, so it cannot be recovered later.
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "license": created, "code": code,
	})
}

type extendRequest struct {
	Days int `json:"days"`
}

// applyLicenseActionLocked performs revoke/disable/enable/extend for
// admin and affiliate actors alike (revoke cancels pending commissions).
func applyLicenseActionLocked(d *storeData, now int64, lic *License, action string, days int, actor string) error {
	switch action {
	case "revoke":
		lic.Status = "revoked"
		cancelPendingCommissionsLocked(d, now, lic.ID, actor)
	case "disable":
		if lic.Status != "revoked" {
			lic.Status = "disabled"
		}
	case "enable":
		if lic.Status == "disabled" {
			lic.Status = "active"
		}
	case "extend":
		if days < 1 || days > 36500 {
			return errInvalidRequest
		}
		acts := activationsForLicense(d, lic.ID)
		if len(acts) == 0 {
			lic.DurationDays += days
		} else {
			for _, a := range acts {
				a.ExpiresAt += int64(days) * 86400
			}
		}
	default:
		return errNotFound
	}
	lic.UpdatedAt = now
	auditLocked(d, now, actor, "license."+action, "license="+lic.ID)
	return nil
}

func (s *server) adminLicenseAction(w http.ResponseWriter, r *http.Request, id, action string) {
	var req extendRequest
	// Body is optional for revoke/disable/enable.
	if r.ContentLength > 0 {
		if !decodeJSON(w, r, &req) {
			return
		}
	}
	now := s.now()
	var updated License
	err := s.store.mutate(func(d *storeData) error {
		lic := findLicenseByID(d, id)
		if lic == nil {
			return errNotFound
		}
		if err := applyLicenseActionLocked(d, now, lic, action, req.Days, "admin"); err != nil {
			return err
		}
		updated = *lic
		updated.CodeHash = ""
		return nil
	})
	if errors.Is(err, errNotFound) {
		writeError(w, http.StatusNotFound, "not_found")
		return
	}
	if errors.Is(err, errInvalidRequest) {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "license": updated})
}

var errNotFound = errors.New("not_found")

func (s *server) adminActivations(w http.ResponseWriter, r *http.Request) {
	limit, offset := pagination(r)
	type actOut struct {
		Activation
		Plan   string `json:"plan"`
		Kind   string `json:"kind"`
		Status string `json:"status"`
	}
	all := []actOut{}
	s.store.view(func(d *storeData) {
		for _, a := range d.Activations {
			out := actOut{Activation: *a, Status: "unknown"}
			if l := findLicenseByID(d, a.LicenseID); l != nil {
				out.Plan, out.Kind = l.Plan, l.Kind
				out.Status = l.Status
				if l.Status == "active" && a.ExpiresAt <= s.now() {
					out.Status = "expired"
				}
			}
			all = append(all, out)
		}
	})
	sort.Slice(all, func(i, j int) bool { return all[i].IssuedAt > all[j].IssuedAt })
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "activations": pageSlice(all, limit, offset),
	})
}

func (s *server) adminNotifications(w http.ResponseWriter, r *http.Request) {
	limit, offset := pagination(r)
	all := []*Notification{}
	s.store.view(func(d *storeData) {
		for _, n := range d.Notifications {
			cp := *n
			all = append(all, &cp)
		}
	})
	sort.Slice(all, func(i, j int) bool { return all[i].CreatedAt > all[j].CreatedAt })
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "notifications": pageSlice(all, limit, offset),
	})
}

type createNotificationRequest struct {
	Title       string `json:"title"`
	Body        string `json:"body"`
	URL         string `json:"url"`
	TargetType  string `json:"target_type"`
	TargetValue string `json:"target_value"`
	ExpiresAt   int64  `json:"expires_at"`
}

func (s *server) adminCreateNotification(w http.ResponseWriter, r *http.Request) {
	var req createNotificationRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	req.Title = strings.TrimSpace(req.Title)
	req.Body = strings.TrimSpace(req.Body)
	req.URL = strings.TrimSpace(req.URL)
	req.TargetType = strings.TrimSpace(req.TargetType)
	req.TargetValue = strings.TrimSpace(req.TargetValue)
	if req.TargetType == "" {
		req.TargetType = "broadcast"
	}
	switch req.TargetType {
	case "broadcast":
		req.TargetValue = ""
	case "fingerprint", "device", "business":
		if req.TargetValue == "" || len(req.TargetValue) > 256 {
			writeError(w, http.StatusBadRequest, "invalid_request")
			return
		}
	default:
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	if req.Title == "" || len(req.Title) > 200 || len(req.Body) > 4000 {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	if req.URL != "" {
		u, err := url.Parse(req.URL)
		if err != nil || (u.Scheme != "http" && u.Scheme != "https") || u.Host == "" {
			writeError(w, http.StatusBadRequest, "invalid_request")
			return
		}
	}
	now := s.now()
	var created Notification
	err := s.store.mutate(func(d *storeData) error {
		n := &Notification{
			ID:          nextID(d, "ntf"),
			Title:       req.Title,
			Body:        req.Body,
			URL:         req.URL,
			TargetType:  req.TargetType,
			TargetValue: req.TargetValue,
			Active:      true,
			CreatedAt:   now,
			ExpiresAt:   req.ExpiresAt,
		}
		d.Notifications = append(d.Notifications, n)
		auditLocked(d, now, "admin", "notification.create",
			"notification="+n.ID+" target="+n.TargetType)
		created = *n
		return nil
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "notification": created})
}

func (s *server) adminNotificationAction(w http.ResponseWriter, r *http.Request, id, action string) {
	now := s.now()
	var updated Notification
	err := s.store.mutate(func(d *storeData) error {
		for _, n := range d.Notifications {
			if n.ID != id {
				continue
			}
			switch action {
			case "deactivate":
				n.Active = false
			case "activate":
				n.Active = true
			default:
				return errNotFound
			}
			auditLocked(d, now, "admin", "notification."+action, "notification="+n.ID)
			updated = *n
			return nil
		}
		return errNotFound
	})
	if errors.Is(err, errNotFound) {
		writeError(w, http.StatusNotFound, "not_found")
		return
	}
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "notification": updated})
}

func (s *server) adminAudit(w http.ResponseWriter, r *http.Request) {
	limit, offset := pagination(r)
	all := []*AuditEntry{}
	s.store.view(func(d *storeData) {
		for i := len(d.Audit) - 1; i >= 0; i-- {
			cp := *d.Audit[i]
			all = append(all, &cp)
		}
	})
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "audit": pageSlice(all, limit, offset),
	})
}

// --- trial claims (anti-cheat) ---

func trialClaimMatches(c *TrialClaim, q string) bool {
	if q == "" {
		return true
	}
	hay := strings.ToLower(strings.Join([]string{
		c.ID, c.DeviceID, c.BusinessFingerprint, c.DeviceFingerprint,
		c.LicenseID, c.Status,
		strings.Join(c.DeviceSignals, " "),
		strings.Join(c.BusinessIdentityHashes, " "),
	}, " "))
	return strings.Contains(hay, q)
}

func (s *server) adminTrialClaims(w http.ResponseWriter, r *http.Request) {
	q := strings.ToLower(strings.TrimSpace(r.URL.Query().Get("q")))
	limit, offset := pagination(r)
	now := s.now()
	all := []*TrialClaim{}
	s.store.view(func(d *storeData) {
		for _, c := range d.TrialClaims {
			if !trialClaimMatches(c, q) {
				continue
			}
			cp := *c
			cp.Status = effectiveTrialClaimStatus(c, now)
			cp.DeviceSignals = append([]string{}, c.DeviceSignals...)
			cp.BusinessIdentityHashes = append([]string{}, c.BusinessIdentityHashes...)
			all = append(all, &cp)
		}
	})
	sort.Slice(all, func(i, j int) bool { return all[i].ClaimedAt > all[j].ClaimedAt })
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "trial_claims": pageSlice(all, limit, offset),
	})
}

// adminResetTrialClaim marks a claim reset so a new trial may be claimed
// (legitimate hardware change). The old trial license is disabled so the
// previous install does not keep write access alongside the new trial.
func (s *server) adminResetTrialClaim(w http.ResponseWriter, r *http.Request, id string) {
	now := s.now()
	var updated TrialClaim
	err := s.store.mutate(func(d *storeData) error {
		for _, c := range d.TrialClaims {
			if c.ID != id {
				continue
			}
			c.Status = "reset"
			if lic := findLicenseByID(d, c.LicenseID); lic != nil && lic.Status == "active" {
				lic.Status = "disabled"
				lic.UpdatedAt = now
			}
			auditLocked(d, now, "admin", "trial.reset", "claim="+c.ID+" license="+c.LicenseID)
			updated = *c
			updated.DeviceSignals = append([]string{}, c.DeviceSignals...)
			updated.BusinessIdentityHashes = append([]string{}, c.BusinessIdentityHashes...)
			return nil
		}
		return errNotFound
	})
	if errors.Is(err, errNotFound) {
		writeError(w, http.StatusNotFound, "not_found")
		return
	}
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "trial_claim": updated})
}
