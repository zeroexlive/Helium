package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"sync/atomic"
	"testing"
	"time"
)

type testEnv struct {
	t      *testing.T
	srv    *server
	ts     *httptest.Server
	dir    string
	now    atomic.Int64
	cookie string
	csrf   string
}

func newTestEnv(t *testing.T, mutate func(*config)) *testEnv {
	t.Helper()
	e := &testEnv{t: t, dir: t.TempDir()}
	e.now.Store(1_800_000_000)
	sum := sha256.Sum256([]byte("correct-password"))
	cfg := config{
		DataDir:           e.dir,
		AdminPasswordHash: "sha256:" + hex.EncodeToString(sum[:]),
		Now:               func() time.Time { return time.Unix(e.now.Load(), 0) },
	}
	if mutate != nil {
		mutate(&cfg)
	}
	srv, err := newServer(cfg)
	if err != nil {
		t.Fatalf("newServer: %v", err)
	}
	e.srv = srv
	e.ts = httptest.NewServer(srv.handler())
	t.Cleanup(e.ts.Close)
	return e
}

func (e *testEnv) do(method, path string, body any, headers map[string]string) (int, map[string]any, http.Header) {
	e.t.Helper()
	var reader io.Reader
	if body != nil {
		switch b := body.(type) {
		case string:
			reader = strings.NewReader(b)
		case []byte:
			reader = bytes.NewReader(b)
		default:
			raw, err := json.Marshal(b)
			if err != nil {
				e.t.Fatal(err)
			}
			reader = bytes.NewReader(raw)
		}
	}
	req, err := http.NewRequest(method, e.ts.URL+path, reader)
	if err != nil {
		e.t.Fatal(err)
	}
	if body != nil {
		req.Header.Set("Content-Type", "application/json")
	}
	for k, v := range headers {
		req.Header.Set(k, v)
	}
	resp, err := http.DefaultClient.Do(req)
	if err != nil {
		e.t.Fatal(err)
	}
	defer resp.Body.Close()
	raw, _ := io.ReadAll(resp.Body)
	out := map[string]any{}
	_ = json.Unmarshal(raw, &out)
	return resp.StatusCode, out, resp.Header
}

func (e *testEnv) login() {
	e.t.Helper()
	status, body, header := e.do("POST", "/admin/login", map[string]any{"password": "correct-password"}, nil)
	if status != 200 || body["ok"] != true {
		e.t.Fatalf("login: status=%d body=%v", status, body)
	}
	cookie := header.Get("Set-Cookie")
	if !strings.Contains(cookie, "HttpOnly") || !strings.Contains(cookie, "SameSite=Lax") {
		e.t.Fatalf("session cookie missing HttpOnly/SameSite=Lax: %q", cookie)
	}
	e.cookie = strings.Split(cookie, ";")[0]
	e.csrf, _ = body["csrf_token"].(string)
	if e.csrf == "" {
		e.t.Fatal("login returned no csrf_token")
	}
}

func (e *testEnv) admin(method, path string, body any) (int, map[string]any) {
	e.t.Helper()
	headers := map[string]string{"Cookie": e.cookie}
	if method != "GET" {
		headers["X-CSRF-Token"] = e.csrf
	}
	status, out, _ := e.do(method, path, body, headers)
	return status, out
}

func (e *testEnv) createLicense(plan string, days, max int) (string, string) {
	e.t.Helper()
	status, body := e.admin("POST", "/admin/api/licenses", map[string]any{
		"plan": plan, "duration_days": days, "max_activations": max, "note": "test",
	})
	if status != 200 {
		e.t.Fatalf("create license: %d %v", status, body)
	}
	code, _ := body["code"].(string)
	lic, _ := body["license"].(map[string]any)
	id, _ := lic["id"].(string)
	if code == "" || id == "" {
		e.t.Fatalf("create license response: %v", body)
	}
	return code, id
}

func hashHex(s string) string {
	sum := sha256.Sum256([]byte(s))
	return hex.EncodeToString(sum[:])
}

func activateBody(code, device, fingerprint string) map[string]any {
	return map[string]any{
		"code": code, "device_id": device, "business_fingerprint": fingerprint,
		"device_fingerprint": hashHex("device-fp:" + device),
		"device_signals": []string{
			hashHex("signal-a:" + device), hashHex("signal-b:" + device),
			hashHex("signal-c:" + device),
		},
		"business_identity_hashes": []string{hashHex("identity:" + fingerprint)},
		"consent":                  true,
		"business": map[string]any{
			"name": "Acme Shop", "owner_name": "Owner One", "username": "acme",
			"phone": "09120000000", "tax_id": "1234567890", "address": "1 Main St",
			"os": "linux", "app_version": "1.0.0",
		},
	}
}

func TestHealthAndEntitlementVerifyTamper(t *testing.T) {
	e := newTestEnv(t, nil)
	status, body, _ := e.do("GET", "/api/v1/health", nil, nil)
	if status != 200 || body["ok"] != true || body["version"] != "1" {
		t.Fatalf("health: %d %v", status, body)
	}
	pubB64, _ := body["public_key"].(string)
	pub, err := base64.StdEncoding.DecodeString(pubB64)
	if err != nil || len(pub) != ed25519.PublicKeySize {
		t.Fatalf("public_key not base64 raw 32 bytes: %q err=%v", pubB64, err)
	}
	if int64(body["server_time"].(float64)) != e.now.Load() {
		t.Fatalf("server_time mismatch: %v", body["server_time"])
	}

	e.login()
	code, _ := e.createLicense("pro", 365, 1)
	if !regexp.MustCompile(`^HELIUM-[A-Z2-9]{4}-[A-Z2-9]{4}-[A-Z2-9]{4}-[A-Z2-9]{4}$`).MatchString(code) {
		t.Fatalf("code format: %q", code)
	}
	// Only the hash is stored; the plaintext code must not appear on disk.
	raw, err := os.ReadFile(filepath.Join(e.dir, "store.json"))
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(string(raw), code) || strings.Contains(string(raw), normalizeCode(code)) {
		t.Fatal("plaintext license code found in store.json")
	}
	// Signing key file is 0600.
	info, err := os.Stat(filepath.Join(e.dir, "signing_key"))
	if err != nil {
		t.Fatal(err)
	}
	if info.Mode().Perm() != 0o600 {
		t.Fatalf("signing_key mode %o, want 600", info.Mode().Perm())
	}

	status, body, _ = e.do("POST", "/api/v1/license/activate", activateBody(code, "dev-1", "fp-1"), nil)
	if status != 200 || body["ok"] != true || body["kind"] != "paid" || body["plan"] != "pro" {
		t.Fatalf("activate: %d %v", status, body)
	}
	token, _ := body["entitlement"].(string)
	payload, ok := verifyEntitlement(ed25519.PublicKey(pub), token)
	if !ok {
		t.Fatal("entitlement signature did not verify")
	}
	if payload.V != 1 || payload.DeviceID != "dev-1" || payload.BusinessFingerprint != "fp-1" ||
		payload.Kind != "paid" || len(payload.Features) != 1 || payload.Features[0] != "write" {
		t.Fatalf("payload: %+v", payload)
	}
	if payload.ExpiresAt != e.now.Load()+365*86400 {
		t.Fatalf("expires_at %d", payload.ExpiresAt)
	}
	// Tamper: change expiry in payload, keep old signature.
	parts := strings.Split(token, ".")
	rawPayload, _ := base64.RawURLEncoding.DecodeString(parts[0])
	tampered := strings.Replace(string(rawPayload),
		fmt.Sprint(payload.ExpiresAt), fmt.Sprint(payload.ExpiresAt+999999), 1)
	forged := base64.RawURLEncoding.EncodeToString([]byte(tampered)) + "." + parts[1]
	if _, ok := verifyEntitlement(ed25519.PublicKey(pub), forged); ok {
		t.Fatal("tampered entitlement verified")
	}
	if _, ok := verifyEntitlement(ed25519.PublicKey(pub), token+"x"); ok {
		t.Fatal("corrupted entitlement verified")
	}
}

func TestAdminAuthAndCSRF(t *testing.T) {
	e := newTestEnv(t, nil)
	// Unauthenticated admin API.
	status, body, _ := e.do("GET", "/admin/api/stats", nil, nil)
	if status != 401 || body["ok"] != false {
		t.Fatalf("unauth stats: %d %v", status, body)
	}
	// Wrong password.
	status, _, _ = e.do("POST", "/admin/login", map[string]any{"password": "wrong"}, nil)
	if status != 401 {
		t.Fatalf("wrong login status %d", status)
	}
	e.login()
	// Mutation without CSRF token is rejected.
	status, body, _ = e.do("POST", "/admin/api/licenses",
		map[string]any{"plan": "pro"}, map[string]string{"Cookie": e.cookie})
	if status != 403 || body["error"] != "csrf_failed" {
		t.Fatalf("missing CSRF: %d %v", status, body)
	}
	// Mutation with wrong CSRF token is rejected.
	status, _, _ = e.do("POST", "/admin/api/licenses",
		map[string]any{"plan": "pro"},
		map[string]string{"Cookie": e.cookie, "X-CSRF-Token": "bogus"})
	if status != 403 {
		t.Fatalf("wrong CSRF status %d", status)
	}
	// With CSRF it works.
	status, _ = e.admin("POST", "/admin/api/licenses", map[string]any{"plan": "pro"})
	if status != 200 {
		t.Fatalf("create with CSRF status %d", status)
	}
	// /admin/me reflects the session, logout ends it.
	status, body, _ = e.do("GET", "/admin/me", nil, map[string]string{"Cookie": e.cookie})
	if status != 200 || body["authenticated"] != true {
		t.Fatalf("me: %d %v", status, body)
	}
	status, _ = e.admin("POST", "/admin/logout", map[string]any{})
	if status != 200 {
		t.Fatalf("logout status %d", status)
	}
	// Note: logout clears the cookie client-side; the stateless signed
	// cookie itself remains valid until expiry if replayed, which is the
	// documented trade-off. The dashboard discards it.
	_, body, _ = e.do("GET", "/admin/me", nil, nil)
	if body["authenticated"] != false {
		t.Fatalf("me without cookie: %v", body)
	}
	// Dashboard page is served with no external assets.
	resp, err := http.Get(e.ts.URL + "/admin")
	if err != nil {
		t.Fatal(err)
	}
	defer resp.Body.Close()
	page, _ := io.ReadAll(resp.Body)
	if resp.StatusCode != 200 || !strings.Contains(string(page), "پنل مدیریت هلیوم") {
		t.Fatalf("admin page status %d", resp.StatusCode)
	}
	if strings.Contains(string(page), "http://") || strings.Contains(string(page), "https://cdn") {
		t.Fatal("dashboard references external assets")
	}
	if strings.Contains(string(page), ".innerHTML") {
		t.Fatal("dashboard uses innerHTML (user data must go through textContent)")
	}
}

func TestLicenseMaxRevokeDisableExtend(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	code, licID := e.createLicense("pro", 30, 1)

	status, first, _ := e.do("POST", "/api/v1/license/activate", activateBody(code, "dev-1", "fp-1"), nil)
	if status != 200 {
		t.Fatalf("activate: %d %v", status, first)
	}
	// Same binding re-activate: same expiry, no extra slot consumed.
	status, again, _ := e.do("POST", "/api/v1/license/activate", activateBody(code, "dev-1", "fp-1"), nil)
	if status != 200 || again["expires_at"] != first["expires_at"] {
		t.Fatalf("re-activate: %d %v vs %v", status, again, first)
	}
	// Different binding exceeds max=1.
	status, body, _ := e.do("POST", "/api/v1/license/activate", activateBody(code, "dev-2", "fp-2"), nil)
	if status != 409 || body["error"] != "max_activations_reached" {
		t.Fatalf("max activations: %d %v", status, body)
	}
	// Extend pushes the activation expiry out by the given days.
	status, _ = e.admin("POST", "/admin/api/licenses/"+licID+"/extend", map[string]any{"days": 10})
	if status != 200 {
		t.Fatalf("extend status %d", status)
	}
	_, hb, _ := e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": true,
		"business": map[string]any{"name": "Acme Shop"},
	}, nil)
	if int64(hb["expires_at"].(float64)) != e.now.Load()+40*86400 || hb["entitlement"] == nil {
		t.Fatalf("heartbeat after extend: %v", hb)
	}
	// Disable: heartbeat reports revoked with no entitlement; enable restores.
	e.admin("POST", "/admin/api/licenses/"+licID+"/disable", map[string]any{})
	_, hb, _ = e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": false,
	}, nil)
	if hb["revoked"] != true || hb["status"] != "disabled" || hb["entitlement"] != nil {
		t.Fatalf("heartbeat disabled: %v", hb)
	}
	e.admin("POST", "/admin/api/licenses/"+licID+"/enable", map[string]any{})
	_, hb, _ = e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": false,
	}, nil)
	if hb["revoked"] != false || hb["entitlement"] == nil {
		t.Fatalf("heartbeat re-enabled: %v", hb)
	}
	// Revoke: activation and heartbeat both refuse.
	e.admin("POST", "/admin/api/licenses/"+licID+"/revoke", map[string]any{})
	status, body, _ = e.do("POST", "/api/v1/license/activate", activateBody(code, "dev-1", "fp-1"), nil)
	if status != 403 || body["error"] != "license_revoked" {
		t.Fatalf("activate revoked: %d %v", status, body)
	}
	_, hb, _ = e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": false,
		"license_id": licID,
	}, nil)
	if hb["revoked"] != true || hb["status"] != "revoked" || hb["entitlement"] != nil {
		t.Fatalf("heartbeat revoked: %v", hb)
	}
	// Unknown code is a generic error.
	status, body, _ = e.do("POST", "/api/v1/license/activate",
		activateBody("HELIUM-AAAA-AAAA-AAAA-AAAA", "dev-9", "fp-9"), nil)
	if status != 400 || body["error"] != "invalid_code" {
		t.Fatalf("unknown code: %d %v", status, body)
	}
}

func TestTrialOnceFourteenDays(t *testing.T) {
	e := newTestEnv(t, nil)
	// Trim + case-insensitive trial code.
	status, body, _ := e.do("POST", "/api/v1/trial/activate",
		activateBody("  helium ", "dev-1", "fp-1"), nil)
	if status != 200 || body["kind"] != "trial" || body["plan"] != "trial" {
		t.Fatalf("trial: %d %v", status, body)
	}
	if int64(body["expires_at"].(float64)) != e.now.Load()+14*86400 {
		t.Fatalf("trial expiry %v, want +14d", body["expires_at"])
	}
	// Idempotent re-activation of the same binding.
	status, again, _ := e.do("POST", "/api/v1/trial/activate",
		activateBody("Helium", "dev-1", "fp-1"), nil)
	if status != 200 || again["expires_at"] != body["expires_at"] {
		t.Fatalf("trial re-activate: %d %v", status, again)
	}
	// Same fingerprint, new device: blocked.
	status, body, _ = e.do("POST", "/api/v1/trial/activate",
		activateBody("Helium", "dev-2", "fp-1"), nil)
	if status != 409 || body["error"] != "trial_already_used" {
		t.Fatalf("trial same fingerprint: %d %v", status, body)
	}
	// Same device, new fingerprint: blocked.
	status, body, _ = e.do("POST", "/api/v1/trial/activate",
		activateBody("Helium", "dev-1", "fp-2"), nil)
	if status != 409 || body["error"] != "trial_already_used" {
		t.Fatalf("trial same device: %d %v", status, body)
	}
	// After expiry the same binding cannot retrial, and heartbeat says expired.
	e.now.Add(15 * 86400)
	status, body, _ = e.do("POST", "/api/v1/trial/activate",
		activateBody("Helium", "dev-1", "fp-1"), nil)
	if status != 409 {
		t.Fatalf("trial after expiry: %d %v", status, body)
	}
	_, hb, _ := e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": false,
	}, nil)
	if hb["status"] != "expired" || hb["entitlement"] != nil || hb["revoked"] != false {
		t.Fatalf("heartbeat expired trial: %v", hb)
	}
	// A genuinely new business can still trial.
	status, _, _ = e.do("POST", "/api/v1/trial/activate",
		activateBody("Helium", "dev-3", "fp-3"), nil)
	if status != 200 {
		t.Fatalf("new trial status %d", status)
	}
	// Trial without a device fingerprint hash is refused (server-claimed).
	noFP := activateBody("Helium", "dev-5", "fp-5")
	delete(noFP, "device_fingerprint")
	status, body, _ = e.do("POST", "/api/v1/trial/activate", noFP, nil)
	if status != 400 || body["error"] != "invalid_request" {
		t.Fatalf("trial without device_fingerprint: %d %v", status, body)
	}
	// Wrong code on the trial endpoint.
	status, body, _ = e.do("POST", "/api/v1/trial/activate",
		activateBody("HELIUM-AAAA-AAAA-AAAA-AAAA", "dev-4", "fp-4"), nil)
	if status != 400 || body["error"] != "invalid_code" {
		t.Fatalf("trial wrong code: %d %v", status, body)
	}
}

func TestRenewExtendsFromCurrentExpiry(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	code1, _ := e.createLicense("pro", 30, 1)
	status, first, _ := e.do("POST", "/api/v1/license/activate", activateBody(code1, "dev-1", "fp-1"), nil)
	if status != 200 {
		t.Fatalf("activate: %d %v", status, first)
	}
	firstExpiry := int64(first["expires_at"].(float64))

	// Renew 10 days later with a new 30-day code: expiry = old expiry + 30d,
	// not now + 30d.
	e.now.Add(10 * 86400)
	e.login() // session TTL elapsed with the fake clock
	code2, _ := e.createLicense("pro", 30, 1)
	status, renewed, _ := e.do("POST", "/api/v1/license/renew", activateBody(code2, "dev-1", "fp-1"), nil)
	if status != 200 {
		t.Fatalf("renew: %d %v", status, renewed)
	}
	if int64(renewed["expires_at"].(float64)) != firstExpiry+30*86400 {
		t.Fatalf("renew expiry %v want %d", renewed["expires_at"], firstExpiry+30*86400)
	}
	// Renewing again with the same code does not double-extend.
	status, again, _ := e.do("POST", "/api/v1/license/renew", activateBody(code2, "dev-1", "fp-1"), nil)
	if status != 200 || again["expires_at"] != renewed["expires_at"] {
		t.Fatalf("renew same code: %d %v", status, again)
	}
	// Renew after everything expired extends from now.
	e.now.Store(firstExpiry + 100*86400)
	e.login()
	code3, _ := e.createLicense("pro", 30, 1)
	status, renewed, _ = e.do("POST", "/api/v1/license/renew", activateBody(code3, "dev-1", "fp-1"), nil)
	if status != 200 || int64(renewed["expires_at"].(float64)) != e.now.Load()+30*86400 {
		t.Fatalf("renew after expiry: %d %v", status, renewed)
	}
	// Trial code cannot be used to renew.
	status, body, _ := e.do("POST", "/api/v1/license/renew", activateBody("Helium", "dev-1", "fp-1"), nil)
	if status != 400 {
		t.Fatalf("renew with trial code: %d %v", status, body)
	}
}

func TestBusinessRegisterSearchAndConsent(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	// Consented heartbeat stores business details.
	status, hb, _ := e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": true,
		"business": map[string]any{
			"name": "Acme Shop", "owner_name": "Owner One", "phone": "09120000000",
			"tax_id": "1234567890", "address": "1 Main St",
		},
		"app_version": "2.0.0", "os": "linux",
	}, nil)
	if status != 200 || hb["status"] != "none" || hb["revoked"] != false {
		t.Fatalf("heartbeat: %d %v", status, hb)
	}
	// Non-consented heartbeat stores only ids/status/last_seen.
	e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-2", "business_fingerprint": "fp-2", "consent": false,
		"business": map[string]any{"name": "Secret Shop", "phone": "0999"},
	}, nil)

	_, list := e.admin("GET", "/admin/api/businesses?q=acme", nil)
	bizs, _ := list["businesses"].([]any)
	if len(bizs) != 1 {
		t.Fatalf("search acme: %v", list)
	}
	biz := bizs[0].(map[string]any)
	if biz["name"] != "Acme Shop" || biz["app_version"] != "2.0.0" || biz["os"] != "linux" {
		t.Fatalf("business fields: %v", biz)
	}
	// Search by phone and tax id.
	for _, q := range []string{"09120000000", "1234567890", "Owner"} {
		_, list = e.admin("GET", "/admin/api/businesses?q="+q, nil)
		if list["total"].(float64) != 1 {
			t.Fatalf("search %q total %v", q, list["total"])
		}
	}
	// The non-consented business must not leak its name anywhere.
	_, list = e.admin("GET", "/admin/api/businesses?q=Secret", nil)
	if list["total"].(float64) != 0 {
		t.Fatalf("non-consent name searchable: %v", list)
	}
	_, list = e.admin("GET", "/admin/api/businesses", nil)
	if list["total"].(float64) != 2 {
		t.Fatalf("business total %v", list["total"])
	}
	// Detail view.
	id := biz["id"].(string)
	status, detail := e.admin("GET", "/admin/api/businesses/"+id, nil)
	if status != 200 || detail["business"].(map[string]any)["id"] != id {
		t.Fatalf("detail: %d %v", status, detail)
	}
	// Stats reflect registrations.
	_, stats := e.admin("GET", "/admin/api/stats", nil)
	if stats["businesses"].(float64) != 2 {
		t.Fatalf("stats: %v", stats)
	}
}

func TestNotificationsTargetingAckDeactivate(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	// Register two businesses so business-id targeting can resolve.
	e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": true,
		"business": map[string]any{"name": "Acme"},
	}, nil)
	_, list := e.admin("GET", "/admin/api/businesses?q=acme", nil)
	bizID := list["businesses"].([]any)[0].(map[string]any)["id"].(string)

	mk := func(title, targetType, targetValue string) string {
		status, body := e.admin("POST", "/admin/api/notifications", map[string]any{
			"title": title, "body": "body of " + title, "url": "https://example.com/x",
			"target_type": targetType, "target_value": targetValue,
		})
		if status != 200 {
			t.Fatalf("create notification %s: %d %v", title, status, body)
		}
		return body["notification"].(map[string]any)["id"].(string)
	}
	broadcastID := mk("Broadcast", "broadcast", "")
	mk("ForFP", "fingerprint", "fp-1")
	mk("ForDevice", "device", "dev-1")
	mk("ForBusiness", "business", bizID)
	mk("ForOther", "fingerprint", "fp-other")

	titles := func(device, fp string) map[string]bool {
		_, body, _ := e.do("GET",
			"/api/v1/notifications?device_id="+device+"&business_fingerprint="+fp, nil, nil)
		out := map[string]bool{}
		for _, n := range body["notifications"].([]any) {
			out[n.(map[string]any)["title"].(string)] = true
		}
		return out
	}
	got := titles("dev-1", "fp-1")
	for _, want := range []string{"Broadcast", "ForFP", "ForDevice", "ForBusiness"} {
		if !got[want] {
			t.Fatalf("dev-1 missing %q: %v", want, got)
		}
	}
	if got["ForOther"] {
		t.Fatal("dev-1 received another business's notification")
	}
	got = titles("dev-9", "fp-9")
	if !got["Broadcast"] || len(got) != 1 {
		t.Fatalf("unknown device notifications: %v", got)
	}
	// Ack removes it for that device only.
	status, _, _ := e.do("POST", "/api/v1/notifications/ack", map[string]any{
		"device_id": "dev-1", "ids": []string{broadcastID},
	}, nil)
	if status != 200 {
		t.Fatalf("ack status %d", status)
	}
	if titles("dev-1", "fp-1")["Broadcast"] {
		t.Fatal("acked notification still delivered")
	}
	if !titles("dev-9", "fp-9")["Broadcast"] {
		t.Fatal("ack leaked to another device")
	}
	// Deactivate removes it for everyone.
	e.admin("POST", "/admin/api/notifications/"+broadcastID+"/deactivate", map[string]any{})
	if titles("dev-9", "fp-9")["Broadcast"] {
		t.Fatal("deactivated notification still delivered")
	}
	// Invalid URL scheme rejected.
	status, _ = e.admin("POST", "/admin/api/notifications", map[string]any{
		"title": "x", "body": "y", "url": "javascript:alert(1)", "target_type": "broadcast",
	})
	if status != 400 {
		t.Fatalf("javascript URL status %d", status)
	}
}

func TestPersistenceRestart(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	code, _ := e.createLicense("pro", 365, 1)
	e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1", "consent": true,
		"business": map[string]any{"name": "Acme Shop"},
	}, nil)
	_, health1, _ := e.do("GET", "/api/v1/health", nil, nil)

	// Simulate a restart: a brand-new server over the same data dir.
	sum := sha256.Sum256([]byte("correct-password"))
	srv2, err := newServer(config{
		DataDir:           e.dir,
		AdminPasswordHash: "sha256:" + hex.EncodeToString(sum[:]),
		Now:               func() time.Time { return time.Unix(e.now.Load(), 0) },
	})
	if err != nil {
		t.Fatal(err)
	}
	ts2 := httptest.NewServer(srv2.handler())
	defer ts2.Close()
	e2 := &testEnv{t: t, srv: srv2, ts: ts2, dir: e.dir}
	e2.now.Store(e.now.Load())

	_, health2, _ := e2.do("GET", "/api/v1/health", nil, nil)
	if health2["public_key"] != health1["public_key"] {
		t.Fatal("public key changed across restart")
	}
	// The pre-restart session cookie still works (persisted session secret).
	status, body, _ := e2.do("GET", "/admin/me", nil, map[string]string{"Cookie": e.cookie})
	if status != 200 || body["authenticated"] != true {
		t.Fatalf("session after restart: %d %v", status, body)
	}
	// The license created before restart still activates.
	status, body, _ = e2.do("POST", "/api/v1/license/activate", activateBody(code, "dev-1", "fp-1"), nil)
	if status != 200 {
		t.Fatalf("activate after restart: %d %v", status, body)
	}
	// Business survived.
	e2.cookie, e2.csrf = e.cookie, e.csrf
	_, list := e2.admin("GET", "/admin/api/businesses?q=acme", nil)
	if list["total"].(float64) != 1 {
		t.Fatalf("businesses after restart: %v", list)
	}
	// A .bak backup exists after mutations.
	if _, err := os.Stat(filepath.Join(e.dir, "store.json.bak")); err != nil {
		t.Fatalf("store.json.bak missing: %v", err)
	}
}

func TestBodySizeAndRateLimits(t *testing.T) {
	e := newTestEnv(t, nil)
	big := `{"device_id":"` + strings.Repeat("x", 70<<10) + `"}`
	status, body, _ := e.do("POST", "/api/v1/business/heartbeat", big, nil)
	if status != 413 || body["error"] != "request_too_large" {
		t.Fatalf("oversize body: %d %v", status, body)
	}
	status, body, _ = e.do("POST", "/api/v1/business/heartbeat", "{not json", nil)
	if status != 400 || body["error"] != "invalid_json" {
		t.Fatalf("invalid json: %d %v", status, body)
	}

	// Rate limit: tiny allowance, then 429.
	e2 := newTestEnv(t, func(c *config) {
		c.RateLimit = 3
		c.RateWindow = time.Minute
	})
	for i := 0; i < 3; i++ {
		status, _, _ := e2.do("GET", "/api/v1/health", nil, nil)
		if status != 200 {
			t.Fatalf("request %d status %d", i, status)
		}
	}
	status, body, _ = e2.do("GET", "/api/v1/health", nil, nil)
	if status != 429 || body["error"] != "rate_limited" {
		t.Fatalf("rate limited: %d %v", status, body)
	}

	// Login rate limit is separate and stricter.
	e3 := newTestEnv(t, func(c *config) {
		c.LoginRateLimit = 2
		c.LoginWindow = 5 * time.Minute
	})
	for i := 0; i < 2; i++ {
		e3.do("POST", "/admin/login", map[string]any{"password": "wrong"}, nil)
	}
	status, body, _ = e3.do("POST", "/admin/login", map[string]any{"password": "correct-password"}, nil)
	if status != 429 {
		t.Fatalf("login rate limit: %d %v", status, body)
	}
}

func TestPasswordFormatsAndStartupRefusal(t *testing.T) {
	// No auth configured and not dev: refuse to start.
	if _, err := newServer(config{DataDir: t.TempDir()}); err == nil {
		t.Fatal("server started without admin credentials")
	}
	// Dev mode allows 'admin'.
	e := newTestEnv(t, func(c *config) {
		c.AdminPasswordHash = ""
		c.Dev = true
	})
	status, _, _ := e.do("POST", "/admin/login", map[string]any{"password": "admin"}, nil)
	if status != 200 {
		t.Fatalf("dev login status %d", status)
	}
	// Admin token works as the password.
	e2 := newTestEnv(t, func(c *config) {
		c.AdminPasswordHash = ""
		c.AdminToken = "s3cret-token-value"
	})
	status, _, _ = e2.do("POST", "/admin/login", map[string]any{"password": "s3cret-token-value"}, nil)
	if status != 200 {
		t.Fatalf("token login status %d", status)
	}
	// pbkdf2 hash format.
	hash, err := makePasswordHash("hunter2", 1000)
	if err != nil {
		t.Fatal(err)
	}
	if !verifyPasswordHash(hash, "hunter2") || verifyPasswordHash(hash, "hunter3") {
		t.Fatal("pbkdf2 verify failed")
	}
	e3 := newTestEnv(t, func(c *config) { c.AdminPasswordHash = hash })
	status, _, _ = e3.do("POST", "/admin/login", map[string]any{"password": "hunter2"}, nil)
	if status != 200 {
		t.Fatalf("pbkdf2 login status %d", status)
	}
	// Garbage hash format refuses startup.
	if _, err := newServer(config{DataDir: t.TempDir(), AdminPasswordHash: "md5:abc"}); err == nil {
		t.Fatal("server started with unsupported password hash format")
	}
}

func TestConcurrentActivationMaxOne(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	code, _ := e.createLicense("pro", 365, 1)
	var wg sync.WaitGroup
	var successes atomic.Int64
	for i := 0; i < 8; i++ {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			body := activateBody(code, fmt.Sprintf("dev-%d", i), fmt.Sprintf("fp-%d", i))
			raw, _ := json.Marshal(body)
			resp, err := http.Post(e.ts.URL+"/api/v1/license/activate",
				"application/json", bytes.NewReader(raw))
			if err != nil {
				return
			}
			defer resp.Body.Close()
			if resp.StatusCode == 200 {
				successes.Add(1)
			}
		}(i)
	}
	wg.Wait()
	if successes.Load() != 1 {
		t.Fatalf("concurrent activations succeeded %d times, want exactly 1", successes.Load())
	}
}

func TestAuditLogRecorded(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	code, licID := e.createLicense("pro", 365, 1)
	e.do("POST", "/api/v1/license/activate", activateBody(code, "dev-1", "fp-1"), nil)
	e.admin("POST", "/admin/api/licenses/"+licID+"/revoke", map[string]any{})
	_, body := e.admin("GET", "/admin/api/audit", nil)
	actions := map[string]bool{}
	for _, entry := range body["audit"].([]any) {
		actions[entry.(map[string]any)["action"].(string)] = true
	}
	for _, want := range []string{"admin.login", "license.create", "license.activate", "license.revoke"} {
		if !actions[want] {
			t.Fatalf("audit missing %q: %v", want, actions)
		}
	}
}

func TestTrialAntiCheatClaims(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()

	// Raw fixture signal values exist only client-side in this test; the
	// client sends domain-separated hex hashes of them, never the raw
	// strings. The store must contain the hashes, not the raw fixtures.
	rawSignals := []string{
		"RAW-MOTHERBOARD-SERIAL-XYZ-123",
		"RAW-DISK-SERIAL-ABC-987",
		"RAW-MAC-AA-BB-CC-DD-EE-FF",
	}
	rawIdentity := "RAW-TAX-ID-1234567890"
	signals := []string{
		hashHex("helium-device-signal:v1:" + rawSignals[0]),
		hashHex("helium-device-signal:v1:" + rawSignals[1]),
		hashHex("helium-device-signal:v1:" + rawSignals[2]),
	}
	identity := []string{hashHex("helium-business-identity:v1:" + rawIdentity)}
	deviceFP := hashHex("helium-device-fingerprint:v1:" + rawSignals[0] + rawSignals[1])

	trial := func(device, fp, devFP string, sigs, ids []string) (int, map[string]any) {
		body := activateBody("Helium", device, fp)
		body["device_fingerprint"] = devFP
		body["device_signals"] = sigs
		body["business_identity_hashes"] = ids
		status, out, _ := e.do("POST", "/api/v1/trial/activate", body, nil)
		return status, out
	}

	// Initial claim.
	status, body := trial("dev-A", "fp-A", deviceFP, signals, identity)
	if status != 200 || body["kind"] != "trial" {
		t.Fatalf("initial trial claim: %d %v", status, body)
	}
	claimExpiry := body["expires_at"]

	// Idempotent resume: exact same device_id+business_fingerprint.
	status, body = trial("dev-A", "fp-A", deviceFP, signals, identity)
	if status != 200 || body["expires_at"] != claimExpiry {
		t.Fatalf("trial resume: %d %v", status, body)
	}

	// Uninstall/reinstall simulation: fresh device_id and business
	// fingerprint, but the same device fingerprint/signals -> refused.
	status, body = trial("dev-B-new-install", "fp-B-new", deviceFP, signals, identity)
	if status != 409 || body["error"] != "trial_already_used" {
		t.Fatalf("reinstall same device fingerprint: %d %v", status, body)
	}
	// Forged device fingerprint but >=2 overlapping device signals.
	status, body = trial("dev-C", "fp-C", hashHex("forged-fp"),
		[]string{signals[0], signals[1], hashHex("other-signal")},
		[]string{hashHex("other-identity")})
	if status != 409 || body["error"] != "trial_already_used" {
		t.Fatalf("reinstall >=2 signal overlap: %d %v", status, body)
	}
	// Same business identity hash on a completely different device.
	status, body = trial("dev-D", "fp-D", hashHex("different-device"),
		[]string{hashHex("sig-d1"), hashHex("sig-d2")}, identity)
	if status != 409 || body["error"] != "trial_already_used" {
		t.Fatalf("same business identity: %d %v", status, body)
	}
	// Raw (non-hex) signal values are rejected outright, never stored.
	status, body = trial("dev-E", "fp-E", hashHex("device-e"),
		[]string{rawSignals[0]}, []string{hashHex("identity-e")})
	if status != 400 || body["error"] != "invalid_request" {
		t.Fatalf("raw signal value: %d %v", status, body)
	}

	// A genuinely different device+business is allowed.
	status, body = trial("dev-F", "fp-F", hashHex("device-f"),
		[]string{hashHex("sig-f1"), hashHex("sig-f2")},
		[]string{hashHex("identity-f")})
	if status != 200 {
		t.Fatalf("different device+business trial: %d %v", status, body)
	}

	// Admin: list + search claims; reset requires auth + CSRF.
	status, _, _ = e.do("GET", "/admin/api/trial-claims", nil, nil)
	if status != 401 {
		t.Fatalf("unauth trial-claims status %d", status)
	}
	_, list := e.admin("GET", "/admin/api/trial-claims?q=dev-A", nil)
	claims, _ := list["trial_claims"].([]any)
	if len(claims) != 1 {
		t.Fatalf("search claims dev-A: %v", list)
	}
	claim := claims[0].(map[string]any)
	claimID, _ := claim["id"].(string)
	if claim["status"] != "active" || claim["device_fingerprint"] != deviceFP ||
		claim["license_id"] == "" || claim["claimed_at"] == nil {
		t.Fatalf("claim record: %v", claim)
	}
	// Search by identity hash fragment.
	_, list = e.admin("GET", "/admin/api/trial-claims?q="+identity[0][:16], nil)
	if list["total"].(float64) != 1 {
		t.Fatalf("search claims by identity hash: %v", list)
	}
	status, _, _ = e.do("POST", "/admin/api/trial-claims/"+claimID+"/reset",
		map[string]any{}, map[string]string{"Cookie": e.cookie})
	if status != 403 {
		t.Fatalf("reset without CSRF status %d", status)
	}

	// Admin reset (legitimate hardware change) -> new claim allowed with
	// the same signals/identity, and the old trial license is disabled.
	status, _ = e.admin("POST", "/admin/api/trial-claims/"+claimID+"/reset", map[string]any{})
	if status != 200 {
		t.Fatalf("reset claim status %d", status)
	}
	_, hb, _ := e.do("POST", "/api/v1/business/heartbeat", map[string]any{
		"device_id": "dev-A", "business_fingerprint": "fp-A", "consent": false,
		"device_fingerprint": deviceFP, "device_signals": signals,
		"business_identity_hashes": identity,
	}, nil)
	if hb["revoked"] != true || hb["entitlement"] != nil {
		t.Fatalf("heartbeat after claim reset: %v", hb)
	}
	status, body = trial("dev-G-new-hardware", "fp-G", deviceFP, signals, identity)
	if status != 200 {
		t.Fatalf("trial after admin reset: %d %v", status, body)
	}
	// Audit log records the reset.
	_, audit := e.admin("GET", "/admin/api/audit", nil)
	foundReset := false
	for _, entry := range audit["audit"].([]any) {
		if entry.(map[string]any)["action"] == "trial.reset" {
			foundReset = true
		}
	}
	if !foundReset {
		t.Fatal("audit log missing trial.reset")
	}

	// Store contains hashes only -- no raw fixture signal/identity strings.
	raw, err := os.ReadFile(filepath.Join(e.dir, "store.json"))
	if err != nil {
		t.Fatal(err)
	}
	for _, rawValue := range append(append([]string{}, rawSignals...), rawIdentity) {
		if strings.Contains(string(raw), rawValue) {
			t.Fatalf("raw signal value %q found in store.json", rawValue)
		}
	}
	for _, h := range append(append([]string{deviceFP}, signals...), identity...) {
		if !strings.Contains(string(raw), h) {
			t.Fatalf("hash %q missing from store.json", h)
		}
	}
}

func TestAdminStatsSeriesAndRecentActivity(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	now := e.now.Load() // 1_800_000_000
	day := int64(86400)
	err := e.srv.store.mutate(func(d *storeData) error {
		d.Businesses = append(d.Businesses,
			&Business{ID: "b1", FirstSeen: now - day, LastSeen: now},
			&Business{ID: "b2", FirstSeen: now - 40*day, LastSeen: now},
			&Business{ID: "b3", FirstSeen: now - 400*day, LastSeen: now})
		d.Licenses = append(d.Licenses,
			&License{ID: "l1", Kind: "paid", Status: "active", CreatedAt: now - 2*day},
			&License{ID: "l2", Kind: "trial", Status: "active", CreatedAt: now - 2*day},
			&License{ID: "l3", Kind: "paid", Status: "revoked", CreatedAt: now - 90*day})
		d.Activations = append(d.Activations,
			&Activation{ID: "a1", IssuedAt: now - 3*day},
			&Activation{ID: "a2", IssuedAt: now - 3*day})
		d.TrialClaims = append(d.TrialClaims,
			&TrialClaim{ID: "t1", ClaimedAt: now - day, ExpiresAt: now + 13*day, Status: "active"})
		d.Audit = append(d.Audit,
			&AuditEntry{ID: "e1", At: now - 3600, Action: "license.create", Detail: "l1"},
			&AuditEntry{ID: "e2", At: now - 60, Action: "trial.activate", Detail: "t1"})
		return nil
	})
	if err != nil {
		t.Fatal(err)
	}
	_, stats := e.admin("GET", "/admin/api/stats", nil)
	if stats["licenses_active_paid"].(float64) != 1 || stats["licenses_active_trial"].(float64) != 1 {
		t.Fatalf("active paid/trial split: %v", stats)
	}
	series, ok := stats["series_daily"].([]any)
	if !ok || len(series) != 365 {
		t.Fatalf("series_daily len: %v", stats["series_daily"])
	}
	sum := func(key string) float64 {
		total := 0.0
		for _, item := range series {
			total += item.(map[string]any)[key].(float64)
		}
		return total
	}
	// b3 is older than the 365-day window and must be excluded.
	if sum("businesses") != 2 || sum("licenses") != 3 || sum("activations") != 2 || sum("trials") != 1 {
		t.Fatalf("series sums: businesses=%v licenses=%v activations=%v trials=%v",
			sum("businesses"), sum("licenses"), sum("activations"), sum("trials"))
	}
	last := series[len(series)-1].(map[string]any)
	if last["day"].(float64) > float64(now) || float64(now)-last["day"].(float64) >= 86400 {
		t.Fatalf("last bucket is not today: %v now=%d", last, now)
	}
	recent, ok := stats["recent_activity"].([]any)
	if !ok || len(recent) != 3 { // seeded two + admin.login
		t.Fatalf("recent_activity: %v", stats["recent_activity"])
	}
	if recent[0].(map[string]any)["action"] != "admin.login" ||
		recent[1].(map[string]any)["action"] != "trial.activate" {
		t.Fatalf("recent activity not newest-first: %v", recent)
	}
}
