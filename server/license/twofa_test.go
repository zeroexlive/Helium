package main

import (
	"encoding/base32"
	"io"
	"net/http"
	"strings"
	"testing"
	"time"
)

// RFC 4226 Appendix D test vectors (secret = ASCII "12345678901234567890").
func TestHOTPRFC4226Vectors(t *testing.T) {
	secret := []byte("12345678901234567890")
	want := []string{
		"755224", "287082", "359152", "969429", "338314",
		"254676", "287922", "162583", "399871", "520489",
	}
	for counter, code := range want {
		if got := hotpCode(secret, uint64(counter), 6); got != code {
			t.Errorf("counter %d: got %s want %s", counter, got, code)
		}
	}
}

// RFC 6238 Appendix B SHA-1 vectors (8 digits).
func TestTOTPRFC6238Vectors(t *testing.T) {
	secret := []byte("12345678901234567890")
	vectors := []struct {
		unix int64
		code string
	}{
		{59, "94287082"},
		{1111111109, "07081804"},
		{1111111111, "14050471"},
		{1234567890, "89005924"},
		{2000000000, "69279037"},
		{20000000000, "65353130"},
	}
	for _, v := range vectors {
		got := hotpCode(secret, uint64(v.unix/totpPeriod), 8)
		if got != v.code {
			t.Errorf("time %d: got %s want %s", v.unix, got, v.code)
		}
	}
}

func TestVerifyTOTPWindowAndPersianDigits(t *testing.T) {
	secretB32 := base32.StdEncoding.WithPadding(base32.NoPadding).
		EncodeToString([]byte("12345678901234567890"))
	now := int64(1_800_000_000)
	raw, _ := decodeTOTPSecret(secretB32)
	code := totpCodeAt(raw, now)
	step, ok := verifyTOTP(secretB32, code, now)
	if !ok || step != now/totpPeriod {
		t.Fatalf("current step rejected: %d %v", step, ok)
	}
	// Previous/next step accepted (clock skew), two steps away rejected.
	if _, ok := verifyTOTP(secretB32, totpCodeAt(raw, now-30), now); !ok {
		t.Fatal("previous step rejected")
	}
	if _, ok := verifyTOTP(secretB32, totpCodeAt(raw, now+30), now); !ok {
		t.Fatal("next step rejected")
	}
	if _, ok := verifyTOTP(secretB32, totpCodeAt(raw, now+60), now); ok {
		t.Fatal("code two steps away accepted")
	}
	// Persian digits verify too.
	persian := strings.NewReplacer(
		"0", "۰", "1", "۱", "2", "۲", "3", "۳", "4", "۴",
		"5", "۵", "6", "۶", "7", "۷", "8", "۸", "9", "۹").Replace(code)
	if _, ok := verifyTOTP(secretB32, persian, now); !ok {
		t.Fatal("Persian-digit code rejected")
	}
	if _, ok := verifyTOTP(secretB32, "12345", now); ok {
		t.Fatal("short code accepted")
	}
	if _, ok := verifyTOTP("not!base32", code, now); ok {
		t.Fatal("invalid secret accepted")
	}
}

func TestQREncode(t *testing.T) {
	uri := otpauthURI("JBSWY3DPEHPK3PXPJBSWY3DPEHPK3PXP")
	m, err := qrEncode(uri)
	if err != nil {
		t.Fatal(err)
	}
	// ~90 byte URI at level M fits version 6 (41x41).
	if len(m) != 41 {
		t.Fatalf("qr size = %d, want 41", len(m))
	}
	// Finder pattern corners are dark, separators light.
	if !m[0][0] || !m[0][6] || !m[6][0] || m[0][7] || m[7][0] {
		t.Fatal("finder pattern wrong")
	}
	if _, err := qrEncode(strings.Repeat("x", 500)); err == nil {
		t.Fatal("oversized QR payload accepted")
	}
}

// loginPasswordOnly performs the password step and adopts the returned
// cookie/csrf (pending, enroll, or full session).
func (e *testEnv) loginPasswordOnly() map[string]any {
	e.t.Helper()
	status, body, header := e.do("POST", "/admin/login",
		map[string]any{"password": "correct-password"}, nil)
	if status != 200 || body["ok"] != true {
		e.t.Fatalf("password login: %d %v", status, body)
	}
	cookie := header.Get("Set-Cookie")
	e.cookie = strings.Split(cookie, ";")[0]
	e.csrf, _ = body["csrf_token"].(string)
	return body
}

func (e *testEnv) logout() {
	e.t.Helper()
	status, _ := e.admin("POST", "/admin/logout", map[string]any{})
	if status != 200 {
		e.t.Fatalf("logout: %d", status)
	}
	e.cookie, e.csrf = "", ""
}

func (e *testEnv) complete2FA(code string) (int, map[string]any) {
	e.t.Helper()
	status, body, header := e.do("POST", "/admin/login/2fa",
		map[string]any{"code": code},
		map[string]string{"Cookie": e.cookie, "X-CSRF-Token": e.csrf})
	if status == 200 {
		e.cookie = strings.Split(header.Get("Set-Cookie"), ";")[0]
		e.csrf, _ = body["csrf_token"].(string)
	}
	return status, body
}

func currentCode(t *testing.T, e *testEnv, secretB32 string) string {
	t.Helper()
	raw, err := decodeTOTPSecret(secretB32)
	if err != nil {
		t.Fatal(err)
	}
	return totpCodeAt(raw, e.now.Load())
}

// enroll2FA runs the full dashboard enrollment and returns secret + recovery
// codes. The confirm code consumes the current step.
func enroll2FA(t *testing.T, e *testEnv) (string, []string) {
	t.Helper()
	status, body := e.admin("POST", "/admin/api/security/2fa/enroll",
		map[string]any{"password": "correct-password"})
	if status != 200 {
		t.Fatalf("enroll: %d %v", status, body)
	}
	secret, _ := body["secret"].(string)
	if secret == "" || body["otpauth_uri"] == "" {
		t.Fatalf("enroll response missing secret/uri: %v", body)
	}
	rows, _ := body["qr_rows"].([]any)
	if len(rows) < 21 {
		t.Fatalf("enroll qr_rows too small: %d", len(rows))
	}
	// Wrong confirm code is rejected and does not enable 2FA.
	status, _ = e.admin("POST", "/admin/api/security/2fa/confirm",
		map[string]any{"code": "000000"})
	if status == 200 {
		// 000000 could theoretically be the real code; only fail if the
		// real code differs.
		if currentCode(t, e, secret) != "000000" {
			t.Fatal("wrong confirm code accepted")
		}
	}
	status, body = e.admin("POST", "/admin/api/security/2fa/confirm",
		map[string]any{"code": currentCode(t, e, secret)})
	if status != 200 {
		t.Fatalf("confirm: %d %v", status, body)
	}
	rawCodes, _ := body["recovery_codes"].([]any)
	if len(rawCodes) != recoveryCodeCount {
		t.Fatalf("recovery codes = %d, want %d", len(rawCodes), recoveryCodeCount)
	}
	codes := make([]string, len(rawCodes))
	for i, c := range rawCodes {
		codes[i], _ = c.(string)
	}
	return secret, codes
}

func Test2FAEnrollmentLoginAndReplay(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	// Enroll requires the password.
	status, _ := e.admin("POST", "/admin/api/security/2fa/enroll",
		map[string]any{"password": "wrong"})
	if status != 401 {
		t.Fatalf("enroll with wrong password: %d", status)
	}
	secret, _ := enroll2FA(t, e)
	status, body := e.admin("GET", "/admin/api/security", nil)
	if status != 200 || body["two_factor_enabled"] != true {
		t.Fatalf("security status: %d %v", status, body)
	}
	e.logout()

	// Password alone no longer grants API access.
	e.now.Add(30) // move past the confirm step
	body = e.loginPasswordOnly()
	if body["two_factor_required"] != true {
		t.Fatalf("expected two_factor_required, got %v", body)
	}
	status, _ = e.admin("GET", "/admin/api/stats", nil)
	if status != 401 {
		t.Fatalf("pending session accessed API: %d", status)
	}
	status, body, _ = e.do("GET", "/admin/me", nil, map[string]string{"Cookie": e.cookie})
	if body["authenticated"] != false || body["two_factor_required"] != true {
		t.Fatalf("me during pending: %v", body)
	}
	code := currentCode(t, e, secret)
	if code != "000000" {
		if status, _ := e.complete2FA("000000"); status != 401 {
			t.Fatalf("wrong 2fa code: %d", status)
		}
	}
	if status, _ := e.complete2FA(code); status != 200 {
		t.Fatalf("correct 2fa code rejected: %d", status)
	}
	status, _ = e.admin("GET", "/admin/api/stats", nil)
	if status != 200 {
		t.Fatalf("stats after 2fa: %d", status)
	}

	// Replay: the same code/step cannot be used again.
	e.logout()
	e.loginPasswordOnly()
	if status, _ := e.complete2FA(code); status != 401 {
		t.Fatalf("replayed code accepted: %d", status)
	}
	e.now.Add(30)
	if status, _ := e.complete2FA(currentCode(t, e, secret)); status != 200 {
		t.Fatalf("fresh code after replay rejected: %d", status)
	}
}

func Test2FARecoveryCodesSingleUseAndDisable(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	secret, codes := enroll2FA(t, e)
	e.logout()
	e.now.Add(30)

	// Recovery code logs in once...
	e.loginPasswordOnly()
	if status, _ := e.complete2FA(codes[0]); status != 200 {
		t.Fatalf("recovery code rejected: %d", status)
	}
	e.logout()
	// ...and never again.
	e.loginPasswordOnly()
	if status, _ := e.complete2FA(codes[0]); status != 401 {
		t.Fatalf("reused recovery code accepted: %d", status)
	}
	if status, _ := e.complete2FA(codes[1]); status != 200 {
		t.Fatalf("second recovery code rejected: %d", status)
	}

	// Disable requires password + current code.
	status, _ := e.admin("POST", "/admin/api/security/2fa/disable",
		map[string]any{"password": "wrong", "code": currentCode(t, e, secret)})
	if status != 401 {
		t.Fatalf("disable with wrong password: %d", status)
	}
	status, _ = e.admin("POST", "/admin/api/security/2fa/disable",
		map[string]any{"password": "correct-password", "code": "000000"})
	if status == 200 && currentCode(t, e, secret) != "000000" {
		t.Fatal("disable with wrong code accepted")
	}
	e.now.Add(30)
	status, _ = e.admin("POST", "/admin/api/security/2fa/disable",
		map[string]any{"password": "correct-password", "code": currentCode(t, e, secret)})
	if status != 200 {
		t.Fatalf("disable: %d", status)
	}
	e.logout()
	body := e.loginPasswordOnly()
	if body["two_factor_required"] == true {
		t.Fatal("2fa still required after disable")
	}
	status, _ = e.admin("GET", "/admin/api/stats", nil)
	if status != 200 {
		t.Fatalf("stats after disable: %d", status)
	}
}

func Test2FAEnvProvisionedSecret(t *testing.T) {
	secretB32 := base32.StdEncoding.WithPadding(base32.NoPadding).
		EncodeToString([]byte("12345678901234567890"))
	e := newTestEnv(t, func(c *config) { c.AdminTOTPSecret = secretB32 })
	body := e.loginPasswordOnly()
	if body["two_factor_required"] != true {
		t.Fatalf("env secret did not require 2fa: %v", body)
	}
	if status, _ := e.complete2FA(currentCode(t, e, secretB32)); status != 200 {
		t.Fatalf("env secret code rejected: %d", status)
	}
	// Dashboard enrollment/disable are refused while env-provisioned.
	status, _ := e.admin("POST", "/admin/api/security/2fa/enroll",
		map[string]any{"password": "correct-password"})
	if status != 409 {
		t.Fatalf("enroll while env-provisioned: %d", status)
	}
	status, _ = e.admin("POST", "/admin/api/security/2fa/disable",
		map[string]any{"password": "correct-password", "code": currentCode(t, e, secretB32)})
	if status != 409 {
		t.Fatalf("disable while env-provisioned: %d", status)
	}
	// Invalid env secret refuses startup.
	if _, err := newServer(config{
		DataDir: t.TempDir(), AdminToken: "x", AdminTOTPSecret: "!!bad!!",
		Now: time.Now,
	}); err == nil {
		t.Fatal("invalid env totp secret accepted")
	}
}

func TestRequire2FAForcesEnrollment(t *testing.T) {
	e := newTestEnv(t, func(c *config) { c.Require2FA = true })
	body := e.loginPasswordOnly()
	if body["enrollment_required"] != true {
		t.Fatalf("expected enrollment_required, got %v", body)
	}
	status, _ := e.admin("GET", "/admin/api/stats", nil)
	if status != 403 {
		t.Fatalf("enroll session accessed stats: %d", status)
	}
	status, _ = e.admin("GET", "/admin/api/security", nil)
	if status != 200 {
		t.Fatalf("enroll session blocked from security: %d", status)
	}
	// Enrolling upgrades the session to full access. The confirm response
	// carries the new cookie; adopt it like the dashboard does.
	status, body = e.admin("POST", "/admin/api/security/2fa/enroll",
		map[string]any{"password": "correct-password"})
	if status != 200 {
		t.Fatalf("forced enroll: %d %v", status, body)
	}
	secret, _ := body["secret"].(string)
	status, body, header := e.do("POST", "/admin/api/security/2fa/confirm",
		map[string]any{"code": currentCode(t, e, secret)},
		map[string]string{"Cookie": e.cookie, "X-CSRF-Token": e.csrf})
	if status != 200 {
		t.Fatalf("forced confirm: %d %v", status, body)
	}
	e.cookie = strings.Split(header.Get("Set-Cookie"), ";")[0]
	e.csrf, _ = body["csrf_token"].(string)
	status, _ = e.admin("GET", "/admin/api/stats", nil)
	if status != 200 {
		t.Fatalf("stats after forced enrollment: %d", status)
	}
}

func TestDashboardPersianOnly(t *testing.T) {
	e := newTestEnv(t, nil)
	resp, err := http.Get(e.ts.URL + "/admin")
	if err != nil {
		t.Fatal(err)
	}
	defer resp.Body.Close()
	raw, _ := io.ReadAll(resp.Body)
	html := string(raw)
	for _, want := range []string{
		`lang="fa"`, `dir="rtl"`, "پنل مدیریت هلیوم", "نمای کلی", "کسب‌وکارها",
		"مجوزها", "تنظیمات امنیت", "ورود دومرحله‌ای", "گزارش رویدادها",
		"داشبورد مدیریت", "مجوزهای فعال", "دسترسی سریع", "فعالیت‌های اخیر",
		"روند ماهانه فعال‌سازی و ثبت کسب‌وکار", "سهم وضعیت مجوزها", "جستجو در کسب‌وکارها",
		"#F3F4F6", "#16A34A", "#064E3B", "#DCFCE7", "Vazirmatn",
		"data:image/png;base64,",
	} {
		if !strings.Contains(html, want) {
			t.Errorf("dashboard missing %q", want)
		}
	}
	for _, banned := range []string{
		"Helium License Admin", "Sign in", "Admin password", "Log out",
		"Overview", "Businesses", "Licenses", "Activations", "Trial claims",
		"Notifications", "Audit log", "Create license", "Search name",
		"Invalid credentials",
	} {
		if strings.Contains(html, banned) {
			t.Errorf("dashboard still contains English label %q", banned)
		}
	}
}
