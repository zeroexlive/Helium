package main

import (
	"crypto/rand"
	"encoding/json"
	"errors"
	"net/http"
	"sort"
	"strings"
	"time"
)

// --- affiliates (sales partners) ---
//
// The admin registers affiliates with a commission rate and a referral
// code, and receives a generated username/password pair exactly once to
// send to the affiliate manually (no email/SMS sending exists). The
// affiliate signs in at /affiliate with a separate session cookie and
// sees only their own referred businesses and commission ledger.

const affiliateCookie = "helium_affiliate_session"
const sessionScopeAffiliate = "affiliate"

var (
	errUsernameTaken  = errors.New("username_taken")
	errCodeTaken      = errors.New("referral_code_taken")
	errHasRecords     = errors.New("has_records")
	errDurationLimit  = errors.New("duration_limit")
	errPlanNotAllowed = errors.New("plan_not_allowed")
	errPriceBelowMin  = errors.New("price_below_minimum")
	errMonthlyCap     = errors.New("monthly_cap_reached")
)

func findAffiliateByID(d *storeData, id string) *Affiliate {
	for _, a := range d.Affiliates {
		if a.ID == id {
			return a
		}
	}
	return nil
}

func findAffiliateByUsername(d *storeData, username string) *Affiliate {
	for _, a := range d.Affiliates {
		if strings.EqualFold(a.Username, username) {
			return a
		}
	}
	return nil
}

func findAffiliateByCode(d *storeData, code string) *Affiliate {
	code = strings.TrimSpace(code)
	if code == "" {
		return nil
	}
	for _, a := range d.Affiliates {
		if strings.EqualFold(a.ReferralCode, code) {
			return a
		}
	}
	return nil
}

func validUsername(u string) bool {
	if len(u) < 3 || len(u) > 64 {
		return false
	}
	for _, c := range u {
		if !(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' ||
			c >= '0' && c <= '9' || c == '.' || c == '_' || c == '-') {
			return false
		}
	}
	return true
}

func validReferralCode(c string) bool {
	if len(c) < 3 || len(c) > 32 {
		return false
	}
	for _, r := range c {
		if !(r >= 'a' && r <= 'z' || r >= 'A' && r <= 'Z' ||
			r >= '0' && r <= '9' || r == '_' || r == '-') {
			return false
		}
	}
	return true
}

func generateAffiliatePassword() (string, error) {
	const alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghjkmnpqrstuvwxyz23456789"
	buf := make([]byte, 20)
	if _, err := rand.Read(buf); err != nil {
		return "", err
	}
	chars := make([]byte, 20)
	for i, b := range buf {
		chars[i] = alphabet[int(b)%len(alphabet)]
	}
	// Grouped for copy/paste and manual sending: xxxxx-xxxxx-xxxxx-xxxxx
	return string(chars[0:5]) + "-" + string(chars[5:10]) + "-" +
		string(chars[10:15]) + "-" + string(chars[15:20]), nil
}

func generateReferralCode(d *storeData) (string, error) {
	for i := 0; i < 50; i++ {
		buf := make([]byte, 6)
		if _, err := rand.Read(buf); err != nil {
			return "", err
		}
		chars := make([]byte, 6)
		for j, b := range buf {
			chars[j] = codeAlphabet[int(b)%len(codeAlphabet)]
		}
		code := "HEL-" + string(chars)
		if findAffiliateByCode(d, code) == nil {
			return code, nil
		}
	}
	return "", errors.New("cannot generate referral code")
}

// attributeBusinessLocked applies first-touch attribution: a valid
// referral code from an active affiliate wins only while the business
// is unattributed; afterwards client-supplied codes never change it.
func attributeBusinessLocked(d *storeData, biz *Business, code string, now int64) {
	if biz == nil || biz.AffiliateID != "" {
		return
	}
	if a := findAffiliateByCode(d, code); a != nil && a.Active {
		biz.AffiliateID = a.ID
		biz.AffiliateAt = now
	}
}

// createCommissionLocked records the commission for a new paid
// activation. License-assigned affiliate takes precedence over the
// business's first-touch affiliate. Idempotent per activation: a
// retry/heartbeat/re-activation of the same activation never doubles.
func createCommissionLocked(d *storeData, now int64, lic *License, act *Activation, biz *Business) {
	if lic.Kind != "paid" || lic.PriceMinor <= 0 {
		return
	}
	for _, c := range d.Commissions {
		if c.ActivationID == act.ID {
			return
		}
	}
	affiliateID := lic.AffiliateID
	if affiliateID == "" && biz != nil {
		affiliateID = biz.AffiliateID
	}
	if affiliateID == "" {
		return
	}
	a := findAffiliateByID(d, affiliateID)
	if a == nil {
		return
	}
	// Attribute the business too when it had none (license assignment).
	if biz != nil && biz.AffiliateID == "" {
		biz.AffiliateID = a.ID
		biz.AffiliateAt = now
	}
	amount := lic.PriceMinor * int64(a.CommissionBps) / 10000
	c := &Commission{
		ID:           nextID(d, "com"),
		AffiliateID:  a.ID,
		LicenseID:    lic.ID,
		ActivationID: act.ID,
		PriceMinor:   lic.PriceMinor,
		RateBps:      a.CommissionBps,
		AmountMinor:  amount,
		Status:       "pending",
		CreatedAt:    now,
		UpdatedAt:    now,
	}
	if biz != nil {
		c.BusinessID = biz.ID
	}
	d.Commissions = append(d.Commissions, c)
	auditLocked(d, now, "system", "commission.create",
		"commission="+c.ID+" affiliate="+a.ID+" license="+lic.ID)
}

// cancelPendingCommissionsLocked runs when a license is revoked:
// pending entries are cancelled, paid entries stay (with a note).
func cancelPendingCommissionsLocked(d *storeData, now int64, licenseID, actor string) {
	for _, c := range d.Commissions {
		if c.LicenseID != licenseID {
			continue
		}
		switch c.Status {
		case "pending":
			c.Status = "cancelled"
			c.Note = "مجوز لغو شد"
			c.UpdatedAt = now
			auditLocked(d, now, actor, "commission.cancel",
				"commission="+c.ID+" license="+licenseID+" reason=revoke")
		case "paid":
			if !strings.Contains(c.Note, "لغو") {
				c.Note = strings.TrimSpace(c.Note + " مجوز پس از پرداخت لغو شد؛ پرداخت انجام‌شده باقی ماند")
				c.UpdatedAt = now
			}
		}
	}
}

type affiliateTotals struct {
	Businesses     int   `json:"businesses"`
	ActiveLicenses int   `json:"active_licenses"`
	EarnedMinor    int64 `json:"earned_minor"`
	PendingMinor   int64 `json:"pending_minor"`
	ApprovedMinor  int64 `json:"approved_minor"`
	PaidMinor      int64 `json:"paid_minor"`
}

func affiliateTotalsFor(d *storeData, affiliateID string, now int64) affiliateTotals {
	var t affiliateTotals
	for _, b := range d.Businesses {
		if b.AffiliateID == affiliateID {
			t.Businesses++
		}
	}
	seenLic := map[string]bool{}
	for _, a := range d.Activations {
		biz := findBusinessByID(d, a.BusinessID)
		if biz == nil || biz.AffiliateID != affiliateID {
			continue
		}
		lic := findLicenseByID(d, a.LicenseID)
		if lic != nil && lic.Kind == "paid" && lic.Status == "active" &&
			a.ExpiresAt > now && !seenLic[lic.ID+biz.ID] {
			seenLic[lic.ID+biz.ID] = true
			t.ActiveLicenses++
		}
	}
	for _, c := range d.Commissions {
		if c.AffiliateID != affiliateID {
			continue
		}
		switch c.Status {
		case "pending":
			t.PendingMinor += c.AmountMinor
			t.EarnedMinor += c.AmountMinor
		case "approved":
			t.ApprovedMinor += c.AmountMinor
			t.EarnedMinor += c.AmountMinor
		case "paid":
			t.PaidMinor += c.AmountMinor
			t.EarnedMinor += c.AmountMinor
		}
	}
	return t
}

type affiliateOut struct {
	ID            string `json:"id"`
	Name          string `json:"name"`
	Username      string `json:"username"`
	Email         string `json:"email,omitempty"`
	Phone         string `json:"phone,omitempty"`
	CommissionBps int    `json:"commission_bps"`
	ReferralCode  string `json:"referral_code"`
	Active        bool   `json:"active"`
	// License-creation limits (0/empty = unlimited/all plans).
	MaxDurationDays   int             `json:"max_duration_days"`
	AllowedPlans      []string        `json:"allowed_plans"`
	MinPriceMinor     int64           `json:"min_price_minor"`
	MonthlyLicenseCap int             `json:"monthly_license_cap"`
	CreatedAt         int64           `json:"created_at"`
	UpdatedAt         int64           `json:"updated_at"`
	LastLoginAt       int64           `json:"last_login_at,omitempty"`
	Totals            affiliateTotals `json:"totals"`
}

func affiliateView(d *storeData, a *Affiliate, now int64) affiliateOut {
	return affiliateOut{
		ID: a.ID, Name: a.Name, Username: a.Username, Email: a.Email,
		Phone: a.Phone, CommissionBps: a.CommissionBps,
		ReferralCode: a.ReferralCode, Active: a.Active,
		MaxDurationDays:   a.MaxDurationDays,
		AllowedPlans:      append([]string{}, a.AllowedPlans...),
		MinPriceMinor:     a.MinPriceMinor,
		MonthlyLicenseCap: a.MonthlyLicenseCap,
		CreatedAt:         a.CreatedAt, UpdatedAt: a.UpdatedAt,
		LastLoginAt: a.LastLoginAt,
		Totals:      affiliateTotalsFor(d, a.ID, now),
	}
}

// --- admin API: affiliates + commissions ---

type affiliateRequest struct {
	Name          string `json:"name"`
	Username      string `json:"username"`
	Email         string `json:"email"`
	Phone         string `json:"phone"`
	CommissionBps int    `json:"commission_bps"`
	ReferralCode  string `json:"referral_code"`
	Active        *bool  `json:"active"`
	// Pointers so an update that omits limits (e.g. active toggle)
	// preserves the stored limits instead of resetting them.
	MaxDurationDays   *int      `json:"max_duration_days"`
	AllowedPlans      *[]string `json:"allowed_plans"`
	MinPriceMinor     *int64    `json:"min_price_minor"`
	MonthlyLicenseCap *int      `json:"monthly_license_cap"`
}

func validateAffiliateFields(req *affiliateRequest, creating bool) bool {
	req.Name = strings.TrimSpace(req.Name)
	req.Username = strings.TrimSpace(req.Username)
	req.Email = strings.TrimSpace(req.Email)
	req.Phone = strings.TrimSpace(req.Phone)
	req.ReferralCode = strings.TrimSpace(req.ReferralCode)
	if req.Name == "" || len(req.Name) > 200 || len(req.Email) > 200 ||
		len(req.Phone) > 64 {
		return false
	}
	if creating && !validUsername(req.Username) {
		return false
	}
	if req.CommissionBps < 0 || req.CommissionBps > 10000 {
		return false
	}
	if req.ReferralCode != "" && !validReferralCode(req.ReferralCode) {
		return false
	}
	if req.MaxDurationDays != nil &&
		(*req.MaxDurationDays < 0 || *req.MaxDurationDays > 36500) {
		return false
	}
	if req.MonthlyLicenseCap != nil &&
		(*req.MonthlyLicenseCap < 0 || *req.MonthlyLicenseCap > 100000) {
		return false
	}
	if req.MinPriceMinor != nil &&
		(*req.MinPriceMinor < 0 || *req.MinPriceMinor > 1_000_000_000_000_000) {
		return false
	}
	if req.AllowedPlans != nil {
		plans := *req.AllowedPlans
		if len(plans) > 50 {
			return false
		}
		seen := map[string]bool{}
		out := []string{}
		for _, p := range plans {
			p = strings.TrimSpace(p)
			if p == "" || len(p) > 64 {
				return false
			}
			if !seen[strings.ToLower(p)] {
				seen[strings.ToLower(p)] = true
				out = append(out, p)
			}
		}
		*req.AllowedPlans = out
	}
	return true
}

// applyAffiliateLimitsLocked copies non-nil limit fields from req onto
// the affiliate and reports whether any limit changed.
func applyAffiliateLimitsLocked(a *Affiliate, req *affiliateRequest) bool {
	changed := false
	if req.MaxDurationDays != nil && *req.MaxDurationDays != a.MaxDurationDays {
		a.MaxDurationDays = *req.MaxDurationDays
		changed = true
	}
	if req.MonthlyLicenseCap != nil && *req.MonthlyLicenseCap != a.MonthlyLicenseCap {
		a.MonthlyLicenseCap = *req.MonthlyLicenseCap
		changed = true
	}
	if req.MinPriceMinor != nil && *req.MinPriceMinor != a.MinPriceMinor {
		a.MinPriceMinor = *req.MinPriceMinor
		changed = true
	}
	if req.AllowedPlans != nil {
		plans := append([]string{}, (*req.AllowedPlans)...)
		if strings.Join(plans, ",") != strings.Join(a.AllowedPlans, ",") {
			a.AllowedPlans = plans
			changed = true
		}
	}
	return changed
}

func (s *server) adminAffiliates(w http.ResponseWriter, r *http.Request) {
	now := s.now()
	out := []affiliateOut{}
	s.store.view(func(d *storeData) {
		for _, a := range d.Affiliates {
			out = append(out, affiliateView(d, a, now))
		}
	})
	sort.Slice(out, func(i, j int) bool { return out[i].CreatedAt > out[j].CreatedAt })
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(out), "affiliates": out,
	})
}

func (s *server) adminCreateAffiliate(w http.ResponseWriter, r *http.Request) {
	var req affiliateRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	if !validateAffiliateFields(&req, true) {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	password, err := generateAffiliatePassword()
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	hash, err := makePasswordHash(password, 210_000)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	now := s.now()
	var created affiliateOut
	err = s.store.mutate(func(d *storeData) error {
		if findAffiliateByUsername(d, req.Username) != nil {
			return errUsernameTaken
		}
		code := req.ReferralCode
		if code == "" {
			var gerr error
			code, gerr = generateReferralCode(d)
			if gerr != nil {
				return gerr
			}
		} else if findAffiliateByCode(d, code) != nil {
			return errCodeTaken
		}
		active := true
		if req.Active != nil {
			active = *req.Active
		}
		a := &Affiliate{
			ID: nextID(d, "aff"), Name: req.Name, Username: req.Username,
			Email: req.Email, Phone: req.Phone,
			CommissionBps: req.CommissionBps, ReferralCode: code,
			PasswordHash: hash, Active: active,
			SessionVersion: 1, CreatedAt: now, UpdatedAt: now,
		}
		applyAffiliateLimitsLocked(a, &req)
		d.Affiliates = append(d.Affiliates, a)
		auditLocked(d, now, "admin", "affiliate.create",
			"affiliate="+a.ID+" username="+a.Username)
		created = affiliateView(d, a, now)
		return nil
	})
	if errors.Is(err, errUsernameTaken) {
		writeError(w, http.StatusConflict, "username_taken")
		return
	}
	if errors.Is(err, errCodeTaken) {
		writeError(w, http.StatusConflict, "referral_code_taken")
		return
	}
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	// Username + generated password are returned exactly once so the
	// admin can send them to the affiliate. Only the hash is stored.
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "affiliate": created,
		"username": created.Username, "password_once": password,
	})
}

func (s *server) adminAffiliateAction(w http.ResponseWriter, r *http.Request, id, action string) {
	now := s.now()
	switch action {
	case "update":
		var req affiliateRequest
		if !decodeJSON(w, r, &req) {
			return
		}
		if !validateAffiliateFields(&req, false) {
			writeError(w, http.StatusBadRequest, "invalid_request")
			return
		}
		var updated affiliateOut
		err := s.store.mutate(func(d *storeData) error {
			a := findAffiliateByID(d, id)
			if a == nil {
				return errNotFound
			}
			if req.ReferralCode != "" &&
				!strings.EqualFold(req.ReferralCode, a.ReferralCode) {
				if other := findAffiliateByCode(d, req.ReferralCode); other != nil && other.ID != a.ID {
					return errCodeTaken
				}
				a.ReferralCode = req.ReferralCode
			}
			rateChanged := a.CommissionBps != req.CommissionBps
			a.Name, a.Email, a.Phone = req.Name, req.Email, req.Phone
			a.CommissionBps = req.CommissionBps
			limitsChanged := applyAffiliateLimitsLocked(a, &req)
			if req.Active != nil && *req.Active != a.Active {
				a.Active = *req.Active
				if !a.Active {
					a.SessionVersion++ // kick live sessions
				}
			}
			a.UpdatedAt = now
			detail := "affiliate=" + a.ID
			if rateChanged {
				detail += " rate_bps=" + itoa(req.CommissionBps)
			}
			if limitsChanged {
				detail += " limits max_days=" + itoa(a.MaxDurationDays) +
					" plans=" + strings.Join(a.AllowedPlans, ",") +
					" min_price=" + itoa(int(a.MinPriceMinor)) +
					" monthly_cap=" + itoa(a.MonthlyLicenseCap)
			}
			auditLocked(d, now, "admin", "affiliate.update", detail)
			updated = affiliateView(d, a, now)
			return nil
		})
		if errors.Is(err, errNotFound) {
			writeError(w, http.StatusNotFound, "not_found")
			return
		}
		if errors.Is(err, errCodeTaken) {
			writeError(w, http.StatusConflict, "referral_code_taken")
			return
		}
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		writeJSON(w, http.StatusOK, map[string]any{"ok": true, "affiliate": updated})
	case "reset-password":
		password, err := generateAffiliatePassword()
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		hash, err := makePasswordHash(password, 210_000)
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		var username string
		err = s.store.mutate(func(d *storeData) error {
			a := findAffiliateByID(d, id)
			if a == nil {
				return errNotFound
			}
			a.PasswordHash = hash
			a.SessionVersion++ // invalidate affiliate sessions
			a.UpdatedAt = now
			username = a.Username
			auditLocked(d, now, "admin", "affiliate.reset_password", "affiliate="+a.ID)
			return nil
		})
		if errors.Is(err, errNotFound) {
			writeError(w, http.StatusNotFound, "not_found")
			return
		}
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		writeJSON(w, http.StatusOK, map[string]any{
			"ok": true, "username": username, "password_once": password,
		})
	case "delete":
		err := s.store.mutate(func(d *storeData) error {
			a := findAffiliateByID(d, id)
			if a == nil {
				return errNotFound
			}
			for _, c := range d.Commissions {
				if c.AffiliateID == id {
					return errHasRecords
				}
			}
			for _, b := range d.Businesses {
				if b.AffiliateID == id {
					return errHasRecords
				}
			}
			for _, l := range d.Licenses {
				if l.AffiliateID == id {
					return errHasRecords
				}
			}
			out := d.Affiliates[:0]
			for _, x := range d.Affiliates {
				if x.ID != id {
					out = append(out, x)
				}
			}
			d.Affiliates = out
			auditLocked(d, now, "admin", "affiliate.delete", "affiliate="+id)
			return nil
		})
		if errors.Is(err, errNotFound) {
			writeError(w, http.StatusNotFound, "not_found")
			return
		}
		if errors.Is(err, errHasRecords) {
			writeError(w, http.StatusConflict, "has_records")
			return
		}
		if err != nil {
			writeError(w, http.StatusInternalServerError, "internal_error")
			return
		}
		writeJSON(w, http.StatusOK, map[string]any{"ok": true})
	default:
		writeError(w, http.StatusNotFound, "not_found")
	}
}

func itoa(n int) string {
	if n == 0 {
		return "0"
	}
	neg := n < 0
	if neg {
		n = -n
	}
	var b [12]byte
	i := len(b)
	for n > 0 {
		i--
		b[i] = byte('0' + n%10)
		n /= 10
	}
	if neg {
		i--
		b[i] = '-'
	}
	return string(b[i:])
}

type commissionOut struct {
	Commission
	AffiliateName string `json:"affiliate_name,omitempty"`
	BusinessName  string `json:"business_name,omitempty"`
}

func commissionViews(d *storeData, affiliateID string) []commissionOut {
	out := []commissionOut{}
	for _, c := range d.Commissions {
		if affiliateID != "" && c.AffiliateID != affiliateID {
			continue
		}
		v := commissionOut{Commission: *c}
		if a := findAffiliateByID(d, c.AffiliateID); a != nil {
			v.AffiliateName = a.Name
		}
		if b := findBusinessByID(d, c.BusinessID); b != nil {
			v.BusinessName = b.Name
		}
		out = append(out, v)
	}
	sort.Slice(out, func(i, j int) bool { return out[i].CreatedAt > out[j].CreatedAt })
	return out
}

func (s *server) adminCommissions(w http.ResponseWriter, r *http.Request) {
	affiliateID := strings.TrimSpace(r.URL.Query().Get("affiliate_id"))
	var all []commissionOut
	s.store.view(func(d *storeData) { all = commissionViews(d, affiliateID) })
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(all), "commissions": all,
	})
}

func (s *server) adminCommissionAction(w http.ResponseWriter, r *http.Request, id, action string) {
	now := s.now()
	var updated Commission
	err := s.store.mutate(func(d *storeData) error {
		for _, c := range d.Commissions {
			if c.ID != id {
				continue
			}
			switch action {
			case "approve":
				if c.Status != "pending" {
					return errInvalidRequest
				}
				c.Status = "approved"
			case "paid":
				if c.Status != "approved" && c.Status != "pending" {
					return errInvalidRequest
				}
				c.Status = "paid"
				c.PaidAt = now
			case "cancel":
				if c.Status == "paid" || c.Status == "cancelled" {
					return errInvalidRequest
				}
				c.Status = "cancelled"
			default:
				return errNotFound
			}
			c.UpdatedAt = now
			auditLocked(d, now, "admin", "commission."+action,
				"commission="+c.ID+" affiliate="+c.AffiliateID)
			updated = *c
			return nil
		}
		return errNotFound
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
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "commission": updated})
}

// adminBusinessAffiliate manually reassigns (or clears) a business's
// affiliate. Audited; client first-touch rules do not apply to admin.
func (s *server) adminBusinessAffiliate(w http.ResponseWriter, r *http.Request, id string) {
	var req struct {
		AffiliateID string `json:"affiliate_id"`
	}
	if !decodeJSON(w, r, &req) {
		return
	}
	req.AffiliateID = strings.TrimSpace(req.AffiliateID)
	now := s.now()
	err := s.store.mutate(func(d *storeData) error {
		b := findBusinessByID(d, id)
		if b == nil {
			return errNotFound
		}
		if req.AffiliateID != "" && findAffiliateByID(d, req.AffiliateID) == nil {
			return errInvalidRequest
		}
		b.AffiliateID = req.AffiliateID
		if req.AffiliateID != "" {
			b.AffiliateAt = now
		} else {
			b.AffiliateAt = 0
		}
		auditLocked(d, now, "admin", "business.affiliate",
			"business="+b.ID+" affiliate="+req.AffiliateID)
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
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

// --- affiliate session + dashboard API ---

func (s *server) makeAffiliateSession(a *Affiliate) (string, string, error) {
	csrf, err := randomToken(32)
	if err != nil {
		return "", "", err
	}
	payload, err := json.Marshal(sessionPayload{
		Exp: s.cfg.Now().Add(sessionTTL).Unix(), CSRF: csrf,
		Scope: sessionScopeAffiliate, AffiliateID: a.ID,
		Version: a.SessionVersion,
	})
	if err != nil {
		return "", "", err
	}
	return s.signSessionPayload(payload), csrf, nil
}

func (s *server) setAffiliateCookie(w http.ResponseWriter, r *http.Request, a *Affiliate) (string, error) {
	value, csrf, err := s.makeAffiliateSession(a)
	if err != nil {
		return "", err
	}
	http.SetCookie(w, &http.Cookie{
		Name: affiliateCookie, Value: value, Path: "/",
		HttpOnly: true, SameSite: http.SameSiteLaxMode,
		Secure: requestIsHTTPS(r), MaxAge: int(sessionTTL.Seconds()),
	})
	return csrf, nil
}

// affiliateSession validates the affiliate cookie against the store:
// scope, affiliate exists, active, and session version current. An
// admin cookie (different name/scope) never passes here.
func (s *server) affiliateSession(r *http.Request) (sessionPayload, *Affiliate, bool) {
	sess, ok := s.parseSessionCookie(r, affiliateCookie)
	if !ok || sess.Scope != sessionScopeAffiliate || sess.AffiliateID == "" {
		return sess, nil, false
	}
	var found *Affiliate
	s.store.view(func(d *storeData) {
		if a := findAffiliateByID(d, sess.AffiliateID); a != nil &&
			a.Active && a.SessionVersion == sess.Version {
			cp := *a
			cp.PasswordHash = ""
			found = &cp
		}
	})
	if found == nil {
		return sess, nil, false
	}
	return sess, found, true
}

func (s *server) handleAffiliatePage(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.Header().Set("Cache-Control", "no-store")
	w.Header().Set("Content-Security-Policy",
		"default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'")
	w.WriteHeader(http.StatusOK)
	_, _ = w.Write([]byte(affiliateDashboardHTML))
}

func (s *server) handleAffiliateLogin(w http.ResponseWriter, r *http.Request) {
	if !s.loginLimiter.allow("affiliate:" + s.clientIP(r)) {
		writeError(w, http.StatusTooManyRequests, "rate_limited")
		return
	}
	var req struct {
		Username string `json:"username"`
		Password string `json:"password"`
	}
	if !decodeJSON(w, r, &req) {
		return
	}
	now := s.now()
	var logged *Affiliate
	_ = s.store.mutate(func(d *storeData) error {
		a := findAffiliateByUsername(d, strings.TrimSpace(req.Username))
		if a == nil || !a.Active || req.Password == "" ||
			!verifyPasswordHash(a.PasswordHash, req.Password) {
			return errInvalidRequest
		}
		a.LastLoginAt = now
		cp := *a
		logged = &cp
		auditLocked(d, now, "affiliate:"+a.ID, "affiliate.login", "")
		return nil
	})
	if logged == nil {
		time.Sleep(250 * time.Millisecond)
		s.audit("affiliate", "affiliate.login_failed", "ip="+s.clientIP(r))
		writeError(w, http.StatusUnauthorized, "invalid_credentials")
		return
	}
	csrf, err := s.setAffiliateCookie(w, r, logged)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "csrf_token": csrf})
}

func (s *server) handleAffiliateLogout(w http.ResponseWriter, r *http.Request) {
	if sess, _, ok := s.affiliateSession(r); ok {
		if !s.checkCSRF(w, r, sess) {
			return
		}
	}
	http.SetCookie(w, &http.Cookie{
		Name: affiliateCookie, Value: "", Path: "/", HttpOnly: true,
		SameSite: http.SameSiteLaxMode, Secure: requestIsHTTPS(r), MaxAge: -1,
	})
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}

func (s *server) handleAffiliateMe(w http.ResponseWriter, r *http.Request) {
	sess, a, ok := s.affiliateSession(r)
	if !ok {
		writeJSON(w, http.StatusOK, map[string]any{"ok": true, "authenticated": false})
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "authenticated": true, "csrf_token": sess.CSRF,
		"name": a.Name, "username": a.Username,
	})
}

func (s *server) handleAffiliateAPI(w http.ResponseWriter, r *http.Request) {
	sess, a, ok := s.affiliateSession(r)
	if !ok {
		writeError(w, http.StatusUnauthorized, "unauthorized")
		return
	}
	if r.Method != http.MethodGet && r.Method != http.MethodHead {
		if !s.checkCSRF(w, r, sess) {
			return
		}
	}
	path := strings.TrimPrefix(r.URL.Path, "/affiliate/api/")
	parts := strings.Split(strings.Trim(path, "/"), "/")
	switch {
	case path == "overview" && r.Method == http.MethodGet:
		s.affiliateOverview(w, r, a)
	case path == "licenses" && r.Method == http.MethodGet:
		s.affiliateLicenses(w, r, a)
	case path == "licenses" && r.Method == http.MethodPost:
		s.affiliateCreateLicense(w, r, a)
	case len(parts) == 3 && parts[0] == "licenses" && r.Method == http.MethodPost:
		s.affiliateLicenseAction(w, r, a, parts[1], parts[2])
	case path == "change-password" && r.Method == http.MethodPost:
		s.affiliateChangePassword(w, r, a)
	default:
		writeError(w, http.StatusNotFound, "not_found")
	}
}

func (s *server) affiliateChangePassword(w http.ResponseWriter, r *http.Request, a *Affiliate) {
	var req struct {
		CurrentPassword string `json:"current_password"`
		NewPassword     string `json:"new_password"`
	}
	if !decodeJSON(w, r, &req) {
		return
	}
	if len(req.NewPassword) < 10 || len(req.NewPassword) > 256 {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	hash, err := makePasswordHash(req.NewPassword, 210_000)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	now := s.now()
	var updated *Affiliate
	err = s.store.mutate(func(d *storeData) error {
		cur := findAffiliateByID(d, a.ID)
		if cur == nil || !cur.Active ||
			!verifyPasswordHash(cur.PasswordHash, req.CurrentPassword) {
			return errInvalidRequest
		}
		cur.PasswordHash = hash
		cur.SessionVersion++ // other sessions invalidated
		cur.UpdatedAt = now
		cp := *cur
		updated = &cp
		auditLocked(d, now, "affiliate:"+cur.ID, "affiliate.change_password", "")
		return nil
	})
	if err != nil || updated == nil {
		writeError(w, http.StatusBadRequest, "invalid_credentials")
		return
	}
	csrf, err := s.setAffiliateCookie(w, r, updated)
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "csrf_token": csrf})
}

// --- affiliate-created licenses for their own clients ---

type affiliateLicenseOut struct {
	ID                    string `json:"id"`
	Note                  string `json:"note,omitempty"` // client/buyer name or note
	Plan                  string `json:"plan"`
	DurationDays          int    `json:"duration_days"`
	MaxActivations        int    `json:"max_activations"`
	PriceMinor            int64  `json:"price_minor"`
	CodeHint              string `json:"code_hint,omitempty"`
	Status                string `json:"status"` // active|unused|revoked|disabled|expired
	ActivationsCount      int    `json:"activations_count"`
	LatestExpiresAt       int64  `json:"latest_expires_at,omitempty"`
	CommissionEarnedMinor int64  `json:"commission_earned_minor"`
	CreatedAt             int64  `json:"created_at"`
	UpdatedAt             int64  `json:"updated_at"`
}

func affiliateLicenseView(d *storeData, lic *License, now int64) affiliateLicenseOut {
	acts := activationsForLicense(d, lic.ID)
	var latest int64
	for _, act := range acts {
		if act.ExpiresAt > latest {
			latest = act.ExpiresAt
		}
	}
	status := lic.Status
	if status == "active" {
		switch {
		case len(acts) == 0:
			status = "unused"
		case latest <= now:
			status = "expired"
		}
	}
	var earned int64
	for _, c := range d.Commissions {
		if c.LicenseID == lic.ID && c.AffiliateID == lic.CreatedByAffiliateID &&
			c.Status != "cancelled" {
			earned += c.AmountMinor
		}
	}
	return affiliateLicenseOut{
		ID: lic.ID, Note: lic.Note, Plan: lic.Plan,
		DurationDays: lic.DurationDays, MaxActivations: lic.MaxActivations,
		PriceMinor: lic.PriceMinor, CodeHint: lic.CodeHint, Status: status,
		ActivationsCount: len(acts), LatestExpiresAt: latest,
		CommissionEarnedMinor: earned,
		CreatedAt:             lic.CreatedAt, UpdatedAt: lic.UpdatedAt,
	}
}

// affiliateLicenses lists ONLY licenses this affiliate created.
func (s *server) affiliateLicenses(w http.ResponseWriter, r *http.Request, a *Affiliate) {
	now := s.now()
	out := []affiliateLicenseOut{}
	s.store.view(func(d *storeData) {
		for _, lic := range d.Licenses {
			if lic.CreatedByAffiliateID == a.ID {
				out = append(out, affiliateLicenseView(d, lic, now))
			}
		}
	})
	sort.Slice(out, func(i, j int) bool { return out[i].CreatedAt > out[j].CreatedAt })
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "total": len(out), "licenses": out,
	})
}

func writeAffiliateLimitError(w http.ResponseWriter, err error) bool {
	switch {
	case errors.Is(err, errDurationLimit):
		writeError(w, http.StatusBadRequest, "duration_limit")
	case errors.Is(err, errPlanNotAllowed):
		writeError(w, http.StatusBadRequest, "plan_not_allowed")
	case errors.Is(err, errPriceBelowMin):
		writeError(w, http.StatusBadRequest, "price_below_minimum")
	case errors.Is(err, errMonthlyCap):
		writeError(w, http.StatusBadRequest, "monthly_cap_reached")
	default:
		return false
	}
	return true
}

// affiliateCreateLicense lets an affiliate create a paid license code
// for their own client. The code is shown once (hash-only stored), the
// license is assigned to the creating affiliate, and admin-set limits
// (duration/plans/price floor/monthly cap) are enforced server-side.
func (s *server) affiliateCreateLicense(w http.ResponseWriter, r *http.Request, a *Affiliate) {
	var req createLicenseRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	req.AffiliateID = "" // always the creating affiliate; never client-chosen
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
	var created affiliateLicenseOut
	err = s.store.mutate(func(d *storeData) error {
		cur := findAffiliateByID(d, a.ID)
		if cur == nil || !cur.Active {
			return errInvalidRequest
		}
		if cur.MaxDurationDays > 0 && req.DurationDays > cur.MaxDurationDays {
			return errDurationLimit
		}
		if len(cur.AllowedPlans) > 0 {
			allowed := false
			for _, p := range cur.AllowedPlans {
				if strings.EqualFold(p, req.Plan) {
					allowed = true
				}
			}
			if !allowed {
				return errPlanNotAllowed
			}
		}
		if req.PriceMinor < cur.MinPriceMinor {
			return errPriceBelowMin
		}
		if cur.MonthlyLicenseCap > 0 {
			t := time.Unix(now, 0).UTC()
			monthStart := time.Date(t.Year(), t.Month(), 1, 0, 0, 0, 0, time.UTC).Unix()
			monthEnd := time.Date(t.Year(), t.Month()+1, 1, 0, 0, 0, 0, time.UTC).Unix()
			count := 0
			for _, lic := range d.Licenses {
				if lic.CreatedByAffiliateID == cur.ID &&
					lic.CreatedAt >= monthStart && lic.CreatedAt < monthEnd {
					count++
				}
			}
			if count >= cur.MonthlyLicenseCap {
				return errMonthlyCap
			}
		}
		lic := &License{
			ID:                   nextID(d, "lic"),
			CodeHash:             hashCode(code),
			CodeHint:             code[len(code)-4:],
			Plan:                 req.Plan,
			Kind:                 "paid",
			DurationDays:         req.DurationDays,
			MaxActivations:       req.MaxActivations,
			Status:               "active",
			Note:                 strings.TrimSpace(req.Note),
			AffiliateID:          cur.ID,
			PriceMinor:           req.PriceMinor,
			CreatedByAffiliateID: cur.ID,
			CreatedAt:            now,
			UpdatedAt:            now,
		}
		d.Licenses = append(d.Licenses, lic)
		auditLocked(d, now, "affiliate:"+cur.ID, "license.create",
			"license="+lic.ID+" plan="+lic.Plan+" affiliate="+cur.ID)
		created = affiliateLicenseView(d, lic, now)
		return nil
	})
	if writeAffiliateLimitError(w, err) {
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
	// Plaintext code returned exactly once for the affiliate to give
	// to their client; only its hash is stored.
	writeJSON(w, http.StatusOK, map[string]any{
		"ok": true, "license": created, "code": code,
	})
}

// affiliateLicenseAction acts on OWN created licenses only; admin and
// other affiliates' licenses are indistinguishable from missing (404).
func (s *server) affiliateLicenseAction(w http.ResponseWriter, r *http.Request, a *Affiliate, id, action string) {
	var req extendRequest
	if r.ContentLength > 0 {
		if !decodeJSON(w, r, &req) {
			return
		}
	}
	now := s.now()
	var updated affiliateLicenseOut
	err := s.store.mutate(func(d *storeData) error {
		lic := findLicenseByID(d, id)
		if lic == nil || lic.CreatedByAffiliateID != a.ID {
			return errNotFound
		}
		if action == "extend" {
			if req.Days < 1 || req.Days > 36500 {
				return errInvalidRequest
			}
			if cur := findAffiliateByID(d, a.ID); cur != nil && cur.MaxDurationDays > 0 {
				if len(activationsForLicense(d, lic.ID)) == 0 {
					if lic.DurationDays+req.Days > cur.MaxDurationDays {
						return errDurationLimit
					}
				} else if req.Days > cur.MaxDurationDays {
					return errDurationLimit
				}
			}
		}
		if err := applyLicenseActionLocked(d, now, lic, action, req.Days, "affiliate:"+a.ID); err != nil {
			return err
		}
		updated = affiliateLicenseView(d, lic, now)
		return nil
	})
	if writeAffiliateLimitError(w, err) {
		return
	}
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

// affiliateOverview returns ONLY the affiliate's own scoped data:
// no license codes, no other businesses, no contact details.
func (s *server) affiliateOverview(w http.ResponseWriter, r *http.Request, a *Affiliate) {
	now := s.now()
	resp := map[string]any{"ok": true, "server_time": now}
	s.store.view(func(d *storeData) {
		me := findAffiliateByID(d, a.ID)
		if me == nil {
			return
		}
		resp["affiliate"] = affiliateView(d, me, now)
		totals := affiliateTotalsFor(d, a.ID, now)
		resp["totals"] = totals

		type bizOut struct {
			ID               string `json:"id"`
			Name             string `json:"name"`
			Status           string `json:"status"`
			Plan             string `json:"plan,omitempty"`
			Kind             string `json:"kind,omitempty"`
			ExpiresAt        int64  `json:"expires_at,omitempty"`
			FirstSeen        int64  `json:"first_seen"`
			CommissionEarned int64  `json:"commission_earned_minor"`
		}
		businesses := []bizOut{}
		trials, paidBusinesses := 0, 0
		// Businesses attributed to this affiliate, plus any business
		// that earned this affiliate a commission via a license-assigned
		// activation (first-touch attribution may belong to another).
		commissionBiz := map[string]bool{}
		for _, c := range d.Commissions {
			if c.AffiliateID == a.ID && c.BusinessID != "" {
				commissionBiz[c.BusinessID] = true
			}
		}
		for _, b := range d.Businesses {
			if b.AffiliateID != a.ID && !commissionBiz[b.ID] {
				continue
			}
			out := bizOut{ID: b.ID, Name: b.Name, Status: b.Status,
				FirstSeen: b.FirstSeen}
			if out.Name == "" {
				out.Name = "کسب‌وکار بدون نام"
			}
			// Latest activation for this business.
			var best *Activation
			for _, act := range d.Activations {
				if act.BusinessID != b.ID &&
					act.BusinessFingerprint != b.BusinessFingerprint {
					continue
				}
				if best == nil || act.ExpiresAt > best.ExpiresAt {
					cp := *act
					best = &cp
				}
			}
			if best != nil {
				out.ExpiresAt = best.ExpiresAt
				if lic := findLicenseByID(d, best.LicenseID); lic != nil {
					out.Plan, out.Kind = lic.Plan, lic.Kind
					if lic.Kind == "trial" {
						trials++
					}
					if lic.Kind == "paid" && lic.Status == "active" &&
						best.ExpiresAt > now {
						paidBusinesses++
						out.Status = "active"
					} else if lic.Status == "revoked" || lic.Status == "disabled" {
						out.Status = lic.Status
					} else if best.ExpiresAt <= now {
						out.Status = "expired"
					}
				}
			}
			for _, c := range d.Commissions {
				if c.AffiliateID == a.ID && c.BusinessID == b.ID &&
					c.Status != "cancelled" {
					out.CommissionEarned += c.AmountMinor
				}
			}
			businesses = append(businesses, out)
		}
		sort.Slice(businesses, func(i, j int) bool {
			return businesses[i].FirstSeen > businesses[j].FirstSeen
		})
		resp["businesses"] = businesses
		resp["trials"] = trials
		conversion := 0
		if len(businesses) > 0 {
			conversion = paidBusinesses * 100 / len(businesses)
		}
		resp["conversion_percent"] = conversion

		comms := commissionViews(d, a.ID)
		// Strip license/activation ids from affiliate view.
		for i := range comms {
			comms[i].LicenseID = ""
			comms[i].ActivationID = ""
			comms[i].AffiliateID = ""
		}
		resp["commissions"] = comms
		payouts := []commissionOut{}
		for _, c := range comms {
			if c.Status == "paid" {
				payouts = append(payouts, c)
			}
		}
		resp["payouts"] = payouts

		// Daily series (365 days) for charts, scoped to this affiliate.
		const days = 365
		todayStart := now - now%86400
		type dayBucket struct {
			Day           int64 `json:"day"`
			Businesses    int   `json:"businesses"`
			Activations   int   `json:"activations"`
			Commission    int64 `json:"commission_minor"`
			CommissionCnt int   `json:"commissions"`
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
		myBiz := map[string]bool{}
		for _, b := range d.Businesses {
			if b.AffiliateID != a.ID {
				continue
			}
			myBiz[b.ID] = true
			if i := bucket(b.FirstSeen); i >= 0 {
				series[i].Businesses++
			}
		}
		for _, act := range d.Activations {
			if !myBiz[act.BusinessID] {
				continue
			}
			if i := bucket(act.IssuedAt); i >= 0 {
				series[i].Activations++
			}
		}
		for _, c := range d.Commissions {
			if c.AffiliateID != a.ID || c.Status == "cancelled" {
				continue
			}
			if i := bucket(c.CreatedAt); i >= 0 {
				series[i].Commission += c.AmountMinor
				series[i].CommissionCnt++
			}
		}
		resp["series_daily"] = series
	})
	writeJSON(w, http.StatusOK, resp)
}
