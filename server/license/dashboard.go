package main

// dashboardHTML is the entire admin UI: one embedded page, no external
// assets or requests. Persian-only, RTL, styled with the Helium design
// system (new-layouts-v2): light background, white cards, green primary.
// All server/user data is rendered with textContent/createElement (never
// innerHTML), so stored business names etc. cannot inject markup.
var dashboardHTML = `<!DOCTYPE html>
<html lang="fa" dir="rtl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>پنل مدیریت هلیوم</title>
<style>
:root{
  --bg:#F3F4F6;--card:#ffffff;--text:#111827;--muted:#6B7280;--border:#E5E7EB;
  --primary:#16A34A;--dark:#064E3B;--mint:#DCFCE7;--mint2:#F0FDF4;
  --success:#22C55E;--warning:#F59E0B;--error:#EF4444;--info:#0EA5E9;
  --radius:12px;--radius-lg:16px;
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);
  font-family:Vazirmatn,"Vazir Matn",Tahoma,system-ui,sans-serif;font-size:14px;line-height:1.7}
button{font-family:inherit;background:#fff;color:var(--text);border:1px solid var(--border);
  border-radius:8px;padding:8px 16px;cursor:pointer;font-size:14px;transition:background .15s,border-color .15s}
button:hover{border-color:var(--primary);background:var(--mint2)}
button.primary{background:var(--primary);border-color:var(--primary);color:#fff;font-weight:700}
button.primary:hover{background:var(--dark)}
button.danger{color:var(--error)}button.danger:hover{background:#FEF2F2;border-color:var(--error)}
button:disabled{opacity:.5;cursor:not-allowed}
input,select,textarea{font-family:inherit;background:#fff;color:var(--text);border:1px solid var(--border);
  border-radius:8px;padding:9px 12px;font-size:14px;width:100%}
input:focus,select:focus,textarea:focus{outline:2px solid var(--mint);border-color:var(--primary)}
label{display:block;font-size:12px;color:var(--muted);margin:12px 0 4px;font-weight:600}
h1{font-size:24px;margin:0;font-weight:800}h2{font-size:16px;margin:0 0 12px;font-weight:700}
.sub{color:var(--muted);font-size:13px}
.hidden{display:none!important}.muted{color:var(--muted)}
.mono{font-family:ui-monospace,Menlo,Consolas,monospace;font-size:12px;direction:ltr;unicode-bidi:embed;white-space:nowrap}
.err{color:var(--error);min-height:24px;font-size:13px}
.card{background:var(--card);border:1px solid var(--border);border-radius:var(--radius-lg);
  padding:20px;margin-bottom:16px;box-shadow:0 1px 2px rgba(17,24,39,.04)}
/* چیدمان اصلی: نوار کناری راست (RTL) + محتوا */
#app{display:grid;grid-template-columns:264px 1fr;min-height:100vh}
aside{background:#fff;border-inline-end:1px solid var(--border);padding:20px 16px;
  display:flex;flex-direction:column;gap:4px;position:sticky;top:0;height:100vh}
aside .brand{padding:4px 8px 18px;border-bottom:1px solid var(--border);margin-bottom:14px}
aside .brand img{height:44px;width:auto;display:block}
aside .brand .sub{margin-top:6px}
nav{display:flex;flex-direction:column;gap:4px}
nav button{display:flex;align-items:center;gap:10px;width:100%;text-align:right;border:none;
  background:transparent;padding:11px 14px;border-radius:10px;font-size:14px}
nav button svg{width:19px;height:19px;flex:0 0 auto;stroke:currentColor;fill:none;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round}
nav button:hover{background:var(--mint2)}
nav button.active{background:var(--primary);color:#fff;font-weight:700}
aside .spacer{flex:1}
aside .foot{border-top:1px solid var(--border);padding-top:14px;display:flex;flex-direction:column;gap:8px}
main{padding:26px 28px 60px;max-width:1240px;width:100%;margin:0 auto}
.topbar{display:flex;align-items:center;gap:14px;margin-bottom:20px;flex-wrap:wrap}
.topbar .spacer{flex:1}
.badge{display:inline-flex;align-items:center;gap:6px;background:var(--mint);color:var(--dark);
  border-radius:99px;padding:3px 12px;font-size:12px;font-weight:700}
.badge.warn{background:#FEF3C7;color:#92400E}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:14px;margin-bottom:16px}
.stat{background:#fff;border:1px solid var(--border);border-radius:var(--radius-lg);padding:18px;
  box-shadow:0 1px 2px rgba(17,24,39,.04)}
.stat .n{font-size:28px;font-weight:800;color:var(--dark);line-height:1.3}
.stat .l{color:var(--muted);font-size:12px;font-weight:600}
.table-wrap{overflow-x:auto}
table{width:100%;border-collapse:collapse;font-size:13px;min-width:640px}
th,td{text-align:right;padding:10px 10px;border-bottom:1px solid var(--border);vertical-align:top;word-break:break-word}
th{color:var(--muted);font-weight:700;background:var(--mint2);white-space:nowrap}
tr.clickable{cursor:pointer}tr.clickable:hover td{background:var(--mint2)}
.row{display:flex;gap:12px;flex-wrap:wrap;align-items:end}.row>*{flex:1;min-width:150px}.row>.shrink{flex:0 0 auto}
.pill{display:inline-block;padding:1px 10px;border-radius:99px;font-size:11px;font-weight:700;white-space:nowrap}
.pill.active,.pill.trial{background:var(--mint);color:var(--dark)}
.pill.revoked,.pill.disabled,.pill.expired{background:#FEE2E2;color:#991B1B}
.pill.reset,.pill.unknown,.pill.none{background:#E5E7EB;color:#374151}
.banner{border:1px solid var(--success);background:var(--mint2);border-radius:var(--radius);padding:16px;margin-bottom:16px}
.banner .code{font-size:20px;font-weight:800;letter-spacing:.04em;direction:ltr;text-align:right}
.kv{display:grid;grid-template-columns:200px 1fr;gap:8px 16px;font-size:14px}
.kv dt{color:var(--muted);font-weight:600}.kv dd{margin:0;word-break:break-word}
.actions{display:flex;gap:6px;flex-wrap:wrap;align-items:center}
.actions input{width:84px}
/* ورود */
#login-wrap{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px;
  background:linear-gradient(160deg,var(--mint2),var(--bg) 55%)}
.login-card{background:#fff;border:1px solid var(--border);border-radius:var(--radius-lg);
  padding:34px 32px;width:100%;max-width:420px;box-shadow:0 12px 32px rgba(6,78,59,.10)}
.login-card img{height:56px;width:auto;display:block;margin:0 auto 8px}
.login-card h1{font-size:20px;text-align:center}
.login-card .sub{text-align:center;margin-bottom:18px}
.login-card button.primary{width:100%;padding:12px;font-size:15px;margin-top:6px}
.code-input{direction:ltr;text-align:center;font-size:24px;letter-spacing:.35em;font-weight:700}
/* امنیت / ورود دومرحله‌ای */
.qr-box{display:flex;gap:22px;flex-wrap:wrap;align-items:flex-start}
.qr-box svg{background:#fff;border:1px solid var(--border);border-radius:var(--radius);padding:10px}
.secret-box{background:var(--mint2);border:1px dashed var(--primary);border-radius:var(--radius);
  padding:12px 16px;word-break:break-all}
.recovery-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(170px,1fr));gap:10px;margin:12px 0}
.recovery-grid div{background:var(--mint2);border:1px solid var(--border);border-radius:8px;
  padding:10px;text-align:center;font-weight:700}
@media (max-width:860px){
  #app{grid-template-columns:1fr}
  aside{position:static;height:auto;border-inline-end:none;border-bottom:1px solid var(--border)}
  nav{flex-direction:row;flex-wrap:wrap}nav button{width:auto}
  main{padding:18px 14px 48px}.kv{grid-template-columns:130px 1fr}
}
</style>
</head>
<body>

<section id="login-wrap" class="hidden">
  <div class="login-card">
    <img src="data:image/png;base64,` + heliumLogoPNGBase64 + `" alt="هلیوم">
    <h1>پنل مدیریت هلیوم</h1>
    <p class="sub">مدیریت مجوزها، دوره‌های آزمایشی، کسب‌وکارها و اعلان‌ها</p>

    <div id="login-step-password">
      <label for="password">رمز عبور مدیر</label>
      <input id="password" type="password" autocomplete="current-password">
      <p class="err" id="login-err"></p>
      <button id="login-btn" class="primary">ورود</button>
    </div>

    <div id="login-step-2fa" class="hidden">
      <p class="sub">کد شش‌رقمی برنامه احراز هویت را وارد کنید؛ یا یکی از کدهای بازیابی را بنویسید.</p>
      <label for="totp-code">کد ورود دومرحله‌ای</label>
      <input id="totp-code" class="code-input" inputmode="numeric" autocomplete="one-time-code" dir="ltr">
      <p class="err" id="login-2fa-err"></p>
      <button id="login-2fa-btn" class="primary">تأیید و ورود</button>
      <button id="login-back-btn" style="width:100%;margin-top:8px">بازگشت</button>
    </div>
  </div>
</section>

<section id="app" class="hidden">
  <aside>
    <div class="brand">
      <img src="data:image/png;base64,` + heliumLogoPNGBase64 + `" alt="هلیوم">
      <div class="sub">پنل مدیریت مجوزها</div>
    </div>
    <nav id="tabs">
      <button data-tab="overview" class="active"><svg viewBox="0 0 24 24"><path d="M3 10.5 12 3l9 7.5"/><path d="M5 9.5V21h14V9.5"/></svg>نمای کلی</button>
      <button data-tab="businesses"><svg viewBox="0 0 24 24"><rect x="3" y="7" width="18" height="13" rx="2"/><path d="M8 7V5a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/></svg>کسب‌وکارها</button>
      <button data-tab="licenses"><svg viewBox="0 0 24 24"><rect x="3" y="5" width="18" height="14" rx="2"/><path d="M3 10h18"/></svg>مجوزها</button>
      <button data-tab="activations"><svg viewBox="0 0 24 24"><path d="M13 2 4 14h6l-1 8 9-12h-6z"/></svg>فعال‌سازی‌ها</button>
      <button data-tab="trial-claims"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 3"/></svg>دوره‌های آزمایشی</button>
      <button data-tab="notifications"><svg viewBox="0 0 24 24"><path d="M18 8a6 6 0 1 0-12 0c0 7-3 8-3 8h18s-3-1-3-8"/><path d="M10 21a2 2 0 0 0 4 0"/></svg>اعلان‌ها</button>
      <button data-tab="security"><svg viewBox="0 0 24 24"><path d="M12 3l8 3v6c0 4.5-3.5 7.5-8 9-4.5-1.5-8-4.5-8-9V6z"/><path d="m9 12 2 2 4-4"/></svg>تنظیمات امنیت</button>
      <button data-tab="audit"><svg viewBox="0 0 24 24"><path d="M6 2h9l5 5v15H6z"/><path d="M14 2v6h6M9 13h6M9 17h6"/></svg>گزارش رویدادها</button>
    </nav>
    <div class="spacer"></div>
    <div class="foot">
      <span id="twofa-badge" class="badge hidden">ورود دومرحله‌ای فعال است</span>
      <button id="logout">خروج از حساب</button>
    </div>
  </aside>
  <main>
    <div class="topbar">
      <div>
        <h1 id="page-title">نمای کلی</h1>
        <div class="sub" id="page-sub">وضعیت مجوزها و کسب‌وکارهای هلیوم در یک نگاه</div>
      </div>
      <div class="spacer"></div>
      <span class="badge" id="server-date"></span>
    </div>
    <p class="err" id="app-err"></p>
    <div id="view"></div>
  </main>
</section>

<script>
"use strict";
let csrf = "";
let currentTab = "overview";
let enrollmentForced = false;

const TAB_TITLES = {
  "overview": ["نمای کلی", "وضعیت مجوزها و کسب‌وکارهای هلیوم در یک نگاه"],
  "businesses": ["کسب‌وکارها", "کسب‌وکارهای ثبت‌شده و آخرین مراجعه آن‌ها"],
  "licenses": ["مجوزها", "ساخت، تمدید، غیرفعال‌سازی و لغو کدهای مجوز"],
  "activations": ["فعال‌سازی‌ها", "دستگاه‌های فعال‌شده با هر مجوز"],
  "trial-claims": ["دوره‌های آزمایشی", "درخواست‌های دوره آزمایشی چهارده‌روزه در سمت سرور"],
  "notifications": ["اعلان‌ها", "ارسال پیام به همه مشتریان یا یک کسب‌وکار مشخص"],
  "security": ["تنظیمات امنیت", "ورود دومرحله‌ای با برنامه احراز هویت و کدهای بازیابی"],
  "audit": ["گزارش رویدادها", "رویدادهای مدیریتی و امنیتی ثبت‌شده"]
};
const STATUS_FA = {
  active: "فعال", trial: "آزمایشی", revoked: "لغوشده", disabled: "غیرفعال",
  expired: "منقضی‌شده", reset: "بازنشانی‌شده", unknown: "نامشخص", none: "بدون مجوز"
};
const KIND_FA = {paid: "پولی", trial: "آزمایشی"};
const TARGET_FA = {
  broadcast: "همگانی (همه مشتریان)", fingerprint: "اثر انگشت کسب‌وکار",
  device: "شناسه دستگاه", business: "شناسه کسب‌وکار"
};
const ACTION_FA = {
  "admin.login": "ورود مدیر", "admin.logout": "خروج مدیر",
  "admin.login_failed": "تلاش ناموفق برای ورود",
  "admin.login_2fa_pending": "ورود؛ در انتظار کد دومرحله‌ای",
  "admin.login_2fa_failed": "کد دومرحله‌ای نادرست",
  "admin.login_enroll_required": "ورود؛ فعال‌سازی دومرحله‌ای الزامی است",
  "admin.2fa_enroll_started": "آغاز فعال‌سازی ورود دومرحله‌ای",
  "admin.2fa_enabled": "فعال‌شدن ورود دومرحله‌ای",
  "admin.2fa_confirm_failed": "تأیید ناموفق فعال‌سازی دومرحله‌ای",
  "admin.2fa_disabled": "غیرفعال‌شدن ورود دومرحله‌ای",
  "admin.2fa_recovery_used": "استفاده از کد بازیابی",
  "admin.2fa_recovery_regenerated": "ساخت دوباره کدهای بازیابی",
  "admin.2fa_reset_cli": "بازنشانی دومرحله‌ای از خط فرمان",
  "admin.2fa_reset_env": "بازنشانی دومرحله‌ای با متغیر محیطی",
  "license.create": "ساخت مجوز", "license.revoke": "لغو مجوز",
  "license.disable": "غیرفعال‌سازی مجوز", "license.enable": "فعال‌سازی مجوز",
  "license.extend": "تمدید مجوز", "license.activate": "فعال‌سازی مجوز توسط مشتری",
  "license.renew": "تمدید مجوز توسط مشتری", "trial.activate": "آغاز دوره آزمایشی",
  "trial.reset": "بازنشانی دوره آزمایشی",
  "notification.create": "ساخت اعلان",
  "notification.activate": "فعال‌سازی اعلان",
  "notification.deactivate": "غیرفعال‌سازی اعلان"
};
const ERROR_FA = {
  invalid_credentials: "رمز عبور نادرست است.",
  invalid_code: "کد واردشده نادرست یا منقضی است.",
  rate_limited: "تلاش‌های زیادی انجام شده است؛ کمی صبر کنید و دوباره تلاش کنید.",
  unauthorized: "نشست شما پایان یافته است؛ دوباره وارد شوید.",
  two_factor_required: "ابتدا کد ورود دومرحله‌ای را وارد کنید.",
  enrollment_required: "ابتدا ورود دومرحله‌ای را فعال کنید.",
  no_pending_enrollment: "فعال‌سازی در جریانی وجود ندارد؛ از ابتدا شروع کنید.",
  env_provisioned: "ورود دومرحله‌ای با متغیر محیطی سرور تنظیم شده است؛ برای تغییر، آن را از سرور حذف کنید.",
  two_factor_not_enabled: "ورود دومرحله‌ای فعال نیست.",
  invalid_request: "درخواست نامعتبر است؛ ورودی‌ها را بررسی کنید.",
  not_found: "موردی یافت نشد.",
  csrf_failed: "درخواست رد شد؛ صفحه را تازه‌سازی کنید."
};

function el(tag, text, cls) {
  const n = document.createElement(tag);
  if (text !== undefined && text !== null) n.textContent = String(text);
  if (cls) n.className = cls;
  return n;
}
function faNum(n) {
  return Number(n || 0).toLocaleString("fa-IR");
}
function fmtTime(ts) {
  if (!ts) return "—";
  return new Intl.DateTimeFormat("fa-IR-u-ca-persian", {
    year: "numeric", month: "2-digit", day: "2-digit",
    hour: "2-digit", minute: "2-digit"
  }).format(new Date(ts * 1000));
}
function short(s, n) {
  s = String(s || "");
  return s.length > (n || 18) ? s.slice(0, n || 18) + "…" : s;
}
async function api(path, opts) {
  opts = opts || {};
  opts.headers = Object.assign({"Content-Type": "application/json"}, opts.headers || {});
  if (opts.method && opts.method !== "GET") opts.headers["X-CSRF-Token"] = csrf;
  if (opts.body && typeof opts.body !== "string") opts.body = JSON.stringify(opts.body);
  const res = await fetch(path, opts);
  let data = {};
  try { data = await res.json(); } catch (e) { /* پاسخ غیر JSON */ }
  if (!res.ok || data.ok === false) {
    throw new Error(ERROR_FA[data.error] || "خطایی رخ داد؛ دوباره تلاش کنید.");
  }
  return data;
}
function showErr(msg) { document.getElementById("app-err").textContent = msg || ""; }
function pill(status) {
  return el("span", STATUS_FA[status] || status || "—", "pill " + (status || ""));
}
function table(headers, rows) {
  const wrap = el("div", null, "table-wrap");
  const t = el("table");
  const thead = el("thead"); const hr = el("tr");
  headers.forEach(h => hr.appendChild(el("th", h)));
  thead.appendChild(hr); t.appendChild(thead);
  const tb = el("tbody");
  rows.forEach(r => tb.appendChild(r));
  t.appendChild(tb);
  wrap.appendChild(t);
  return wrap;
}
function row(cells, onclick) {
  const tr = el("tr");
  if (onclick) { tr.className = "clickable"; tr.addEventListener("click", onclick); }
  cells.forEach(c => {
    const td = el("td");
    if (c instanceof Node) td.appendChild(c);
    else td.textContent = (c === undefined || c === null || c === "") ? "—" : String(c);
    tr.appendChild(td);
  });
  return tr;
}
function monoCell(text) { return el("span", text || "—", "mono"); }
function actionBtn(label, cls, fn) {
  const b = el("button", label, cls || "");
  b.addEventListener("click", async (ev) => {
    ev.stopPropagation();
    try { showErr(""); await fn(); } catch (e) { showErr(e.message); }
  });
  return b;
}
function actionsCell(buttons) {
  const d = el("div", null, "actions");
  buttons.forEach(b => d.appendChild(b));
  return d;
}
function field(label, input) {
  const w = el("div"); w.appendChild(el("label", label)); w.appendChild(input); return w;
}

async function render() {
  showErr("");
  const view = document.getElementById("view");
  view.textContent = "";
  document.querySelectorAll("#tabs button").forEach(b =>
    b.classList.toggle("active", b.dataset.tab === currentTab));
  const title = TAB_TITLES[currentTab] || TAB_TITLES.overview;
  document.getElementById("page-title").textContent = title[0];
  document.getElementById("page-sub").textContent = title[1];
  try {
    if (currentTab === "overview") await viewHome(view);
    else if (currentTab === "businesses") await viewBiz(view);
    else if (currentTab === "licenses") await viewLics(view);
    else if (currentTab === "activations") await viewActs(view);
    else if (currentTab === "trial-claims") await viewTrials(view);
    else if (currentTab === "notifications") await viewNotifs(view);
    else if (currentTab === "security") await viewSec(view);
    else if (currentTab === "audit") await viewLog(view);
  } catch (e) { showErr(e.message); }
}

async function viewHome(view) {
  const s = await api("/admin/api/stats");
  const grid = el("div", null, "grid");
  [["کسب‌وکارها", s.businesses], ["مراجعه در ۲۴ ساعت گذشته", s.businesses_seen_24h],
   ["مراجعه در ۷ روز گذشته", s.businesses_seen_7d],
   ["همه مجوزها", s.licenses], ["مجوزهای فعال", s.licenses_active],
   ["دوره‌های آزمایشی", s.trials], ["مجوزهای لغوشده", s.licenses_revoked],
   ["مجوزهای غیرفعال", s.licenses_disabled], ["فعال‌سازی‌ها", s.activations],
   ["درخواست‌های آزمایشی", s.trial_claims],
   ["دوره‌های آزمایشی فعال", s.trial_claims_active],
   ["اعلان‌های فعال", s.notifications_active]
  ].forEach(pair => {
    const c = el("div", null, "stat");
    c.appendChild(el("div", faNum(pair[1]), "n"));
    c.appendChild(el("div", pair[0], "l"));
    grid.appendChild(c);
  });
  view.appendChild(grid);
  const card = el("div", null, "card");
  card.appendChild(el("h2", "مشخصات سرور"));
  const dl = el("dl", null, "kv");
  dl.appendChild(el("dt", "زمان سرور"));
  dl.appendChild(el("dd", fmtTime(s.server_time)));
  dl.appendChild(el("dt", "کلید عمومی سرور"));
  const dd = el("dd"); dd.appendChild(monoCell(s.public_key)); dl.appendChild(dd);
  card.appendChild(dl);
  view.appendChild(card);
}

async function viewBiz(view, query) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "کسب‌وکارهای ثبت‌شده"));
  const r = el("div", null, "row");
  const searchWrap = el("div");
  const input = el("input");
  input.placeholder = "جستجو بر اساس نام، تلفن، شناسه مالیاتی، دستگاه یا اثر انگشت…";
  input.value = query || "";
  searchWrap.appendChild(input); r.appendChild(searchWrap);
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("جستجو", "primary", async () => {
    const v = document.getElementById("view"); v.textContent = "";
    await viewBiz(v, input.value);
  }));
  r.appendChild(btnWrap);
  card.appendChild(r);
  const data = await api("/admin/api/businesses?limit=200&q=" + encodeURIComponent(query || ""));
  card.appendChild(el("p", faNum(data.total) + " کسب‌وکار", "muted"));
  const rows = data.businesses.map(b => row([
    b.name || "بدون نام (رضایت ثبت اطلاعات نداده است)", b.owner_name, b.phone,
    pill(b.status), fmtTime(b.last_seen),
    monoCell(short(b.device_id, 14)), monoCell(short(b.business_fingerprint, 14))
  ], () => viewBizDetail(view, b.id)));
  card.appendChild(table(
    ["نام کسب‌وکار", "مالک", "تلفن", "وضعیت", "آخرین مراجعه", "دستگاه", "اثر انگشت"], rows));
  view.appendChild(card);
}

async function viewBizDetail(view, id) {
  const data = await api("/admin/api/businesses/" + encodeURIComponent(id));
  view.textContent = "";
  const b = data.business;
  const card = el("div", null, "card");
  card.appendChild(el("h2", b.name || "کسب‌وکار بدون نام"));
  const dl = el("dl", null, "kv");
  const pairs = [
    ["شناسه کسب‌وکار", monoCell(b.id)], ["دستگاه", monoCell(b.device_id)],
    ["همه دستگاه‌ها", monoCell((b.device_ids || []).join("، "))],
    ["اثر انگشت کسب‌وکار", monoCell(b.business_fingerprint)],
    ["مالک", b.owner_name], ["نام کاربری", b.username], ["تلفن", b.phone],
    ["شناسه مالیاتی", b.tax_id], ["نشانی", b.address],
    ["سیستم‌عامل", b.os], ["نسخه برنامه", b.app_version],
    ["رضایت ثبت اطلاعات", b.consent ? "بله" : "خیر"],
    ["وضعیت", STATUS_FA[b.status] || b.status],
    ["مجوز", monoCell(b.license_id)],
    ["نخستین مراجعه", fmtTime(b.first_seen)],
    ["آخرین مراجعه", fmtTime(b.last_seen)],
    ["تعداد مراجعه‌ها", faNum(b.heartbeats)]
  ];
  pairs.forEach(pair => {
    dl.appendChild(el("dt", pair[0]));
    const dd = el("dd");
    if (pair[1] instanceof Node) dd.appendChild(pair[1]);
    else dd.textContent = pair[1] || "—";
    dl.appendChild(dd);
  });
  card.appendChild(dl);
  view.appendChild(card);
  const card2 = el("div", null, "card");
  card2.appendChild(el("h2", "فعال‌سازی‌های این کسب‌وکار"));
  const rows = data.activations.map(a => row([
    monoCell(a.license_id), monoCell(short(a.device_id, 16)),
    fmtTime(a.issued_at), fmtTime(a.expires_at)
  ]));
  card2.appendChild(table(["مجوز", "دستگاه", "تاریخ صدور", "تاریخ پایان"], rows));
  card2.appendChild(actionBtn("بازگشت به کسب‌وکارها", "", async () => render()));
  view.appendChild(card2);
}

async function viewLics(view) {
  const form = el("div", null, "card");
  form.appendChild(el("h2", "ساخت مجوز تازه"));
  const r = el("div", null, "row");
  const plan = el("input"); plan.value = "pro"; plan.dir = "ltr";
  const days = el("input"); days.type = "number"; days.value = "365"; days.min = "1";
  const max = el("input"); max.type = "number"; max.value = "1"; max.min = "1";
  const note = el("input"); note.placeholder = "نام مشتری یا یادداشت";
  r.appendChild(field("طرح", plan));
  r.appendChild(field("مدت اعتبار (روز)", days));
  r.appendChild(field("بیشترین تعداد فعال‌سازی", max));
  r.appendChild(field("یادداشت", note));
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("ساخت کد مجوز", "primary", async () => {
    const data = await api("/admin/api/licenses", {method: "POST", body: {
      plan: plan.value, duration_days: parseInt(days.value, 10) || 365,
      max_activations: parseInt(max.value, 10) || 1, note: note.value
    }});
    const banner = el("div", null, "banner");
    banner.appendChild(el("div", "کد مجوز فقط همین یک بار نمایش داده می‌شود؛ همین حالا آن را کپی کنید:", "muted"));
    banner.appendChild(el("div", data.code, "code mono"));
    banner.appendChild(actionBtn("کپی کردن کد", "", async () => {
      if (navigator.clipboard) await navigator.clipboard.writeText(data.code);
    }));
    form.insertBefore(banner, form.children[1]);
    await refreshLicenseTable(view);
  }));
  r.appendChild(btnWrap);
  form.appendChild(r);
  view.appendChild(form);
  const holder = el("div"); holder.id = "license-table";
  view.appendChild(holder);
  await refreshLicenseTable(view);
}

async function refreshLicenseTable(view) {
  const holder = view.querySelector("#license-table");
  if (!holder) return;
  holder.textContent = "";
  const data = await api("/admin/api/licenses?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "مجوزها (" + faNum(data.total) + ")"));
  const rows = data.licenses.map(l => {
    const extendDays = el("input");
    extendDays.type = "number"; extendDays.value = "365"; extendDays.min = "1";
    extendDays.title = "تمدید به تعداد روز";
    const acts = [
      actionBtn("تمدید", "", async () => {
        await api("/admin/api/licenses/" + l.id + "/extend",
          {method: "POST", body: {days: parseInt(extendDays.value, 10) || 0}});
        await refreshLicenseTable(view);
      }),
      extendDays
    ];
    if (l.status === "active") {
      acts.push(actionBtn("غیرفعال‌سازی", "", async () => {
        await api("/admin/api/licenses/" + l.id + "/disable", {method: "POST", body: {}});
        await refreshLicenseTable(view);
      }));
      acts.push(actionBtn("لغو مجوز", "danger", async () => {
        if (!confirm("مجوز " + l.id + " لغو شود؟ مشتری در مراجعه بعدی دسترسی نوشتن را از دست می‌دهد.")) return;
        await api("/admin/api/licenses/" + l.id + "/revoke", {method: "POST", body: {}});
        await refreshLicenseTable(view);
      }));
    } else if (l.status === "disabled") {
      acts.push(actionBtn("فعال‌سازی", "", async () => {
        await api("/admin/api/licenses/" + l.id + "/enable", {method: "POST", body: {}});
        await refreshLicenseTable(view);
      }));
    }
    return row([
      monoCell(l.id), l.plan === "trial" ? "آزمایشی" : l.plan, KIND_FA[l.kind] || l.kind, pill(l.status),
      monoCell(l.code_hint ? "…" + l.code_hint : "—"),
      faNum(l.activations_count) + " از " + faNum(l.max_activations),
      faNum(l.duration_days) + " روز",
      l.latest_expires_at ? fmtTime(l.latest_expires_at) : "هنوز فعال نشده است",
      l.note, actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["شناسه", "طرح", "نوع", "وضعیت", "کد", "فعال‌سازی‌ها", "مدت", "پایان اعتبار", "یادداشت", "عملیات"], rows));
  holder.appendChild(card);
}

async function viewActs(view) {
  const data = await api("/admin/api/activations?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "فعال‌سازی‌ها (" + faNum(data.total) + ")"));
  const rows = data.activations.map(a => row([
    monoCell(a.license_id), a.plan === "trial" ? "آزمایشی" : a.plan, KIND_FA[a.kind] || a.kind, pill(a.status),
    monoCell(short(a.device_id, 16)), monoCell(short(a.business_fingerprint, 16)),
    monoCell(a.business_id), fmtTime(a.issued_at), fmtTime(a.expires_at)
  ]));
  card.appendChild(table(
    ["مجوز", "طرح", "نوع", "وضعیت", "دستگاه", "اثر انگشت", "کسب‌وکار", "تاریخ صدور", "پایان اعتبار"], rows));
  view.appendChild(card);
}

async function viewTrials(view, query) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "درخواست‌های دوره آزمایشی"));
  card.appendChild(el("p",
    "دوره آزمایشی چهارده‌روزه در سمت سرور ثبت می‌شود. بازنشانی یک درخواست، دوره آزمایشی تازه‌ای را ممکن می‌کند " +
    "(برای نمونه پس از تعویض قانونی دستگاه) و مجوز آزمایشی قبلی را غیرفعال می‌کند.", "muted"));
  const r = el("div", null, "row");
  const searchWrap = el("div");
  const input = el("input");
  input.placeholder = "جستجو بر اساس شناسه درخواست، دستگاه، اثر انگشت یا مجوز…";
  input.value = query || "";
  searchWrap.appendChild(input); r.appendChild(searchWrap);
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("جستجو", "primary", async () => {
    const v = document.getElementById("view"); v.textContent = "";
    await viewTrials(v, input.value);
  }));
  r.appendChild(btnWrap);
  card.appendChild(r);
  const data = await api("/admin/api/trial-claims?limit=200&q=" + encodeURIComponent(query || ""));
  card.appendChild(el("p", faNum(data.total) + " درخواست", "muted"));
  const rows = data.trial_claims.map(c => {
    const acts = [];
    if (c.status !== "reset") {
      acts.push(actionBtn("بازنشانی و اجازه دوره تازه", "danger", async () => {
        if (!confirm("درخواست آزمایشی " + c.id + " بازنشانی شود؟ دوره آزمایشی تازه ممکن می‌شود و مجوز قبلی غیرفعال خواهد شد.")) return;
        await api("/admin/api/trial-claims/" + c.id + "/reset", {method: "POST", body: {}});
        await render();
      }));
    }
    return row([
      monoCell(c.id), pill(c.status), fmtTime(c.claimed_at), fmtTime(c.expires_at),
      monoCell(short(c.device_id, 14)), monoCell(short(c.business_fingerprint, 14)),
      monoCell(short(c.device_fingerprint, 14)),
      faNum((c.device_signals || []).length) + " نشانه",
      faNum((c.business_identity_hashes || []).length) + " هویت",
      monoCell(c.license_id), actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["درخواست", "وضعیت", "تاریخ درخواست", "پایان دوره", "دستگاه", "اثر انگشت کسب‌وکار",
     "اثر انگشت دستگاه", "نشانه‌ها", "هویت‌ها", "مجوز", "عملیات"], rows));
  view.appendChild(card);
}

async function viewNotifs(view) {
  const form = el("div", null, "card");
  form.appendChild(el("h2", "نوشتن اعلان تازه"));
  const title = el("input"); title.placeholder = "عنوان اعلان";
  const body = el("textarea"); body.rows = 3; body.placeholder = "متن پیام";
  const url = el("input"); url.placeholder = "پیوند (اختیاری)"; url.dir = "ltr";
  const targetType = el("select");
  Object.keys(TARGET_FA).forEach(k => {
    const o = el("option", TARGET_FA[k]); o.value = k; targetType.appendChild(o);
  });
  const targetValue = el("input");
  targetValue.placeholder = "مقدار گیرنده (برای اعلان همگانی لازم نیست)";
  form.appendChild(field("عنوان", title));
  form.appendChild(field("متن پیام", body));
  const r = el("div", null, "row");
  r.appendChild(field("پیوند", url));
  r.appendChild(field("گیرنده", targetType));
  r.appendChild(field("مقدار گیرنده", targetValue));
  form.appendChild(r);
  const send = actionBtn("ارسال اعلان", "primary", async () => {
    await api("/admin/api/notifications", {method: "POST", body: {
      title: title.value, body: body.value, url: url.value,
      target_type: targetType.value, target_value: targetValue.value
    }});
    await render();
  });
  send.style.marginTop = "14px";
  form.appendChild(send);
  view.appendChild(form);

  const data = await api("/admin/api/notifications?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "اعلان‌ها (" + faNum(data.total) + ")"));
  const rows = data.notifications.map(n => {
    const acts = [];
    if (n.active) {
      acts.push(actionBtn("غیرفعال‌سازی", "danger", async () => {
        await api("/admin/api/notifications/" + n.id + "/deactivate", {method: "POST", body: {}});
        await render();
      }));
    } else {
      acts.push(actionBtn("فعال‌سازی", "", async () => {
        await api("/admin/api/notifications/" + n.id + "/activate", {method: "POST", body: {}});
        await render();
      }));
    }
    return row([
      n.title, n.body, monoCell(n.url), TARGET_FA[n.target_type] || n.target_type,
      monoCell(n.target_value || "—"), n.active ? "فعال" : "غیرفعال",
      fmtTime(n.created_at), actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["عنوان", "متن", "پیوند", "گیرنده", "مقدار", "وضعیت", "تاریخ ساخت", "عملیات"], rows));
  view.appendChild(card);
}

function qrSVG(rows) {
  const n = rows.length, quiet = 4, scale = 6;
  const size = (n + quiet * 2) * scale;
  const svg = document.createElementNS(document.querySelector("nav svg").namespaceURI, "svg");
  svg.setAttribute("width", size); svg.setAttribute("height", size);
  svg.setAttribute("viewBox", "0 0 " + size + " " + size);
  svg.setAttribute("role", "img");
  svg.setAttribute("aria-label", "کد QR فعال‌سازی ورود دومرحله‌ای");
  const bg = document.createElementNS(svg.namespaceURI, "rect");
  bg.setAttribute("width", size); bg.setAttribute("height", size);
  bg.setAttribute("fill", "#ffffff");
  svg.appendChild(bg);
  rows.forEach((r, y) => {
    for (let x = 0; x < r.length; x++) {
      if (r[x] !== "1") continue;
      const rect = document.createElementNS(svg.namespaceURI, "rect");
      rect.setAttribute("x", (x + quiet) * scale);
      rect.setAttribute("y", (y + quiet) * scale);
      rect.setAttribute("width", scale); rect.setAttribute("height", scale);
      rect.setAttribute("fill", "#064E3B");
      svg.appendChild(rect);
    }
  });
  return svg;
}

function recoveryCodesCard(codes) {
  const card = el("div", null, "banner");
  card.appendChild(el("h2", "کدهای بازیابی"));
  card.appendChild(el("p",
    "این کدها فقط همین یک بار نمایش داده می‌شوند. آن‌ها را در جای امنی نگه دارید؛ " +
    "هر کد فقط یک بار به‌جای کد برنامه احراز هویت کار می‌کند.", "muted"));
  const grid = el("div", null, "recovery-grid");
  codes.forEach(c => grid.appendChild(el("div", c, "mono")));
  card.appendChild(grid);
  card.appendChild(actionBtn("کپی کردن همه کدها", "", async () => {
    if (navigator.clipboard) await navigator.clipboard.writeText(codes.join("\n"));
  }));
  return card;
}

async function viewSec(view) {
  const st = await api("/admin/api/security");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "ورود دومرحله‌ای"));
  if (enrollmentForced && !st.two_factor_enabled) {
    card.appendChild(el("p",
      "فعال‌سازی ورود دومرحله‌ای برای این سرور الزامی است؛ پس از فعال‌سازی به پنل دسترسی خواهید داشت.", "err"));
  }
  const dl = el("dl", null, "kv");
  dl.appendChild(el("dt", "وضعیت"));
  dl.appendChild(el("dd", st.two_factor_enabled ? "فعال" : "غیرفعال"));
  if (st.env_provisioned) {
    dl.appendChild(el("dt", "منبع تنظیم"));
    dl.appendChild(el("dd", "متغیر محیطی سرور"));
  }
  if (st.two_factor_enabled) {
    dl.appendChild(el("dt", "کدهای بازیابی باقی‌مانده"));
    dl.appendChild(el("dd", faNum(st.recovery_codes_remaining) + " کد"));
    if (st.enrolled_at) {
      dl.appendChild(el("dt", "تاریخ فعال‌سازی"));
      dl.appendChild(el("dd", fmtTime(st.enrolled_at)));
    }
  }
  card.appendChild(dl);
  view.appendChild(card);

  const holder = el("div");
  view.appendChild(holder);

  if (!st.env_provisioned) {
    const enrollCard = el("div", null, "card");
    enrollCard.appendChild(el("h2",
      st.two_factor_enabled ? "فعال‌سازی دوباره با کلید تازه" : "فعال‌سازی ورود دومرحله‌ای"));
    enrollCard.appendChild(el("p",
      "با برنامه احراز هویت (مانند برنامه‌های سازگار با کد یک‌بارمصرف) کد QR را اسکن کنید، " +
      "سپس کد شش‌رقمی برنامه را برای تأیید وارد کنید.", "muted"));
    const pw = el("input"); pw.type = "password"; pw.autocomplete = "current-password";
    enrollCard.appendChild(field("رمز عبور مدیر", pw));
    let curCode = null;
    if (st.two_factor_enabled) {
      curCode = el("input"); curCode.className = "code-input"; curCode.dir = "ltr";
      curCode.inputMode = "numeric"; curCode.autocomplete = "one-time-code";
      enrollCard.appendChild(field("کد فعلی ورود دومرحله‌ای", curCode));
    }
    const startBtn = actionBtn("آغاز فعال‌سازی", "primary", async () => {
      const data = await api("/admin/api/security/2fa/enroll", {method: "POST", body: {
        password: pw.value, code: curCode ? curCode.value : ""
      }});
      holder.textContent = "";
      const c = el("div", null, "card");
      c.appendChild(el("h2", "اسکن کد QR"));
      const box = el("div", null, "qr-box");
      box.appendChild(qrSVG(data.qr_rows));
      const side = el("div");
      side.style.flex = "1"; side.style.minWidth = "260px";
      side.appendChild(el("p", "اگر اسکن ممکن نیست، این کلید را دستی در برنامه وارد کنید:", "muted"));
      const secretBox = el("div", data.secret, "secret-box mono");
      side.appendChild(secretBox);
      const confirmCode = el("input");
      confirmCode.className = "code-input"; confirmCode.dir = "ltr";
      confirmCode.inputMode = "numeric"; confirmCode.autocomplete = "one-time-code";
      side.appendChild(field("کد شش‌رقمی برنامه احراز هویت", confirmCode));
      const confirmBtn = actionBtn("تأیید و فعال‌سازی", "primary", async () => {
        const res = await api("/admin/api/security/2fa/confirm", {method: "POST", body: {
          code: confirmCode.value
        }});
        if (res.csrf_token) csrf = res.csrf_token;
        enrollmentForced = false;
        holder.textContent = "";
        holder.appendChild(recoveryCodesCard(res.recovery_codes || []));
        await refreshTwoFABadge();
      });
      confirmBtn.style.marginTop = "12px";
      side.appendChild(confirmBtn);
      box.appendChild(side);
      c.appendChild(box);
      holder.appendChild(c);
      confirmCode.focus();
    });
    startBtn.style.marginTop = "14px";
    enrollCard.appendChild(startBtn);
    view.appendChild(enrollCard);
  }

  if (st.two_factor_enabled) {
    const manage = el("div", null, "card");
    manage.appendChild(el("h2", "مدیریت ورود دومرحله‌ای"));
    const pw2 = el("input"); pw2.type = "password"; pw2.autocomplete = "current-password";
    const code2 = el("input"); code2.className = "code-input"; code2.dir = "ltr";
    code2.inputMode = "numeric"; code2.autocomplete = "one-time-code";
    manage.appendChild(field("رمز عبور مدیر", pw2));
    manage.appendChild(field("کد فعلی ورود دومرحله‌ای یا کد بازیابی", code2));
    const btns = el("div", null, "actions");
    btns.style.marginTop = "14px";
    btns.appendChild(actionBtn("ساخت دوباره کدهای بازیابی", "", async () => {
      const res = await api("/admin/api/security/2fa/recovery", {method: "POST", body: {
        password: pw2.value, code: code2.value
      }});
      holder.textContent = "";
      holder.appendChild(recoveryCodesCard(res.recovery_codes || []));
    }));
    if (!st.env_provisioned) {
      btns.appendChild(actionBtn("غیرفعال‌سازی ورود دومرحله‌ای", "danger", async () => {
        if (!confirm("ورود دومرحله‌ای غیرفعال شود؟ پس از آن فقط رمز عبور برای ورود کافی خواهد بود.")) return;
        await api("/admin/api/security/2fa/disable", {method: "POST", body: {
          password: pw2.value, code: code2.value
        }});
        await refreshTwoFABadge();
        await render();
      }));
    }
    manage.appendChild(btns);
    if (st.env_provisioned) {
      manage.appendChild(el("p",
        "چون کلید دومرحله‌ای با متغیر محیطی سرور تنظیم شده است، غیرفعال‌سازی از پنل ممکن نیست؛ " +
        "متغیر محیطی را از سرور حذف کنید.", "muted"));
    }
    view.appendChild(manage);
  }
}

async function viewLog(view) {
  const data = await api("/admin/api/audit?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "گزارش رویدادها (" + faNum(data.total) + ")"));
  const rows = data.audit.map(a => row([
    fmtTime(a.at),
    a.actor === "admin" ? "مدیر" : a.actor,
    ACTION_FA[a.action] || a.action,
    monoCell(a.detail)
  ]));
  card.appendChild(table(["زمان", "انجام‌دهنده", "رویداد", "جزئیات"], rows));
  view.appendChild(card);
}

async function refreshTwoFABadge() {
  try {
    const st = await api("/admin/api/security");
    document.getElementById("twofa-badge").classList.toggle("hidden", !st.two_factor_enabled);
  } catch (e) { /* نشان فقط نمایشی است */ }
}

function showLogin(step) {
  document.getElementById("login-wrap").classList.remove("hidden");
  document.getElementById("app").classList.add("hidden");
  document.getElementById("login-step-password").classList.toggle("hidden", step !== "password");
  document.getElementById("login-step-2fa").classList.toggle("hidden", step !== "2fa");
  if (step === "2fa") document.getElementById("totp-code").focus();
  else document.getElementById("password").focus();
}

async function showApp() {
  document.getElementById("login-wrap").classList.add("hidden");
  document.getElementById("app").classList.remove("hidden");
  document.getElementById("server-date").textContent =
    new Intl.DateTimeFormat("fa-IR-u-ca-persian", {
      weekday: "long", day: "numeric", month: "long", year: "numeric"
    }).format(new Date());
  await refreshTwoFABadge();
  await render();
}

async function boot() {
  const me = await api("/admin/me");
  if (me.authenticated) {
    csrf = me.csrf_token;
    enrollmentForced = false;
    await showApp();
  } else if (me.two_factor_required) {
    csrf = me.csrf_token;
    showLogin("2fa");
  } else if (me.enrollment_required) {
    csrf = me.csrf_token;
    enrollmentForced = true;
    currentTab = "security";
    await showApp();
  } else {
    showLogin("password");
  }
}

document.getElementById("login-btn").addEventListener("click", async () => {
  const err = document.getElementById("login-err");
  err.textContent = "";
  try {
    const data = await api("/admin/login", {method: "POST",
      body: {password: document.getElementById("password").value}});
    csrf = data.csrf_token;
    document.getElementById("password").value = "";
    if (data.two_factor_required) {
      showLogin("2fa");
    } else if (data.enrollment_required) {
      enrollmentForced = true;
      currentTab = "security";
      await showApp();
    } else {
      await boot();
    }
  } catch (e) { err.textContent = e.message; }
});
document.getElementById("password").addEventListener("keydown", (ev) => {
  if (ev.key === "Enter") document.getElementById("login-btn").click();
});
document.getElementById("login-2fa-btn").addEventListener("click", async () => {
  const err = document.getElementById("login-2fa-err");
  err.textContent = "";
  try {
    const data = await api("/admin/login/2fa", {method: "POST",
      body: {code: document.getElementById("totp-code").value}});
    csrf = data.csrf_token;
    document.getElementById("totp-code").value = "";
    await boot();
  } catch (e) { err.textContent = e.message; }
});
document.getElementById("totp-code").addEventListener("keydown", (ev) => {
  if (ev.key === "Enter") document.getElementById("login-2fa-btn").click();
});
document.getElementById("login-back-btn").addEventListener("click", () => showLogin("password"));
document.getElementById("logout").addEventListener("click", async () => {
  try { await api("/admin/logout", {method: "POST", body: {}}); } catch (e) { /* نمایش ورود */ }
  csrf = "";
  enrollmentForced = false;
  currentTab = "overview";
  showLogin("password");
});
document.querySelectorAll("#tabs button").forEach(b => {
  b.addEventListener("click", () => { currentTab = b.dataset.tab; render(); });
});
boot();
</script>
</body>
</html>
`
