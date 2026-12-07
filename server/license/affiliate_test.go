package main

import (
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func (e *testEnv) createAffiliate(username string, bps int, code string) (map[string]any, string) {
	e.t.Helper()
	status, body := e.admin("POST", "/admin/api/affiliates", map[string]any{
		"name": "همکار " + username, "username": username,
		"email": username + "@example.com", "phone": "09120000000",
		"commission_bps": bps, "referral_code": code, "active": true,
	})
	if status != 200 {
		e.t.Fatalf("create affiliate: %d %v", status, body)
	}
	aff, _ := body["affiliate"].(map[string]any)
	pw, _ := body["password_once"].(string)
	if aff == nil || pw == "" || body["username"] != username {
		e.t.Fatalf("create affiliate response: %v", body)
	}
	if _, leaked := aff["password_hash"]; leaked {
		e.t.Fatal("password hash leaked in affiliate response")
	}
	return aff, pw
}

func (e *testEnv) affiliateLogin(username, password string) (int, string, string) {
	e.t.Helper()
	status, body, header := e.do("POST", "/affiliate/login", map[string]any{
		"username": username, "password": password,
	}, nil)
	cookie := strings.Split(header.Get("Set-Cookie"), ";")[0]
	csrf, _ := body["csrf_token"].(string)
	return status, cookie, csrf
}

func (e *testEnv) affiliateAPI(method, path, cookie, csrf string, body any) (int, map[string]any) {
	e.t.Helper()
	headers := map[string]string{"Cookie": cookie}
	if method != "GET" {
		headers["X-CSRF-Token"] = csrf
	}
	status, out, _ := e.do(method, path, body, headers)
	return status, out
}

func TestAffiliateCRUDAndPasswordOnce(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	aff, pw := e.createAffiliate("partner1", 1250, "PARTNER1")
	if aff["referral_code"] != "PARTNER1" || aff["commission_bps"] != float64(1250) {
		t.Fatalf("affiliate fields: %v", aff)
	}
	// Username and referral code are unique (case-insensitive).
	status, body := e.admin("POST", "/admin/api/affiliates", map[string]any{
		"name": "دیگر", "username": "Partner1", "commission_bps": 1000,
	})
	if status != 409 || body["error"] != "username_taken" {
		t.Fatalf("duplicate username: %d %v", status, body)
	}
	status, body = e.admin("POST", "/admin/api/affiliates", map[string]any{
		"name": "دیگر", "username": "partner2", "commission_bps": 1000,
		"referral_code": "partner1",
	})
	if status != 409 || body["error"] != "referral_code_taken" {
		t.Fatalf("duplicate code: %d %v", status, body)
	}
	// Auto-generated referral code when omitted.
	aff2, _ := e.createAffiliate("partner2", 1000, "")
	if code, _ := aff2["referral_code"].(string); !strings.HasPrefix(code, "HEL-") {
		t.Fatalf("auto referral code: %v", aff2)
	}
	// Stored password is a PBKDF2 hash, never the plaintext.
	raw, err := os.ReadFile(filepath.Join(e.dir, "store.json"))
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(string(raw), pw) {
		t.Fatal("plaintext affiliate password in store")
	}
	if !strings.Contains(string(raw), "pbkdf2-sha256$") {
		t.Fatal("affiliate password not PBKDF2 hashed")
	}
	// Login wrong / right.
	if status, _, _ := e.affiliateLogin("partner1", "wrong"); status != 401 {
		t.Fatalf("wrong password login: %d", status)
	}
	status, cookie, csrf := e.affiliateLogin("partner1", pw)
	if status != 200 || cookie == "" || csrf == "" {
		t.Fatalf("affiliate login: %d", status)
	}
	// Reset password: new password once, old session invalidated.
	status, body = e.admin("POST",
		"/admin/api/affiliates/"+aff["id"].(string)+"/reset-password",
		map[string]any{})
	newPw, _ := body["password_once"].(string)
	if status != 200 || newPw == "" || newPw == pw {
		t.Fatalf("reset password: %d %v", status, body)
	}
	if status, _ := e.affiliateAPI("GET", "/affiliate/api/overview", cookie, csrf, nil); status != 401 {
		t.Fatalf("old session after reset: %d", status)
	}
	if status, _, _ := e.affiliateLogin("partner1", pw); status != 401 {
		t.Fatalf("old password after reset: %d", status)
	}
	// Disable blocks login; delete with no records works.
	status, _ = e.admin("POST", "/admin/api/affiliates/"+aff["id"].(string)+"/update",
		map[string]any{"name": "همکار partner1", "commission_bps": 1500,
			"referral_code": "PARTNER1", "active": false})
	if status != 200 {
		t.Fatalf("disable affiliate: %d", status)
	}
	if status, _, _ := e.affiliateLogin("partner1", newPw); status != 401 {
		t.Fatalf("disabled affiliate login: %d", status)
	}
	status, _ = e.admin("POST",
		"/admin/api/affiliates/"+aff2["id"].(string)+"/delete", map[string]any{})
	if status != 200 {
		t.Fatalf("delete affiliate without records: %d", status)
	}
}

func TestAffiliateSessionIsolation(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	_, pw := e.createAffiliate("iso1", 1000, "ISO1")
	_, affCookie, affCSRF := e.affiliateLogin("iso1", pw)
	// Affiliate cookie cannot call admin API.
	status, _, _ := e.do("GET", "/admin/api/stats", nil,
		map[string]string{"Cookie": affCookie})
	if status != 401 {
		t.Fatalf("affiliate cookie on admin API: %d", status)
	}
	// Affiliate session value copied into admin cookie name: still 401.
	affValue := strings.SplitN(affCookie, "=", 2)[1]
	status, _, _ = e.do("GET", "/admin/api/stats", nil,
		map[string]string{"Cookie": sessionCookie + "=" + affValue})
	if status != 401 {
		t.Fatalf("affiliate value in admin cookie: %d", status)
	}
	// Admin cookie cannot call affiliate API.
	status, _ = e.affiliateAPI("GET", "/affiliate/api/overview", e.cookie, e.csrf, nil)
	if status != 401 {
		t.Fatalf("admin cookie on affiliate API: %d", status)
	}
	adminValue := strings.SplitN(e.cookie, "=", 2)[1]
	status, _ = e.affiliateAPI("GET", "/affiliate/api/overview",
		affiliateCookie+"="+adminValue, e.csrf, nil)
	if status != 401 {
		t.Fatalf("admin value in affiliate cookie: %d", status)
	}
	// Affiliate mutation without CSRF is refused.
	status, _, _ = e.do("POST", "/affiliate/api/change-password",
		map[string]any{"current_password": pw, "new_password": "new-password-123"},
		map[string]string{"Cookie": affCookie})
	if status != 403 {
		t.Fatalf("affiliate CSRF: %d", status)
	}
	// Change own password with current password.
	status, body := e.affiliateAPI("POST", "/affiliate/api/change-password",
		affCookie, affCSRF, map[string]any{
			"current_password": "wrong", "new_password": "new-password-123"})
	if status != 400 {
		t.Fatalf("change with wrong current: %d %v", status, body)
	}
	status, body = e.affiliateAPI("POST", "/affiliate/api/change-password",
		affCookie, affCSRF, map[string]any{
			"current_password": pw, "new_password": "new-password-123"})
	if status != 200 {
		t.Fatalf("change password: %d %v", status, body)
	}
	if status, _, _ := e.affiliateLogin("iso1", "new-password-123"); status != 200 {
		t.Fatalf("login with new password: %d", status)
	}
}

func TestAffiliateAttributionCommissionFlow(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	affA, pwA := e.createAffiliate("alpha", 1000, "ALPHA") // 10%
	affB, pwB := e.createAffiliate("beta", 2000, "BETA")   // 20%

	// Trial claim with referral code: first-touch attribution, no commission.
	body := activateBody("Helium", "dev-1", "fp-1")
	body["affiliate_code"] = "alpha"
	status, resp, _ := e.do("POST", "/api/v1/trial/activate", body, nil)
	if status != 200 {
		t.Fatalf("trial activate: %d %v", status, resp)
	}
	// Heartbeat with a different code must not steal attribution.
	hb := map[string]any{
		"device_id": "dev-1", "business_fingerprint": "fp-1",
		"device_fingerprint":       hashHex("device-fp:dev-1"),
		"device_signals":           []string{hashHex("signal-a:dev-1")},
		"business_identity_hashes": []string{hashHex("identity:fp-1")},
		"consent":                  true, "affiliate_code": "BETA",
		"business": map[string]any{"name": "Acme Shop"},
	}
	status, resp, _ = e.do("POST", "/api/v1/business/heartbeat", hb, nil)
	if status != 200 {
		t.Fatalf("heartbeat: %d %v", status, resp)
	}
	_, comms := e.admin("GET", "/admin/api/commissions", nil)
	if comms["total"] != float64(0) {
		t.Fatalf("trial must not create commission: %v", comms)
	}

	// Paid license priced 2,000,000 تومان, no license-assigned affiliate:
	// commission goes to first-touch affiliate A at 10% = 200,000.
	status, licBody := e.admin("POST", "/admin/api/licenses", map[string]any{
		"plan": "pro", "duration_days": 365, "max_activations": 2,
		"price_minor": 2_000_000,
	})
	if status != 200 {
		t.Fatalf("create priced license: %d %v", status, licBody)
	}
	code := licBody["code"].(string)
	licID := licBody["license"].(map[string]any)["id"].(string)
	act := activateBody(code, "dev-1", "fp-1")
	act["affiliate_code"] = "BETA" // later code must not override first touch
	status, resp, _ = e.do("POST", "/api/v1/license/activate", act, nil)
	if status != 200 {
		t.Fatalf("paid activate: %d %v", status, resp)
	}
	// Idempotent: same binding re-activation creates no second commission.
	status, resp, _ = e.do("POST", "/api/v1/license/activate", act, nil)
	if status != 200 {
		t.Fatalf("re-activate: %d %v", status, resp)
	}
	_, comms = e.admin("GET", "/admin/api/commissions", nil)
	list := comms["commissions"].([]any)
	if len(list) != 1 {
		t.Fatalf("expected 1 commission, got %v", comms)
	}
	c0 := list[0].(map[string]any)
	if c0["affiliate_id"] != affA["id"] || c0["amount_minor"] != float64(200_000) ||
		c0["rate_bps"] != float64(1000) || c0["status"] != "pending" {
		t.Fatalf("commission math/attribution: %v", c0)
	}

	// License-assigned affiliate B takes precedence for a new business,
	// even when the client sends A's code. Renewal activation also earns.
	status, licBody = e.admin("POST", "/admin/api/licenses", map[string]any{
		"plan": "pro", "duration_days": 365, "max_activations": 1,
		"price_minor": 1_000_000, "affiliate_id": affB["id"],
	})
	if status != 200 {
		t.Fatalf("create assigned license: %d %v", status, licBody)
	}
	code2 := licBody["code"].(string)
	act2 := activateBody(code2, "dev-2", "fp-2")
	act2["affiliate_code"] = "ALPHA"
	status, resp, _ = e.do("POST", "/api/v1/license/renew", act2, nil)
	if status != 200 {
		t.Fatalf("renew activate: %d %v", status, resp)
	}
	_, comms = e.admin("GET", "/admin/api/commissions?affiliate_id="+affB["id"].(string), nil)
	list = comms["commissions"].([]any)
	if len(list) != 1 || list[0].(map[string]any)["amount_minor"] != float64(200_000) {
		t.Fatalf("license-assigned precedence commission: %v", comms)
	}
	commB := list[0].(map[string]any)["id"].(string)

	// Payout flow: approve then paid.
	status, _ = e.admin("POST", "/admin/api/commissions/"+commB+"/approve", map[string]any{})
	if status != 200 {
		t.Fatalf("approve commission: %d", status)
	}
	status, paidBody := e.admin("POST", "/admin/api/commissions/"+commB+"/paid", map[string]any{})
	if status != 200 || paidBody["commission"].(map[string]any)["status"] != "paid" {
		t.Fatalf("pay commission: %d %v", status, paidBody)
	}

	// Revoking license 1 cancels its pending commission.
	status, _ = e.admin("POST", "/admin/api/licenses/"+licID+"/revoke", map[string]any{})
	if status != 200 {
		t.Fatalf("revoke: %d", status)
	}
	_, comms = e.admin("GET", "/admin/api/commissions?affiliate_id="+affA["id"].(string), nil)
	list = comms["commissions"].([]any)
	if len(list) != 1 || list[0].(map[string]any)["status"] != "cancelled" {
		t.Fatalf("revoke must cancel pending commission: %v", comms)
	}
	// Affiliate with records cannot be deleted.
	status, delBody := e.admin("POST",
		"/admin/api/affiliates/"+affA["id"].(string)+"/delete", map[string]any{})
	if status != 409 || delBody["error"] != "has_records" {
		t.Fatalf("delete affiliate with records: %d %v", status, delBody)
	}

	// Affiliate A overview is scoped: only own business, no license codes,
	// no contact details, B's business invisible.
	_, cookieA, csrfA := e.affiliateLogin("alpha", pwA)
	status, ov := e.affiliateAPI("GET", "/affiliate/api/overview", cookieA, csrfA, nil)
	if status != 200 {
		t.Fatalf("affiliate overview: %d %v", status, ov)
	}
	biz := ov["businesses"].([]any)
	// First-touch: both businesses sent A's code first, so both are
	// attributed to A even though B earned the second commission.
	if len(biz) != 2 {
		t.Fatalf("affiliate A businesses: %v", ov["businesses"])
	}
	b0 := biz[0].(map[string]any)
	if _, leaked := b0["phone"]; leaked {
		t.Fatal("contact details leaked to affiliate")
	}
	for _, c := range ov["commissions"].([]any) {
		cm := c.(map[string]any)
		if cm["license_id"] != "" && cm["license_id"] != nil {
			t.Fatalf("license id leaked to affiliate: %v", cm)
		}
	}
	// Affiliate B sees the paid payout.
	_, cookieB, csrfB := e.affiliateLogin("beta", pwB)
	status, ovB := e.affiliateAPI("GET", "/affiliate/api/overview", cookieB, csrfB, nil)
	if status != 200 || len(ovB["payouts"].([]any)) != 1 {
		t.Fatalf("affiliate B payouts: %d %v", status, ovB)
	}
	if len(ovB["businesses"].([]any)) != 1 {
		t.Fatalf("affiliate B commission business: %v", ovB["businesses"])
	}
	totals := ovB["totals"].(map[string]any)
	if totals["paid_minor"] != float64(200_000) {
		t.Fatalf("affiliate B totals: %v", totals)
	}
}

func TestAffiliateDashboardPersianOnly(t *testing.T) {
	e := newTestEnv(t, nil)
	resp, err := http.Get(e.ts.URL + "/affiliate")
	if err != nil {
		t.Fatal(err)
	}
	defer resp.Body.Close()
	raw, _ := io.ReadAll(resp.Body)
	html := string(raw)
	for _, want := range []string{
		`lang="fa"`, `dir="rtl"`, "داشبورد همکار فروش", "نمای کلی",
		"کسب‌وکارهای من", "کمیسیون‌ها و پرداخت‌ها", "کد معرف شما",
		"مجوزهای من", "ساخت مجوز برای مشتری", "کمیسیون این مجوز صفر",
		"نرخ کمیسیون", "تاریخچه پرداخت‌ها", "#16A34A", "#064E3B",
		"data:image/png;base64,",
	} {
		if !strings.Contains(html, want) {
			t.Errorf("affiliate dashboard missing %q", want)
		}
	}
	for _, banned := range []string{
		"Affiliate Dashboard", "Sign in", "Overview", "Commissions",
		"Referral code", "Log out",
	} {
		if strings.Contains(html, banned) {
			t.Errorf("affiliate dashboard contains English label %q", banned)
		}
	}
	// Admin dashboard carries the affiliates tab in Persian.
	resp2, err := http.Get(e.ts.URL + "/admin")
	if err != nil {
		t.Fatal(err)
	}
	defer resp2.Body.Close()
	raw2, _ := io.ReadAll(resp2.Body)
	for _, want := range []string{
		"همکاران فروش", "ثبت همکار فروش", "نرخ کمیسیون", "کد معرف",
		"محدودیت ساخت مجوز", "سقف ساخت مجوز در ماه", "سازنده",
		"دفتر کمیسیون‌ها", "در انتظار", "تأییدشده", "پرداخت‌شده",
	} {
		if !strings.Contains(string(raw2), want) {
			t.Errorf("admin dashboard missing %q", want)
		}
	}
}

func TestAffiliateOldStoreLoads(t *testing.T) {
	dir := t.TempDir()
	old := `{"version":1,"businesses":[],"licenses":[],"activations":[],` +
		`"trial_claims":[],"notifications":[],"acks":[],"audit":[],"counters":{}}`
	if err := os.WriteFile(filepath.Join(dir, "store.json"), []byte(old), 0o600); err != nil {
		t.Fatal(err)
	}
	st, err := openStore(dir)
	if err != nil {
		t.Fatal(err)
	}
	if st.data.Affiliates == nil || st.data.Commissions == nil {
		t.Fatal("old store must load with empty affiliate collections")
	}
}

func TestAffiliateCreatesLicenseForClient(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	aff, pw := e.createAffiliate("seller", 1500, "SELLER") // 15%
	_, cookie, csrf := e.affiliateLogin("seller", pw)

	status, body := e.affiliateAPI("POST", "/affiliate/api/licenses", cookie, csrf,
		map[string]any{
			"plan": "pro", "duration_days": 365, "max_activations": 1,
			"note": "مشتری نمونه", "price_minor": 2_000_000,
		})
	if status != 200 {
		t.Fatalf("affiliate create license: %d %v", status, body)
	}
	code, _ := body["code"].(string)
	lic, _ := body["license"].(map[string]any)
	if !strings.HasPrefix(code, "HELIUM-") || lic == nil ||
		lic["status"] != "unused" || lic["note"] != "مشتری نمونه" ||
		lic["price_minor"] != float64(2_000_000) {
		t.Fatalf("affiliate license response: %v", body)
	}
	licID := lic["id"].(string)
	// Code is hash-only in the store, never plaintext.
	raw, err := os.ReadFile(filepath.Join(e.dir, "store.json"))
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(string(raw), code) {
		t.Fatal("plaintext license code in store")
	}
	// Own list shows it as unused.
	status, list := e.affiliateAPI("GET", "/affiliate/api/licenses", cookie, csrf, nil)
	if status != 200 || list["total"] != float64(1) ||
		list["licenses"].([]any)[0].(map[string]any)["status"] != "unused" {
		t.Fatalf("affiliate license list: %d %v", status, list)
	}
	// Client activates the code the affiliate gave them; commission
	// 15% of 2,000,000 = 300,000 is created for the affiliate.
	status, resp, _ := e.do("POST", "/api/v1/license/activate",
		activateBody(code, "dev-client", "fp-client"), nil)
	if status != 200 {
		t.Fatalf("client activate affiliate license: %d %v", status, resp)
	}
	_, comms := e.admin("GET", "/admin/api/commissions?affiliate_id="+aff["id"].(string), nil)
	clist := comms["commissions"].([]any)
	if len(clist) != 1 ||
		clist[0].(map[string]any)["amount_minor"] != float64(300_000) ||
		clist[0].(map[string]any)["license_id"] != licID {
		t.Fatalf("commission from affiliate-created license: %v", comms)
	}
	// List now shows active, one activation, commission earned, expiry.
	_, list = e.affiliateAPI("GET", "/affiliate/api/licenses", cookie, csrf, nil)
	l0 := list["licenses"].([]any)[0].(map[string]any)
	if l0["status"] != "active" || l0["activations_count"] != float64(1) ||
		l0["commission_earned_minor"] != float64(300_000) ||
		l0["latest_expires_at"] == float64(0) {
		t.Fatalf("affiliate license after activation: %v", l0)
	}
	expiresBefore := l0["latest_expires_at"].(float64)
	// Admin sees the creator and can filter by creator/affiliate.
	_, adminList := e.admin("GET", "/admin/api/licenses?creator=affiliate", nil)
	al := adminList["licenses"].([]any)
	if len(al) != 1 ||
		al[0].(map[string]any)["creator_type"] != "affiliate" ||
		al[0].(map[string]any)["created_by_affiliate_id"] != aff["id"] ||
		!strings.Contains(al[0].(map[string]any)["creator_name"].(string), "seller") {
		t.Fatalf("admin creator view: %v", adminList)
	}
	_, adminList = e.admin("GET", "/admin/api/licenses?affiliate_id="+aff["id"].(string), nil)
	if adminList["total"] != float64(1) {
		t.Fatalf("admin affiliate filter: %v", adminList)
	}
	_, adminList = e.admin("GET", "/admin/api/licenses?creator=admin", nil)
	if adminList["total"] != float64(0) {
		t.Fatalf("admin creator filter: %v", adminList)
	}
	// Own actions: extend, disable, enable, revoke (cancels pending).
	status, body = e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+licID+"/extend", cookie, csrf,
		map[string]any{"days": 30})
	if status != 200 ||
		body["license"].(map[string]any)["latest_expires_at"].(float64) <= expiresBefore {
		t.Fatalf("affiliate extend own license: %d %v", status, body)
	}
	status, body = e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+licID+"/disable", cookie, csrf, map[string]any{})
	if status != 200 || body["license"].(map[string]any)["status"] != "disabled" {
		t.Fatalf("affiliate disable own license: %d %v", status, body)
	}
	status, body = e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+licID+"/enable", cookie, csrf, map[string]any{})
	if status != 200 || body["license"].(map[string]any)["status"] != "active" {
		t.Fatalf("affiliate enable own license: %d %v", status, body)
	}
	status, body = e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+licID+"/revoke", cookie, csrf, map[string]any{})
	if status != 200 || body["license"].(map[string]any)["status"] != "revoked" {
		t.Fatalf("affiliate revoke own license: %d %v", status, body)
	}
	_, comms = e.admin("GET", "/admin/api/commissions?affiliate_id="+aff["id"].(string), nil)
	if comms["commissions"].([]any)[0].(map[string]any)["status"] != "cancelled" {
		t.Fatalf("revoke must cancel pending commission: %v", comms)
	}
	// Audit records the affiliate as license creator.
	_, audit := e.admin("GET", "/admin/api/audit?limit=100", nil)
	found := false
	for _, entry := range audit["audit"].([]any) {
		em := entry.(map[string]any)
		if em["action"] == "license.create" &&
			em["actor"] == "affiliate:"+aff["id"].(string) {
			found = true
		}
	}
	if !found {
		t.Fatalf("audit missing affiliate license.create: %v", audit)
	}
}

func TestAffiliateLicenseLimitsAndIsolation(t *testing.T) {
	e := newTestEnv(t, nil)
	e.login()
	status, body := e.admin("POST", "/admin/api/affiliates", map[string]any{
		"name": "همکار محدود", "username": "limited", "commission_bps": 1000,
		"referral_code": "LIMITED", "active": true,
		"max_duration_days": 90, "allowed_plans": []string{"pro"},
		"min_price_minor": 500_000, "monthly_license_cap": 2,
	})
	if status != 200 {
		t.Fatalf("create limited affiliate: %d %v", status, body)
	}
	aff := body["affiliate"].(map[string]any)
	if aff["max_duration_days"] != float64(90) ||
		aff["min_price_minor"] != float64(500_000) ||
		aff["monthly_license_cap"] != float64(2) ||
		len(aff["allowed_plans"].([]any)) != 1 {
		t.Fatalf("affiliate limits in response: %v", aff)
	}
	pw := body["password_once"].(string)
	_, cookie, csrf := e.affiliateLogin("limited", pw)
	create := func(plan string, days int, price int64) (int, map[string]any) {
		return e.affiliateAPI("POST", "/affiliate/api/licenses", cookie, csrf,
			map[string]any{"plan": plan, "duration_days": days,
				"max_activations": 1, "note": "مشتری", "price_minor": price})
	}
	if status, body := create("pro", 365, 600_000); status != 400 ||
		body["error"] != "duration_limit" {
		t.Fatalf("duration limit: %d %v", status, body)
	}
	if status, body := create("basic", 90, 600_000); status != 400 ||
		body["error"] != "plan_not_allowed" {
		t.Fatalf("plan limit: %d %v", status, body)
	}
	if status, body := create("pro", 90, 100_000); status != 400 ||
		body["error"] != "price_below_minimum" {
		t.Fatalf("price floor: %d %v", status, body)
	}
	var ownID string
	for i := 0; i < 2; i++ {
		status, body := create("pro", 90, 600_000)
		if status != 200 {
			t.Fatalf("create within limits %d: %d %v", i, status, body)
		}
		ownID = body["license"].(map[string]any)["id"].(string)
	}
	if status, body := create("pro", 90, 600_000); status != 400 ||
		body["error"] != "monthly_cap_reached" {
		t.Fatalf("monthly cap: %d %v", status, body)
	}
	// Extend beyond the duration cap is refused too.
	if status, body := e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+ownID+"/extend", cookie, csrf,
		map[string]any{"days": 30}); status != 400 ||
		body["error"] != "duration_limit" {
		t.Fatalf("extend duration limit: %d %v", status, body)
	}
	// Admin raises the cap (audited); creation works again. An update
	// omitting limits preserves them.
	status, _ = e.admin("POST", "/admin/api/affiliates/"+aff["id"].(string)+"/update",
		map[string]any{"name": "همکار محدود", "commission_bps": 1000,
			"referral_code": "LIMITED", "active": true,
			"max_duration_days": 90, "allowed_plans": []string{"pro"},
			"min_price_minor": 500_000, "monthly_license_cap": 3})
	if status != 200 {
		t.Fatalf("raise monthly cap: %d", status)
	}
	if status, body := create("pro", 90, 600_000); status != 200 {
		t.Fatalf("create after cap raise: %d %v", status, body)
	}
	status, _ = e.admin("POST", "/admin/api/affiliates/"+aff["id"].(string)+"/update",
		map[string]any{"name": "همکار محدود", "commission_bps": 1000,
			"referral_code": "LIMITED", "active": true})
	if status != 200 {
		t.Fatalf("update omitting limits: %d", status)
	}
	_, affs := e.admin("GET", "/admin/api/affiliates", nil)
	a0 := affs["affiliates"].([]any)[0].(map[string]any)
	if a0["monthly_license_cap"] != float64(3) ||
		a0["max_duration_days"] != float64(90) {
		t.Fatalf("limits must survive omitted update: %v", a0)
	}
	_, audit := e.admin("GET", "/admin/api/audit?limit=100", nil)
	foundLimits := false
	for _, entry := range audit["audit"].([]any) {
		detail, _ := entry.(map[string]any)["detail"].(string)
		if strings.Contains(detail, "monthly_cap=3") {
			foundLimits = true
		}
	}
	if !foundLimits {
		t.Fatal("audit missing limit change")
	}
	// Isolation: another affiliate sees none of these and cannot act
	// on them; admin-created licenses are equally invisible (404).
	_, pwOther := e.createAffiliate("other", 1000, "OTHER")
	_, cookieOther, csrfOther := e.affiliateLogin("other", pwOther)
	status, list := e.affiliateAPI("GET", "/affiliate/api/licenses",
		cookieOther, csrfOther, nil)
	if status != 200 || list["total"] != float64(0) {
		t.Fatalf("other affiliate license list: %d %v", status, list)
	}
	if status, _ := e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+ownID+"/disable",
		cookieOther, csrfOther, map[string]any{}); status != 404 {
		t.Fatalf("other affiliate action on license: %d", status)
	}
	_, adminLicID := e.createLicense("pro", 365, 1)
	if status, _ := e.affiliateAPI("POST",
		"/affiliate/api/licenses/"+adminLicID+"/revoke",
		cookie, csrf, map[string]any{}); status != 404 {
		t.Fatalf("affiliate action on admin license: %d", status)
	}
	_, list = e.affiliateAPI("GET", "/affiliate/api/licenses", cookie, csrf, nil)
	if list["total"] != float64(3) {
		t.Fatalf("affiliate list must exclude admin licenses: %v", list)
	}
	// Disabled affiliate cannot create (session invalidated too).
	status, _ = e.admin("POST", "/admin/api/affiliates/"+aff["id"].(string)+"/update",
		map[string]any{"name": "همکار محدود", "commission_bps": 1000,
			"referral_code": "LIMITED", "active": false})
	if status != 200 {
		t.Fatalf("disable affiliate: %d", status)
	}
	if status, _ := create("pro", 90, 600_000); status != 401 {
		t.Fatalf("disabled affiliate create license: %d", status)
	}
}
