package main

import (
	"encoding/json"
	"fmt"
	"log"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"
)

// The store is deliberately a single JSON document. The expected scale is a
// single-operator license server (businesses, licenses, activations), not a
// high-write multi-tenant service. Every mutation is serialized by a mutex,
// written to a temp file in the data directory, fsynced, renamed over the
// previous file (keeping it as store.json.bak), and the directory is fsynced.
// That gives atomic, crash-safe, restart-persistent state with zero external
// dependencies. See README.md for the trade-off discussion.

type BusinessInfo struct {
	Name       string `json:"name"`
	OwnerName  string `json:"owner_name"`
	Username   string `json:"username"`
	Phone      string `json:"phone"`
	TaxID      string `json:"tax_id"`
	Address    string `json:"address"`
	OS         string `json:"os"`
	AppVersion string `json:"app_version"`
}

type Business struct {
	ID                  string   `json:"id"`
	DeviceID            string   `json:"device_id"`
	DeviceIDs           []string `json:"device_ids,omitempty"`
	BusinessFingerprint string   `json:"business_fingerprint"`
	// Anti-cheat identity hashes (hex only, domain-separated client-side).
	// Raw serials/MACs/tax ids are never sent or stored.
	DeviceFingerprint      string   `json:"device_fingerprint,omitempty"`
	DeviceSignals          []string `json:"device_signals,omitempty"`
	BusinessIdentityHashes []string `json:"business_identity_hashes,omitempty"`
	// Personal fields below are only populated when the client sent
	// consent=true. Without consent only ids/status/last_seen are kept.
	Name       string `json:"name,omitempty"`
	OwnerName  string `json:"owner_name,omitempty"`
	Username   string `json:"username,omitempty"`
	Phone      string `json:"phone,omitempty"`
	TaxID      string `json:"tax_id,omitempty"`
	Address    string `json:"address,omitempty"`
	OS         string `json:"os,omitempty"`
	AppVersion string `json:"app_version,omitempty"`
	Consent    bool   `json:"consent"`
	// AffiliateID is first-touch attribution (immutable from clients;
	// admin may reassign). Empty = unattributed.
	AffiliateID string `json:"affiliate_id,omitempty"`
	AffiliateAt int64  `json:"affiliate_at,omitempty"`
	Status      string `json:"status"`
	LicenseID   string `json:"license_id,omitempty"`
	FirstSeen   int64  `json:"first_seen"`
	LastSeen    int64  `json:"last_seen"`
	Heartbeats  int64  `json:"heartbeats"`
}

type License struct {
	ID             string `json:"id"`
	CodeHash       string `json:"code_hash"`           // sha256 hex of normalized code; never the code itself
	CodeHint       string `json:"code_hint,omitempty"` // last 4 chars, for admin identification only
	Plan           string `json:"plan"`
	Kind           string `json:"kind"` // "paid" or "trial"
	DurationDays   int    `json:"duration_days"`
	MaxActivations int    `json:"max_activations"`
	Status         string `json:"status"` // "active", "revoked", "disabled"
	Note           string `json:"note,omitempty"`
	// AffiliateID optionally assigns this license to a sales affiliate;
	// PriceMinor is the sale price in تومان minor units (integer) used
	// for commission computation. Existing licenses have price 0.
	AffiliateID string `json:"affiliate_id,omitempty"`
	PriceMinor  int64  `json:"price_minor,omitempty"`
	// CreatedByAffiliateID is set when an affiliate created this
	// license for their own client; empty means admin-created (paid)
	// or system-created (trial).
	CreatedByAffiliateID string `json:"created_by_affiliate_id,omitempty"`
	CreatedAt            int64  `json:"created_at"`
	UpdatedAt            int64  `json:"updated_at"`
}

type Activation struct {
	ID                  string `json:"id"`
	LicenseID           string `json:"license_id"`
	DeviceID            string `json:"device_id"`
	BusinessFingerprint string `json:"business_fingerprint"`
	BusinessID          string `json:"business_id,omitempty"`
	IssuedAt            int64  `json:"issued_at"`
	ExpiresAt           int64  `json:"expires_at"`
	LastSeen            int64  `json:"last_seen,omitempty"`
}

// TrialClaim is a first-class, server-side record of a claimed 14-day
// trial. It exists independently of the client install: deleting local
// client state or reinstalling does not erase it. Only hex hashes of
// device/business identity signals are stored, never raw values.
type TrialClaim struct {
	ID                     string   `json:"id"`
	DeviceFingerprint      string   `json:"device_fingerprint"`
	DeviceSignals          []string `json:"device_signals"`
	BusinessIdentityHashes []string `json:"business_identity_hashes"`
	BusinessFingerprint    string   `json:"business_fingerprint"`
	DeviceID               string   `json:"device_id"`
	ClaimedAt              int64    `json:"claimed_at"`
	ExpiresAt              int64    `json:"expires_at"`
	Status                 string   `json:"status"` // "active", "reset", "expired"
	LicenseID              string   `json:"license_id"`
}

// Affiliate is a sales partner registered by the admin. Only the salted
// PBKDF2 password hash is stored; the generated password is shown once.
type Affiliate struct {
	ID            string `json:"id"`
	Name          string `json:"name"`
	Username      string `json:"username"`
	Email         string `json:"email,omitempty"`
	Phone         string `json:"phone,omitempty"`
	CommissionBps int    `json:"commission_bps"` // 1000 = 10%
	ReferralCode  string `json:"referral_code"`
	PasswordHash  string `json:"password_hash"`
	Active        bool   `json:"active"`
	// Admin-set limits for licenses this affiliate creates for their
	// own clients. Zero/empty means unlimited/all plans.
	MaxDurationDays   int      `json:"max_duration_days,omitempty"`
	AllowedPlans      []string `json:"allowed_plans,omitempty"`
	MinPriceMinor     int64    `json:"min_price_minor,omitempty"`
	MonthlyLicenseCap int      `json:"monthly_license_cap,omitempty"`
	// SessionVersion invalidates affiliate sessions on password
	// reset/change or disable.
	SessionVersion int64 `json:"session_version"`
	CreatedAt      int64 `json:"created_at"`
	UpdatedAt      int64 `json:"updated_at"`
	LastLoginAt    int64 `json:"last_login_at,omitempty"`
}

// Commission is one ledger entry created on a paid activation.
// AmountMinor = PriceMinor * RateBps / 10000 (integer, snapshot rate).
type Commission struct {
	ID           string `json:"id"`
	AffiliateID  string `json:"affiliate_id"`
	BusinessID   string `json:"business_id,omitempty"`
	LicenseID    string `json:"license_id"`
	ActivationID string `json:"activation_id"`
	PriceMinor   int64  `json:"price_minor"`
	RateBps      int    `json:"rate_bps"`
	AmountMinor  int64  `json:"amount_minor"`
	Status       string `json:"status"` // pending|approved|paid|cancelled
	Note         string `json:"note,omitempty"`
	CreatedAt    int64  `json:"created_at"`
	UpdatedAt    int64  `json:"updated_at"`
	PaidAt       int64  `json:"paid_at,omitempty"`
}

type Notification struct {
	ID          string `json:"id"`
	Title       string `json:"title"`
	Body        string `json:"body"`
	URL         string `json:"url,omitempty"`
	TargetType  string `json:"target_type"` // broadcast|fingerprint|device|business
	TargetValue string `json:"target_value,omitempty"`
	Active      bool   `json:"active"`
	CreatedAt   int64  `json:"created_at"`
	ExpiresAt   int64  `json:"expires_at,omitempty"`
}

type Ack struct {
	DeviceID       string `json:"device_id"`
	NotificationID string `json:"notification_id"`
	At             int64  `json:"at"`
}

type AuditEntry struct {
	ID     string `json:"id"`
	At     int64  `json:"at"`
	Actor  string `json:"actor"`
	Action string `json:"action"`
	Detail string `json:"detail,omitempty"`
}

// Admin2FA is the dashboard administrator's TOTP enrollment. The secret is
// stored only in the 0600 store file; recovery codes are stored hashed.
// PendingSecret holds an unconfirmed enrollment (expires quickly) and is
// cleared on confirm. LastUsedStep is the replay-protection watermark.
type Admin2FA struct {
	Enabled        bool     `json:"enabled"`
	Secret         string   `json:"secret,omitempty"`
	PendingSecret  string   `json:"pending_secret,omitempty"`
	PendingExpires int64    `json:"pending_expires,omitempty"`
	RecoveryHashes []string `json:"recovery_hashes,omitempty"`
	LastUsedStep   int64    `json:"last_used_step,omitempty"`
	EnrolledAt     int64    `json:"enrolled_at,omitempty"`
}

type storeData struct {
	Version       int              `json:"version"`
	Admin2FA      *Admin2FA        `json:"admin_2fa,omitempty"`
	Businesses    []*Business      `json:"businesses"`
	Licenses      []*License       `json:"licenses"`
	Activations   []*Activation    `json:"activations"`
	TrialClaims   []*TrialClaim    `json:"trial_claims"`
	Notifications []*Notification  `json:"notifications"`
	Affiliates    []*Affiliate     `json:"affiliates,omitempty"`
	Commissions   []*Commission    `json:"commissions,omitempty"`
	Acks          []*Ack           `json:"acks"`
	Audit         []*AuditEntry    `json:"audit"`
	Counters      map[string]int64 `json:"counters"`
}

func emptyStore() *storeData {
	return &storeData{
		Version:       1,
		Businesses:    []*Business{},
		Licenses:      []*License{},
		Activations:   []*Activation{},
		TrialClaims:   []*TrialClaim{},
		Notifications: []*Notification{},
		Affiliates:    []*Affiliate{},
		Commissions:   []*Commission{},
		Acks:          []*Ack{},
		Audit:         []*AuditEntry{},
		Counters:      map[string]int64{},
	}
}

type store struct {
	mu   sync.RWMutex
	dir  string
	path string
	data *storeData
}

func openStore(dir string) (*store, error) {
	if err := os.MkdirAll(dir, 0o700); err != nil {
		return nil, err
	}
	// Tighten permissions on a pre-existing directory best-effort.
	_ = os.Chmod(dir, 0o700)
	s := &store{dir: dir, path: filepath.Join(dir, "store.json"), data: emptyStore()}
	loaded, err := loadStoreFile(s.path)
	if err != nil {
		if os.IsNotExist(err) {
			// Try the backup before starting empty: a crash between
			// renames must not silently discard all state.
			if bak, berr := loadStoreFile(s.path + ".bak"); berr == nil {
				log.Printf("WARNING: store.json missing, recovered state from store.json.bak")
				s.data = bak
				return s, nil
			}
			return s, nil
		}
		log.Printf("WARNING: store.json unreadable (%v), trying store.json.bak", err)
		bak, berr := loadStoreFile(s.path + ".bak")
		if berr != nil {
			return nil, fmt.Errorf("store.json corrupt and backup unusable: %w", err)
		}
		log.Printf("WARNING: recovered state from store.json.bak")
		s.data = bak
		return s, nil
	}
	s.data = loaded
	return s, nil
}

func loadStoreFile(path string) (*storeData, error) {
	raw, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	d := emptyStore()
	if err := json.Unmarshal(raw, d); err != nil {
		return nil, err
	}
	if d.Counters == nil {
		d.Counters = map[string]int64{}
	}
	if d.Businesses == nil {
		d.Businesses = []*Business{}
	}
	if d.Licenses == nil {
		d.Licenses = []*License{}
	}
	if d.Activations == nil {
		d.Activations = []*Activation{}
	}
	if d.TrialClaims == nil {
		d.TrialClaims = []*TrialClaim{}
	}
	if d.Notifications == nil {
		d.Notifications = []*Notification{}
	}
	if d.Affiliates == nil {
		d.Affiliates = []*Affiliate{}
	}
	if d.Commissions == nil {
		d.Commissions = []*Commission{}
	}
	if d.Acks == nil {
		d.Acks = []*Ack{}
	}
	if d.Audit == nil {
		d.Audit = []*AuditEntry{}
	}
	return d, nil
}

// saveLocked persists s.data atomically. Caller must hold s.mu (write).
func (s *store) saveLocked() error {
	raw, err := json.MarshalIndent(s.data, "", "  ")
	if err != nil {
		return err
	}
	raw = append(raw, '\n')
	tmp, err := os.CreateTemp(s.dir, ".store-*.tmp")
	if err != nil {
		return err
	}
	tmpName := tmp.Name()
	defer os.Remove(tmpName)
	if err := tmp.Chmod(0o600); err != nil {
		tmp.Close()
		return err
	}
	if _, err := tmp.Write(raw); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Sync(); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Close(); err != nil {
		return err
	}
	// Keep the previous good file as .bak before replacing it.
	if prev, err := os.ReadFile(s.path); err == nil && len(prev) > 0 {
		if err := writeFileAtomic(s.dir, s.path+".bak", prev, 0o600); err != nil {
			return err
		}
	}
	if err := os.Rename(tmpName, s.path); err != nil {
		return err
	}
	return fsyncDir(s.dir)
}

func writeFileAtomic(dir, path string, data []byte, perm os.FileMode) error {
	tmp, err := os.CreateTemp(dir, ".tmp-*")
	if err != nil {
		return err
	}
	name := tmp.Name()
	defer os.Remove(name)
	if err := tmp.Chmod(perm); err != nil {
		tmp.Close()
		return err
	}
	if _, err := tmp.Write(data); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Sync(); err != nil {
		tmp.Close()
		return err
	}
	if err := tmp.Close(); err != nil {
		return err
	}
	if err := os.Rename(name, path); err != nil {
		return err
	}
	return fsyncDir(dir)
}

func fsyncDir(dir string) error {
	f, err := os.Open(dir)
	if err != nil {
		return err
	}
	defer f.Close()
	return f.Sync()
}

// mutate runs fn under the write lock and persists. If fn returns an error,
// or persistence fails, in-memory state is rolled back to the pre-call
// snapshot so memory and disk never diverge silently.
func (s *store) mutate(fn func(d *storeData) error) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	snapshot, err := json.Marshal(s.data)
	if err != nil {
		return err
	}
	if err := fn(s.data); err != nil {
		s.restore(snapshot)
		return err
	}
	if err := s.saveLocked(); err != nil {
		s.restore(snapshot)
		return fmt.Errorf("persist: %w", err)
	}
	return nil
}

func (s *store) restore(snapshot []byte) {
	d := emptyStore()
	if err := json.Unmarshal(snapshot, d); err == nil {
		s.data = d
	}
}

func (s *store) view(fn func(d *storeData)) {
	s.mu.RLock()
	defer s.mu.RUnlock()
	fn(s.data)
}

// nextIDLocked must be called inside mutate. IDs are sequential with a
// random-looking prefix derived from the counter only for readability;
// uniqueness comes from the persisted counter.
func nextID(d *storeData, prefix string) string {
	d.Counters[prefix]++
	return fmt.Sprintf("%s_%06d", prefix, d.Counters[prefix])
}

func auditLocked(d *storeData, now int64, actor, action, detail string) {
	d.Audit = append(d.Audit, &AuditEntry{
		ID: nextID(d, "aud"), At: now, Actor: actor, Action: action, Detail: detail,
	})
	// Keep the audit log bounded; oldest entries are dropped first.
	const maxAudit = 5000
	if len(d.Audit) > maxAudit {
		d.Audit = append([]*AuditEntry{}, d.Audit[len(d.Audit)-maxAudit:]...)
	}
}

// --- lookups (callers hold a lock via view/mutate) ---

func findBusiness(d *storeData, fingerprint, deviceID string) *Business {
	if fingerprint != "" {
		for _, b := range d.Businesses {
			if b.BusinessFingerprint == fingerprint {
				return b
			}
		}
	}
	if deviceID != "" {
		for _, b := range d.Businesses {
			if b.DeviceID == deviceID {
				return b
			}
			for _, id := range b.DeviceIDs {
				if id == deviceID {
					return b
				}
			}
		}
	}
	return nil
}

func findBusinessByID(d *storeData, id string) *Business {
	for _, b := range d.Businesses {
		if b.ID == id {
			return b
		}
	}
	return nil
}

func findLicenseByID(d *storeData, id string) *License {
	for _, l := range d.Licenses {
		if l.ID == id {
			return l
		}
	}
	return nil
}

func findLicenseByCodeHash(d *storeData, hash string) *License {
	for _, l := range d.Licenses {
		if l.Kind == "paid" && l.CodeHash == hash {
			return l
		}
	}
	return nil
}

func activationsForLicense(d *storeData, licenseID string) []*Activation {
	var out []*Activation
	for _, a := range d.Activations {
		if a.LicenseID == licenseID {
			out = append(out, a)
		}
	}
	return out
}

func activationForBinding(d *storeData, licenseID, deviceID, fingerprint string) *Activation {
	for _, a := range d.Activations {
		if a.LicenseID == licenseID && a.DeviceID == deviceID && a.BusinessFingerprint == fingerprint {
			return a
		}
	}
	return nil
}

// bestActivationForBinding returns the activation with the latest expiry for
// an exact device+fingerprint binding, regardless of license status.
func bestActivationForBinding(d *storeData, deviceID, fingerprint string) (*Activation, *License) {
	var best *Activation
	var bestLic *License
	for _, a := range d.Activations {
		if a.DeviceID != deviceID || a.BusinessFingerprint != fingerprint {
			continue
		}
		lic := findLicenseByID(d, a.LicenseID)
		if lic == nil {
			continue
		}
		// Prefer a usable (not revoked/disabled) activation over a
		// revoked one, e.g. after renewal with a new code; then the
		// latest expiry.
		usable := lic.Status != "revoked" && lic.Status != "disabled"
		bestUsable := bestLic != nil && bestLic.Status != "revoked" && bestLic.Status != "disabled"
		if best == nil || (usable && !bestUsable) ||
			(usable == bestUsable && a.ExpiresAt > best.ExpiresAt) {
			best, bestLic = a, lic
		}
	}
	if best == nil {
		return nil, nil
	}
	return best, bestLic
}

// bindingStatus derives (status, revoked, expiresAt, validActivation,
// validLicense) for a device+fingerprint pair at time now.
func bindingStatus(d *storeData, deviceID, fingerprint string, now int64) (string, bool, int64, *Activation, *License) {
	act, lic := bestActivationForBinding(d, deviceID, fingerprint)
	if act == nil || lic == nil {
		return "none", false, 0, nil, nil
	}
	if lic.Status == "revoked" || lic.Status == "disabled" {
		return lic.Status, true, act.ExpiresAt, nil, lic
	}
	if act.ExpiresAt <= now {
		return "expired", false, act.ExpiresAt, nil, lic
	}
	if lic.Kind == "trial" {
		return "trial", false, act.ExpiresAt, act, lic
	}
	return "active", false, act.ExpiresAt, act, lic
}

// upsertBusinessLocked records/updates a business from a client payload.
// Without consent, only ids/status/last_seen are stored and any previously
// stored personal fields are cleared.
func upsertBusinessLocked(d *storeData, now int64, deviceID, fingerprint string, consent bool, info BusinessInfo, status, licenseID string, identity identityHashes) *Business {
	b := findBusiness(d, fingerprint, deviceID)
	if b == nil {
		b = &Business{
			ID:                  businessIDFor(fingerprint, deviceID),
			BusinessFingerprint: fingerprint,
			FirstSeen:           now,
			Status:              "none",
		}
		// Extremely unlikely ID collision with a different business:
		// fall back to a counter ID.
		if existing := findBusinessByID(d, b.ID); existing != nil {
			b.ID = nextID(d, "biz")
		}
		d.Businesses = append(d.Businesses, b)
	}
	if b.BusinessFingerprint == "" {
		b.BusinessFingerprint = fingerprint
	}
	if deviceID != "" {
		b.DeviceID = deviceID
		seen := false
		for _, id := range b.DeviceIDs {
			if id == deviceID {
				seen = true
			}
		}
		if !seen {
			b.DeviceIDs = append(b.DeviceIDs, deviceID)
		}
	}
	b.LastSeen = now
	b.Consent = consent
	// Identity hashes are stored regardless of consent: they are the
	// anti-cheat record, and contain no raw personal/device values.
	if identity.DeviceFingerprint != "" {
		b.DeviceFingerprint = identity.DeviceFingerprint
	}
	if len(identity.DeviceSignals) > 0 {
		b.DeviceSignals = append([]string{}, identity.DeviceSignals...)
	}
	if len(identity.BusinessIdentityHashes) > 0 {
		b.BusinessIdentityHashes = append([]string{}, identity.BusinessIdentityHashes...)
	}
	if status != "" {
		b.Status = status
	}
	if licenseID != "" {
		b.LicenseID = licenseID
	}
	if consent {
		// Only overwrite with non-empty values so a partial payload does
		// not erase previously provided details.
		setIf := func(dst *string, v string) {
			if strings.TrimSpace(v) != "" {
				*dst = v
			}
		}
		setIf(&b.Name, info.Name)
		setIf(&b.OwnerName, info.OwnerName)
		setIf(&b.Username, info.Username)
		setIf(&b.Phone, info.Phone)
		setIf(&b.TaxID, info.TaxID)
		setIf(&b.Address, info.Address)
		setIf(&b.OS, info.OS)
		setIf(&b.AppVersion, info.AppVersion)
	} else {
		b.Name, b.OwnerName, b.Username, b.Phone = "", "", "", ""
		b.TaxID, b.Address, b.OS, b.AppVersion = "", "", "", ""
	}
	return b
}

func sortedBusinesses(in []*Business) []*Business {
	out := append([]*Business{}, in...)
	sort.Slice(out, func(i, j int) bool { return out[i].LastSeen > out[j].LastSeen })
	return out
}
