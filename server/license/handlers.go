package main

import (
	"errors"
	"net/http"
	"strings"
)

var (
	errInvalidCode     = errors.New("invalid_code")
	errTrialUsed       = errors.New("trial_already_used")
	errMaxActivations  = errors.New("max_activations_reached")
	errLicenseRevoked  = errors.New("license_revoked")
	errLicenseDisabled = errors.New("license_disabled")
	errLicenseExpired  = errors.New("license_expired")
	errInvalidRequest  = errors.New("invalid_request")
)

func (s *server) handleHealth(w http.ResponseWriter, r *http.Request) {
	writeJSON(w, http.StatusOK, map[string]any{
		"ok":          true,
		"version":     version,
		"public_key":  s.pubB64,
		"server_time": s.now(),
	})
}

type activateRequest struct {
	Code                string `json:"code"`
	DeviceID            string `json:"device_id"`
	BusinessFingerprint string `json:"business_fingerprint"`
	// Anti-cheat identity hashes. The client domain-separates and hashes
	// raw device/business signals locally; raw serials/MACs/tax ids are
	// never sent. All three fields are hex hashes only.
	DeviceFingerprint      string       `json:"device_fingerprint"`
	DeviceSignals          []string     `json:"device_signals"`
	BusinessIdentityHashes []string     `json:"business_identity_hashes"`
	Consent                bool         `json:"consent"`
	Business               BusinessInfo `json:"business"`
	AffiliateCode          string       `json:"affiliate_code"`
}

// identityHashes is the validated/normalized form of the anti-cheat fields.
type identityHashes struct {
	DeviceFingerprint      string
	DeviceSignals          []string
	BusinessIdentityHashes []string
}

// normalizeHexHash validates that v is a hex hash (16-128 hex chars) and
// returns it lowercased. Anything else (e.g. a raw serial) is rejected so
// raw signal values can never reach the store or logs.
func normalizeHexHash(v string) (string, bool) {
	v = strings.ToLower(strings.TrimSpace(v))
	if len(v) < 16 || len(v) > 128 {
		return "", false
	}
	for _, c := range v {
		if !(c >= '0' && c <= '9' || c >= 'a' && c <= 'f') {
			return "", false
		}
	}
	return v, true
}

func normalizeHashList(in []string) ([]string, bool) {
	if len(in) > 64 {
		return nil, false
	}
	out := []string{}
	seen := map[string]bool{}
	for _, v := range in {
		h, ok := normalizeHexHash(v)
		if !ok {
			return nil, false
		}
		if !seen[h] {
			seen[h] = true
			out = append(out, h)
		}
	}
	return out, true
}

// validateIdentity normalizes the anti-cheat fields. Empty fields are
// allowed here; the trial path additionally requires device_fingerprint.
func validateIdentity(deviceFingerprint string, signals, identity []string) (identityHashes, bool) {
	var out identityHashes
	if strings.TrimSpace(deviceFingerprint) != "" {
		h, ok := normalizeHexHash(deviceFingerprint)
		if !ok {
			return out, false
		}
		out.DeviceFingerprint = h
	}
	var ok bool
	if out.DeviceSignals, ok = normalizeHashList(signals); !ok {
		return out, false
	}
	if out.BusinessIdentityHashes, ok = normalizeHashList(identity); !ok {
		return out, false
	}
	return out, true
}

func hashOverlap(a, b []string) int {
	set := make(map[string]bool, len(a))
	for _, v := range a {
		set[v] = true
	}
	n := 0
	for _, v := range b {
		if set[v] {
			n++
		}
	}
	return n
}

func validID(s string) bool {
	s = strings.TrimSpace(s)
	return s != "" && len(s) <= 256
}

func trimBusinessInfo(b BusinessInfo) BusinessInfo {
	b.Name = strings.TrimSpace(b.Name)
	b.OwnerName = strings.TrimSpace(b.OwnerName)
	b.Username = strings.TrimSpace(b.Username)
	b.Phone = strings.TrimSpace(b.Phone)
	b.TaxID = strings.TrimSpace(b.TaxID)
	b.Address = strings.TrimSpace(b.Address)
	b.OS = strings.TrimSpace(b.OS)
	b.AppVersion = strings.TrimSpace(b.AppVersion)
	return b
}

// handleActivate serves trial/activate, license/activate and license/renew.
// mode is "trial", "activate" or "renew".
func (s *server) handleActivate(w http.ResponseWriter, r *http.Request, mode string) {
	var req activateRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	req.DeviceID = strings.TrimSpace(req.DeviceID)
	req.BusinessFingerprint = strings.TrimSpace(req.BusinessFingerprint)
	req.Business = trimBusinessInfo(req.Business)
	if !validID(req.DeviceID) || !validID(req.BusinessFingerprint) || strings.TrimSpace(req.Code) == "" {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	identity, ok := validateIdentity(req.DeviceFingerprint, req.DeviceSignals, req.BusinessIdentityHashes)
	if !ok {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	now := s.now()
	trial := isTrialCode(req.Code)
	// The full trial is server-claimed: without a device fingerprint hash
	// there is nothing to bind the claim to across reinstalls, so refuse.
	if trial && mode != "renew" && identity.DeviceFingerprint == "" {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	if mode == "trial" && !trial {
		writeError(w, http.StatusBadRequest, "invalid_code")
		return
	}
	if mode == "renew" && trial {
		writeError(w, http.StatusBadRequest, "invalid_code")
		return
	}

	type result struct {
		license    License
		activation Activation
	}
	var res result
	err := s.store.mutate(func(d *storeData) error {
		if trial {
			lic, act, err := activateTrialLocked(d, now, req, identity)
			if err != nil {
				return err
			}
			res = result{*lic, *act}
			return nil
		}
		lic := findLicenseByCodeHash(d, hashCode(req.Code))
		if lic == nil {
			return errInvalidCode
		}
		if lic.Status == "revoked" {
			return errLicenseRevoked
		}
		if lic.Status == "disabled" {
			return errLicenseDisabled
		}
		// Same binding re-activating the same code: return the existing
		// entitlement without consuming another activation slot and
		// without extending expiry.
		if existing := activationForBinding(d, lic.ID, req.DeviceID, req.BusinessFingerprint); existing != nil {
			if existing.ExpiresAt <= now {
				return errLicenseExpired
			}
			existing.LastSeen = now
			status := "active"
			biz := upsertBusinessLocked(d, now, req.DeviceID, req.BusinessFingerprint, req.Consent, req.Business, status, lic.ID, identity)
			attributeBusinessLocked(d, biz, req.AffiliateCode, now)
			existing.BusinessID = biz.ID
			res = result{*lic, *existing}
			return nil
		}
		if len(activationsForLicense(d, lic.ID)) >= lic.MaxActivations {
			return errMaxActivations
		}
		base := now
		if mode == "renew" {
			// Extend from the current expiry for this binding when it is
			// still in the future (and not revoked/disabled), else now.
			if _, _, curExpiry, validAct, _ := bindingStatus(d, req.DeviceID, req.BusinessFingerprint, now); validAct != nil && curExpiry > base {
				base = curExpiry
			}
		}
		act := &Activation{
			ID:                  nextID(d, "act"),
			LicenseID:           lic.ID,
			DeviceID:            req.DeviceID,
			BusinessFingerprint: req.BusinessFingerprint,
			IssuedAt:            now,
			ExpiresAt:           base + int64(lic.DurationDays)*86400,
			LastSeen:            now,
		}
		d.Activations = append(d.Activations, act)
		biz := upsertBusinessLocked(d, now, req.DeviceID, req.BusinessFingerprint, req.Consent, req.Business, "active", lic.ID, identity)
		attributeBusinessLocked(d, biz, req.AffiliateCode, now)
		act.BusinessID = biz.ID
		createCommissionLocked(d, now, lic, act, biz)
		action := "license.activate"
		if mode == "renew" {
			action = "license.renew"
		}
		auditLocked(d, now, "client", action, "license="+lic.ID+" business="+biz.ID)
		res = result{*lic, *act}
		return nil
	})
	if err != nil {
		writeActivationError(w, err)
		return
	}
	s.writeEntitlement(w, now, &res.license, &res.activation)
}

// activateTrialLocked claims (or idempotently resumes) the 14-day trial.
// The claim record is server-side and first-class: a second trial is
// refused atomically (same store mutation) if any non-reset claim matches
// on exact device_fingerprint, >=2 overlapping device_signals, any
// business_identity_hash, or the same business_fingerprint/device_id --
// even after uninstall/reinstall with a fresh device_id. The only resume
// path is the exact same device_id+business_fingerprint while active.
func activateTrialLocked(d *storeData, now int64, req activateRequest, identity identityHashes) (*License, *Activation, error) {
	refreshTrialClaimStatusesLocked(d, now)

	// Idempotent resume: exact same binding, claim still active.
	for _, claim := range d.TrialClaims {
		if claim.Status != "active" {
			continue
		}
		if claim.DeviceID != req.DeviceID || claim.BusinessFingerprint != req.BusinessFingerprint {
			continue
		}
		lic := findLicenseByID(d, claim.LicenseID)
		act := activationForBinding(d, claim.LicenseID, req.DeviceID, req.BusinessFingerprint)
		if lic == nil || act == nil {
			continue
		}
		if lic.Status == "revoked" {
			return nil, nil, errLicenseRevoked
		}
		if lic.Status == "disabled" {
			return nil, nil, errLicenseDisabled
		}
		if act.ExpiresAt <= now {
			return nil, nil, errTrialUsed
		}
		act.LastSeen = now
		biz := upsertBusinessLocked(d, now, req.DeviceID, req.BusinessFingerprint, req.Consent, req.Business, "trial", lic.ID, identity)
		attributeBusinessLocked(d, biz, req.AffiliateCode, now)
		act.BusinessID = biz.ID
		return lic, act, nil
	}

	// Anti-cheat match against every non-reset claim (active or expired).
	for _, claim := range d.TrialClaims {
		if claim.Status == "reset" {
			continue
		}
		switch {
		case claim.DeviceID == req.DeviceID || claim.BusinessFingerprint == req.BusinessFingerprint:
			return nil, nil, errTrialUsed
		case identity.DeviceFingerprint != "" && claim.DeviceFingerprint == identity.DeviceFingerprint:
			return nil, nil, errTrialUsed
		case hashOverlap(claim.DeviceSignals, identity.DeviceSignals) >= 2:
			return nil, nil, errTrialUsed
		case hashOverlap(claim.BusinessIdentityHashes, identity.BusinessIdentityHashes) >= 1:
			return nil, nil, errTrialUsed
		}
	}

	// Legacy trial activations from before trial claims existed still
	// block the same device or business fingerprint, and an exact-binding
	// legacy trial can resume while valid.
	for _, act := range d.Activations {
		lic := findLicenseByID(d, act.LicenseID)
		if lic == nil || lic.Kind != "trial" {
			continue
		}
		if hasTrialClaimForLicense(d, lic.ID) {
			continue // already handled above (including reset claims)
		}
		sameDevice := act.DeviceID == req.DeviceID
		sameFingerprint := act.BusinessFingerprint == req.BusinessFingerprint
		if sameDevice && sameFingerprint {
			if lic.Status == "revoked" {
				return nil, nil, errLicenseRevoked
			}
			if lic.Status == "disabled" {
				return nil, nil, errLicenseDisabled
			}
			if act.ExpiresAt <= now {
				return nil, nil, errTrialUsed
			}
			act.LastSeen = now
			biz := upsertBusinessLocked(d, now, req.DeviceID, req.BusinessFingerprint, req.Consent, req.Business, "trial", lic.ID, identity)
			attributeBusinessLocked(d, biz, req.AffiliateCode, now)
			act.BusinessID = biz.ID
			// Backfill a claim record so future reinstalls are caught.
			d.TrialClaims = append(d.TrialClaims, &TrialClaim{
				ID:                     nextID(d, "trl"),
				DeviceFingerprint:      identity.DeviceFingerprint,
				DeviceSignals:          append([]string{}, identity.DeviceSignals...),
				BusinessIdentityHashes: append([]string{}, identity.BusinessIdentityHashes...),
				BusinessFingerprint:    req.BusinessFingerprint,
				DeviceID:               req.DeviceID,
				ClaimedAt:              act.IssuedAt,
				ExpiresAt:              act.ExpiresAt,
				Status:                 "active",
				LicenseID:              lic.ID,
			})
			return lic, act, nil
		}
		if sameDevice || sameFingerprint {
			return nil, nil, errTrialUsed
		}
	}

	lic := &License{
		ID:             nextID(d, "lic"),
		CodeHash:       hashCode("Helium"),
		Plan:           "trial",
		Kind:           "trial",
		DurationDays:   trialDays,
		MaxActivations: 1,
		Status:         "active",
		CreatedAt:      now,
		UpdatedAt:      now,
	}
	d.Licenses = append(d.Licenses, lic)
	act := &Activation{
		ID:                  nextID(d, "act"),
		LicenseID:           lic.ID,
		DeviceID:            req.DeviceID,
		BusinessFingerprint: req.BusinessFingerprint,
		IssuedAt:            now,
		ExpiresAt:           now + trialDays*86400,
		LastSeen:            now,
	}
	d.Activations = append(d.Activations, act)
	claim := &TrialClaim{
		ID:                     nextID(d, "trl"),
		DeviceFingerprint:      identity.DeviceFingerprint,
		DeviceSignals:          append([]string{}, identity.DeviceSignals...),
		BusinessIdentityHashes: append([]string{}, identity.BusinessIdentityHashes...),
		BusinessFingerprint:    req.BusinessFingerprint,
		DeviceID:               req.DeviceID,
		ClaimedAt:              now,
		ExpiresAt:              act.ExpiresAt,
		Status:                 "active",
		LicenseID:              lic.ID,
	}
	d.TrialClaims = append(d.TrialClaims, claim)
	biz := upsertBusinessLocked(d, now, req.DeviceID, req.BusinessFingerprint, req.Consent, req.Business, "trial", lic.ID, identity)
	attributeBusinessLocked(d, biz, req.AffiliateCode, now)
	act.BusinessID = biz.ID
	auditLocked(d, now, "client", "trial.activate", "license="+lic.ID+" claim="+claim.ID+" business="+biz.ID)
	return lic, act, nil
}

func hasTrialClaimForLicense(d *storeData, licenseID string) bool {
	for _, c := range d.TrialClaims {
		if c.LicenseID == licenseID {
			return true
		}
	}
	return false
}

// refreshTrialClaimStatusesLocked marks active claims past expiry as
// expired. Reset claims are terminal and never transition.
func refreshTrialClaimStatusesLocked(d *storeData, now int64) {
	for _, c := range d.TrialClaims {
		if c.Status == "active" && c.ExpiresAt <= now {
			c.Status = "expired"
		}
	}
}

// effectiveTrialClaimStatus computes status for display without mutating.
func effectiveTrialClaimStatus(c *TrialClaim, now int64) string {
	if c.Status == "active" && c.ExpiresAt <= now {
		return "expired"
	}
	return c.Status
}

func writeActivationError(w http.ResponseWriter, err error) {
	switch {
	case errors.Is(err, errInvalidCode):
		writeError(w, http.StatusBadRequest, "invalid_code")
	case errors.Is(err, errTrialUsed):
		writeError(w, http.StatusConflict, "trial_already_used")
	case errors.Is(err, errMaxActivations):
		writeError(w, http.StatusConflict, "max_activations_reached")
	case errors.Is(err, errLicenseRevoked):
		writeError(w, http.StatusForbidden, "license_revoked")
	case errors.Is(err, errLicenseDisabled):
		writeError(w, http.StatusForbidden, "license_disabled")
	case errors.Is(err, errLicenseExpired):
		writeError(w, http.StatusForbidden, "license_expired")
	default:
		writeError(w, http.StatusInternalServerError, "internal_error")
	}
}

func (s *server) writeEntitlement(w http.ResponseWriter, now int64, lic *License, act *Activation) {
	token, err := signEntitlement(s.priv, entitlementPayload{
		V:                   1,
		LicenseID:           lic.ID,
		Plan:                lic.Plan,
		Kind:                lic.Kind,
		DeviceID:            act.DeviceID,
		BusinessFingerprint: act.BusinessFingerprint,
		IssuedAt:            now,
		ExpiresAt:           act.ExpiresAt,
		Features:            []string{"write"},
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{
		"ok":          true,
		"entitlement": token,
		"plan":        lic.Plan,
		"kind":        lic.Kind,
		"expires_at":  act.ExpiresAt,
		"server_time": now,
		"public_key":  s.pubB64,
	})
}

type heartbeatRequest struct {
	DeviceID               string       `json:"device_id"`
	BusinessFingerprint    string       `json:"business_fingerprint"`
	DeviceFingerprint      string       `json:"device_fingerprint"`
	DeviceSignals          []string     `json:"device_signals"`
	BusinessIdentityHashes []string     `json:"business_identity_hashes"`
	Consent                bool         `json:"consent"`
	Business               BusinessInfo `json:"business"`
	AffiliateCode          string       `json:"affiliate_code"`
	LicenseID              string       `json:"license_id"`
	AppVersion             string       `json:"app_version"`
	OS                     string       `json:"os"`
}

func (s *server) handleHeartbeat(w http.ResponseWriter, r *http.Request) {
	var req heartbeatRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	req.DeviceID = strings.TrimSpace(req.DeviceID)
	req.BusinessFingerprint = strings.TrimSpace(req.BusinessFingerprint)
	req.LicenseID = strings.TrimSpace(req.LicenseID)
	req.Business = trimBusinessInfo(req.Business)
	// Top-level os/app_version win over the nested copies when present.
	if strings.TrimSpace(req.OS) != "" {
		req.Business.OS = strings.TrimSpace(req.OS)
	}
	if strings.TrimSpace(req.AppVersion) != "" {
		req.Business.AppVersion = strings.TrimSpace(req.AppVersion)
	}
	if !validID(req.DeviceID) || !validID(req.BusinessFingerprint) {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	identity, ok := validateIdentity(req.DeviceFingerprint, req.DeviceSignals, req.BusinessIdentityHashes)
	if !ok {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	now := s.now()

	var status string
	var revoked bool
	var expiresAt int64
	var validAct *Activation
	var validLic *License
	var actCopy Activation
	var licCopy License
	err := s.store.mutate(func(d *storeData) error {
		refreshTrialClaimStatusesLocked(d, now)
		status, revoked, expiresAt, validAct, validLic = bindingStatus(d, req.DeviceID, req.BusinessFingerprint, now)
		// If the client names a license that has been revoked/disabled
		// and it has no other valid entitlement, report revoked even if
		// the binding lookup found nothing (e.g. fingerprint changed).
		if validAct == nil && req.LicenseID != "" {
			if lic := findLicenseByID(d, req.LicenseID); lic != nil &&
				(lic.Status == "revoked" || lic.Status == "disabled") {
				status, revoked = lic.Status, true
			}
		}
		licenseID := req.LicenseID
		if validLic != nil {
			licenseID = validLic.ID
		}
		if validAct != nil {
			actCopy = *validAct
			validAct = &actCopy
		}
		if validLic != nil {
			licCopy = *validLic
			validLic = &licCopy
		}
		biz := upsertBusinessLocked(d, now, req.DeviceID, req.BusinessFingerprint, req.Consent, req.Business, status, licenseID, identity)
		attributeBusinessLocked(d, biz, req.AffiliateCode, now)
		biz.Heartbeats++
		if validAct != nil {
			for _, a := range d.Activations {
				if a.ID == validAct.ID {
					a.LastSeen = now
					if a.BusinessID == "" {
						a.BusinessID = biz.ID
					}
				}
			}
		}
		return nil
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	resp := map[string]any{
		"ok":          true,
		"server_time": now,
		"revoked":     revoked,
		"status":      status,
		"expires_at":  expiresAt,
	}
	if validAct != nil && validLic != nil && !revoked {
		token, err := signEntitlement(s.priv, entitlementPayload{
			V:                   1,
			LicenseID:           validLic.ID,
			Plan:                validLic.Plan,
			Kind:                validLic.Kind,
			DeviceID:            validAct.DeviceID,
			BusinessFingerprint: validAct.BusinessFingerprint,
			IssuedAt:            now,
			ExpiresAt:           validAct.ExpiresAt,
			Features:            []string{"write"},
		})
		if err == nil {
			resp["entitlement"] = token
			resp["plan"] = validLic.Plan
			resp["kind"] = validLic.Kind
			resp["public_key"] = s.pubB64
		}
	}
	writeJSON(w, http.StatusOK, resp)
}

func (s *server) handleNotifications(w http.ResponseWriter, r *http.Request) {
	deviceID := strings.TrimSpace(r.URL.Query().Get("device_id"))
	fingerprint := strings.TrimSpace(r.URL.Query().Get("business_fingerprint"))
	if len(deviceID) > 256 || len(fingerprint) > 256 {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	now := s.now()
	type notifOut struct {
		ID        string `json:"id"`
		Title     string `json:"title"`
		Body      string `json:"body"`
		URL       string `json:"url"`
		CreatedAt int64  `json:"created_at"`
	}
	out := []notifOut{}
	s.store.view(func(d *storeData) {
		biz := findBusiness(d, fingerprint, deviceID)
		acked := map[string]bool{}
		if deviceID != "" {
			for _, a := range d.Acks {
				if a.DeviceID == deviceID {
					acked[a.NotificationID] = true
				}
			}
		}
		for _, n := range d.Notifications {
			if !n.Active || acked[n.ID] {
				continue
			}
			if n.ExpiresAt != 0 && n.ExpiresAt <= now {
				continue
			}
			match := false
			switch n.TargetType {
			case "broadcast", "":
				match = true
			case "fingerprint":
				match = fingerprint != "" && n.TargetValue == fingerprint
			case "device":
				match = deviceID != "" && n.TargetValue == deviceID
			case "business":
				match = biz != nil && n.TargetValue == biz.ID
			}
			if match {
				out = append(out, notifOut{n.ID, n.Title, n.Body, n.URL, n.CreatedAt})
			}
		}
	})
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "notifications": out})
}

type ackRequest struct {
	DeviceID string   `json:"device_id"`
	IDs      []string `json:"ids"`
}

func (s *server) handleNotificationAck(w http.ResponseWriter, r *http.Request) {
	var req ackRequest
	if !decodeJSON(w, r, &req) {
		return
	}
	req.DeviceID = strings.TrimSpace(req.DeviceID)
	if !validID(req.DeviceID) || len(req.IDs) > 500 {
		writeError(w, http.StatusBadRequest, "invalid_request")
		return
	}
	now := s.now()
	err := s.store.mutate(func(d *storeData) error {
		existing := map[string]bool{}
		for _, a := range d.Acks {
			if a.DeviceID == req.DeviceID {
				existing[a.NotificationID] = true
			}
		}
		for _, id := range req.IDs {
			id = strings.TrimSpace(id)
			if id == "" || len(id) > 128 || existing[id] {
				continue
			}
			d.Acks = append(d.Acks, &Ack{DeviceID: req.DeviceID, NotificationID: id, At: now})
			existing[id] = true
		}
		return nil
	})
	if err != nil {
		writeError(w, http.StatusInternalServerError, "internal_error")
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true})
}
