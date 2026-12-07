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
table{width:100%;border-collapse:collapse;font-size:13px;min-width:900px}
th,td{text-align:right;padding:10px 10px;border-bottom:1px solid var(--border);vertical-align:top;word-break:break-word}
th{color:var(--muted);font-weight:700;background:var(--mint2);white-space:nowrap}
td:first-child{min-width:96px}
tr.clickable{cursor:pointer}tr.clickable:hover td{background:var(--mint2)}
.row{display:flex;gap:12px;flex-wrap:wrap;align-items:end}.row>*{flex:1;min-width:150px}.row>.shrink{flex:0 0 auto}
.pill{display:inline-block;padding:1px 10px;border-radius:99px;font-size:11px;font-weight:700;white-space:nowrap}
.pill.active,.pill.trial{background:var(--mint);color:var(--dark)}
.pill.revoked,.pill.disabled,.pill.expired{background:#FEE2E2;color:#991B1B}
.pill.reset,.pill.unknown,.pill.none,.pill.cancelled{background:#E5E7EB;color:#374151}
.pill.pending{background:#FEF3C7;color:#92400E}
.pill.approved{background:#E0F2FE;color:#075985}
.pill.paid{background:var(--mint);color:var(--dark)}
.banner{border:1px solid var(--success);background:var(--mint2);border-radius:var(--radius);padding:16px;margin-bottom:16px}
.banner .code{font-size:20px;font-weight:800;letter-spacing:.04em;direction:ltr;text-align:right}
.kv{display:grid;grid-template-columns:200px 1fr;gap:8px 16px;font-size:14px}
.kv dt{color:var(--muted);font-weight:600}.kv dd{margin:0;word-break:break-word}
.actions{display:flex;gap:6px;flex-wrap:wrap;align-items:center}
.actions button{white-space:nowrap}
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
/* نمای کلی الهام‌گرفته از مراجع: کارت‌های انباشته، نمودارها، فعالیت اخیر */
nav button .ic{display:inline-flex;align-items:center;justify-content:center;width:34px;height:34px;
  border-radius:10px;background:var(--mint2);color:var(--dark);flex:0 0 auto}
nav button.active .ic{background:rgba(255,255,255,.22);color:#fff}
.search-pill{display:flex;align-items:center;gap:8px;background:#fff;border:1px solid var(--border);
  border-radius:99px;padding:4px 8px 4px 16px;min-width:min(340px,80vw)}
.search-pill input{border:none;outline:none;padding:7px 4px;background:transparent}
.search-pill input:focus{outline:none}
.search-pill svg{width:17px;height:17px;stroke:var(--muted);fill:none;stroke-width:2;stroke-linecap:round;flex:0 0 auto}
.hero h1{font-size:32px;letter-spacing:-.01em}
.ov-grid{display:grid;grid-template-columns:repeat(12,1fr);gap:16px}
.ov-grid>*{min-width:0}
.span5{grid-column:span 5}.span7{grid-column:span 7}.span8{grid-column:span 8}.span4{grid-column:span 4}
.stat-grid{display:grid;grid-template-columns:1fr 1fr;gap:16px;height:100%}
.stat-card{background:#fff;border:1px solid var(--border);border-radius:var(--radius-lg);
  padding:18px;box-shadow:0 1px 2px rgba(17,24,39,.04);display:flex;flex-direction:column;gap:2px}
.stat-card .head{display:flex;align-items:center;gap:10px}
.stat-card .ic{display:inline-flex;align-items:center;justify-content:center;width:36px;height:36px;
  border-radius:11px;background:var(--mint);color:var(--dark)}
.stat-card .ic svg{width:19px;height:19px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
.stat-card .l{font-weight:700;font-size:14px}
.stat-card .n{font-size:34px;font-weight:800;line-height:1.25;color:var(--text)}
.stat-card .foot{display:flex;align-items:center;gap:8px;margin-top:auto;padding-top:8px}
.delta{font-size:11px;font-weight:800;border-radius:99px;padding:2px 9px;background:var(--mint);color:var(--dark);white-space:nowrap}
.delta.down{background:#FEE2E2;color:#991B1B}
.delta.flat{background:#E5E7EB;color:#4B5563}
.spark{margin-inline-start:auto}
.stack-wrap{position:relative;padding-top:34px;height:100%}
.stack-card{position:absolute;inset-inline:14px;top:0;height:64px;border-radius:18px}
.stack-card.back2{background:linear-gradient(120deg,#A7F3D0,#DCFCE7);transform:rotate(-3deg);top:0}
.stack-card.back1{background:linear-gradient(120deg,#34D399,#A7F3D0);transform:rotate(1.8deg);top:17px;inset-inline:8px}
.stack-front{position:relative;border-radius:20px;color:#fff;padding:24px;min-height:238px;height:calc(100% - 34px);
  background:linear-gradient(135deg,var(--dark),var(--primary) 62%,#22C55E);
  box-shadow:0 18px 34px rgba(6,78,59,.28);display:flex;flex-direction:column;overflow:hidden}
.stack-front::after{content:"";position:absolute;width:340px;height:340px;border-radius:50%;
  background:radial-gradient(circle,rgba(255,255,255,.28),transparent 65%);inset-inline-end:-110px;top:-150px}
.stack-front .row1{display:flex;align-items:center;gap:10px;position:relative;z-index:1}
.stack-front .mark{font-weight:800;font-size:18px;letter-spacing:.02em}
.stack-front .seeall{margin-inline-start:auto;background:rgba(255,255,255,.18);border-color:transparent;color:#fff}
.stack-front .seeall:hover{background:rgba(255,255,255,.3)}
.stack-front .big{font-size:46px;font-weight:800;line-height:1.2;position:relative;z-index:1}
.stack-front .lbl{opacity:.88;font-size:13px;font-weight:600;position:relative;z-index:1}
.stack-front .mini{display:flex;gap:22px;margin-top:auto;padding-top:18px;position:relative;z-index:1;flex-wrap:wrap}
.stack-front .mini b{font-size:19px;display:block;line-height:1.3}
.stack-front .mini span{opacity:.85;font-size:11px;font-weight:600}
.chart-head{display:flex;align-items:center;gap:12px;flex-wrap:wrap;margin-bottom:8px}
.chart-head h2{margin:0}
.legend{display:flex;gap:16px;flex-wrap:wrap;font-size:12px;color:var(--muted);font-weight:600}
.legend i{display:inline-block;width:10px;height:10px;border-radius:3px;margin-inline-end:6px;vertical-align:-1px}
.donut-wrap{display:flex;align-items:center;gap:20px;flex-wrap:wrap}
.donut-legend{display:flex;flex-direction:column;gap:9px;font-size:13px;font-weight:600}
.quick{display:grid;grid-template-columns:1fr;gap:10px}
.quick button{display:flex;align-items:center;gap:12px;text-align:right;padding:14px 16px;border-radius:14px;font-weight:700}
.quick button .ic{display:inline-flex;align-items:center;justify-content:center;width:38px;height:38px;
  border-radius:11px;background:var(--mint);color:var(--dark);flex:0 0 auto}
.quick button .ic svg{width:19px;height:19px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
.quick button small{display:block;color:var(--muted);font-weight:500;font-size:12px}
.mini-strip{display:flex;gap:8px;flex-wrap:wrap;margin-top:16px}
.mini-strip .badge{background:#fff;border:1px solid var(--border);color:var(--muted)}
.mini-strip .badge b{color:var(--dark)}
.empty{color:var(--muted);text-align:center;padding:26px 10px;font-size:13px}
@media (max-width:1150px){.span5,.span7,.span8,.span4{grid-column:span 12}}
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
      <button data-tab="overview" class="active"><span class="ic"><svg viewBox="0 0 24 24"><path d="M3 10.5 12 3l9 7.5"/><path d="M5 9.5V21h14V9.5"/></svg></span>نمای کلی</button>
      <button data-tab="businesses"><span class="ic"><svg viewBox="0 0 24 24"><rect x="3" y="7" width="18" height="13" rx="2"/><path d="M8 7V5a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/></svg></span>کسب‌وکارها</button>
      <button data-tab="licenses"><span class="ic"><svg viewBox="0 0 24 24"><rect x="3" y="5" width="18" height="14" rx="2"/><path d="M3 10h18"/></svg></span>مجوزها</button>
      <button data-tab="activations"><span class="ic"><svg viewBox="0 0 24 24"><path d="M13 2 4 14h6l-1 8 9-12h-6z"/></svg></span>فعال‌سازی‌ها</button>
      <button data-tab="trial-claims"><span class="ic"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 3"/></svg></span>دوره‌های آزمایشی</button>
      <button data-tab="affiliates"><span class="ic"><svg viewBox="0 0 24 24"><circle cx="9" cy="8" r="3.5"/><path d="M2.5 20c.8-3.2 3.4-5 6.5-5s5.7 1.8 6.5 5"/><path d="M16 5.5a3.5 3.5 0 0 1 0 5.6M18.5 15.4c1.7.7 2.7 2.2 3.1 4.6"/></svg></span>همکاران فروش</button>
      <button data-tab="notifications"><span class="ic"><svg viewBox="0 0 24 24"><path d="M18 8a6 6 0 1 0-12 0c0 7-3 8-3 8h18s-3-1-3-8"/><path d="M10 21a2 2 0 0 0 4 0"/></svg></span>اعلان‌ها</button>
      <button data-tab="security"><span class="ic"><svg viewBox="0 0 24 24"><path d="M12 3l8 3v6c0 4.5-3.5 7.5-8 9-4.5-1.5-8-4.5-8-9V6z"/><path d="m9 12 2 2 4-4"/></svg></span>تنظیمات امنیت</button>
      <button data-tab="audit"><span class="ic"><svg viewBox="0 0 24 24"><path d="M6 2h9l5 5v15H6z"/><path d="M14 2v6h6M9 13h6M9 17h6"/></svg></span>گزارش رویدادها</button>
    </nav>
    <div class="spacer"></div>
    <div class="foot">
      <span id="twofa-badge" class="badge hidden">ورود دومرحله‌ای فعال است</span>
      <button id="logout">خروج از حساب</button>
    </div>
  </aside>
  <main>
    <div class="topbar" id="topbar">
      <div>
        <h1 id="page-title">داشبورد مدیریت</h1>
        <div class="sub" id="page-sub">وضعیت مجوزها، کسب‌وکارها و دوره‌های آزمایشی هلیوم در یک نگاه</div>
      </div>
      <div class="spacer"></div>
      <div class="search-pill">
        <svg viewBox="0 0 24 24"><circle cx="11" cy="11" r="7"/><path d="m20 20-3.5-3.5"/></svg>
        <input id="global-search" placeholder="جستجو در کسب‌وکارها…">
      </div>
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
let bizQuery = "";

const TAB_TITLES = {
  "overview": ["داشبورد مدیریت", "وضعیت مجوزها، کسب‌وکارها و دوره‌های آزمایشی هلیوم در یک نگاه"],
  "businesses": ["کسب‌وکارها", "کسب‌وکارهای ثبت‌شده و آخرین مراجعه آن‌ها"],
  "licenses": ["مجوزها", "ساخت، تمدید، غیرفعال‌سازی و لغو کدهای مجوز"],
  "activations": ["فعال‌سازی‌ها", "دستگاه‌های فعال‌شده با هر مجوز"],
  "trial-claims": ["دوره‌های آزمایشی", "درخواست‌های دوره آزمایشی چهارده‌روزه در سمت سرور"],
  "affiliates": ["همکاران فروش", "ثبت همکار، نرخ کمیسیون، کد معرف و دفتر کمیسیون‌ها"],
  "notifications": ["اعلان‌ها", "ارسال پیام به همه مشتریان یا یک کسب‌وکار مشخص"],
  "security": ["تنظیمات امنیت", "ورود دومرحله‌ای با برنامه احراز هویت و کدهای بازیابی"],
  "audit": ["گزارش رویدادها", "رویدادهای مدیریتی و امنیتی ثبت‌شده"]
};
const STATUS_FA = {
  active: "فعال", trial: "آزمایشی", revoked: "لغوشده", disabled: "غیرفعال",
  expired: "منقضی‌شده", reset: "بازنشانی‌شده", unknown: "نامشخص", none: "بدون مجوز",
  pending: "در انتظار", approved: "تأییدشده", paid: "پرداخت‌شده", cancelled: "لغوشده"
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
  "notification.deactivate": "غیرفعال‌سازی اعلان",
  "affiliate.create": "ثبت همکار فروش", "affiliate.update": "ویرایش همکار فروش",
  "affiliate.delete": "حذف همکار فروش",
  "affiliate.reset_password": "بازنشانی رمز همکار فروش",
  "affiliate.login": "ورود همکار فروش",
  "affiliate.login_failed": "تلاش ناموفق ورود همکار",
  "affiliate.change_password": "تغییر رمز همکار فروش",
  "commission.create": "ثبت کمیسیون", "commission.approve": "تأیید کمیسیون",
  "commission.paid": "پرداخت کمیسیون", "commission.cancel": "لغو کمیسیون",
  "business.affiliate": "تغییر همکار کسب‌وکار"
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
  csrf_failed: "درخواست رد شد؛ صفحه را تازه‌سازی کنید.",
  username_taken: "این نام کاربری قبلاً ثبت شده است.",
  referral_code_taken: "این کد معرف قبلاً ثبت شده است.",
  has_records: "این همکار سابقه کمیسیون یا کسب‌وکار دارد؛ به‌جای حذف، او را غیرفعال کنید.",
  duration_limit: "مدت اعتبار از سقف تعیین‌شده بیشتر است.",
  plan_not_allowed: "این طرح برای همکار مجاز نیست.",
  price_below_minimum: "قیمت فروش از حداقل تعیین‌شده کمتر است.",
  monthly_cap_reached: "سقف ساخت مجوز این ماه تمام شده است."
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
function faMoney(n) { return faNum(n) + " تومان"; }
function rateFa(bps) {
  const v = (Number(bps || 0) / 100);
  return v.toLocaleString("fa-IR", {maximumFractionDigits: 2}) + "٪";
}
function parsePercentBps(text) {
  const norm = String(text || "").replace(/[۰-۹]/g, d => "۰۱۲۳۴۵۶۷۸۹".indexOf(d))
    .replace(/[٠-٩]/g, d => "٠١٢٣٤٥٦٧٨٩".indexOf(d)).replace(",", ".").replace("٪", "").trim();
  const v = parseFloat(norm);
  if (!isFinite(v) || v < 0 || v > 100) return null;
  return Math.round(v * 100);
}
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
  document.getElementById("topbar").classList.toggle("hero", currentTab === "overview");
  try {
    if (currentTab === "overview") await viewHome(view);
    else if (currentTab === "businesses") await viewBiz(view, bizQuery);
    else if (currentTab === "licenses") await viewLics(view);
    else if (currentTab === "activations") await viewActs(view);
    else if (currentTab === "trial-claims") await viewTrials(view);
    else if (currentTab === "affiliates") await viewAffiliates(view);
    else if (currentTab === "notifications") await viewNotifs(view);
    else if (currentTab === "security") await viewSec(view);
    else if (currentTab === "audit") await viewLog(view);
  } catch (e) { showErr(e.message); }
}

const SVGNS = "http" + "://www.w3.org/2000/svg"; // فضای نام SVG، نه نشانی خارجی
function svgEl(tag, attrs) {
  const n = document.createElementNS(SVGNS, tag);
  Object.keys(attrs || {}).forEach(k => n.setAttribute(k, attrs[k]));
  return n;
}
function iconTile(shapes) {
  const span = el("span", null, "ic");
  const svg = svgEl("svg", {viewBox: "0 0 24 24"});
  shapes.forEach(sh => svg.appendChild(svgEl(sh[0], sh[1])));
  span.appendChild(svg);
  return span;
}
const ICONS = {
  biz: [["rect", {x:3,y:7,width:18,height:13,rx:2}], ["path", {d:"M8 7V5a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"}]],
  lic: [["rect", {x:3,y:5,width:18,height:14,rx:2}], ["path", {d:"M3 10h18"}]],
  trial: [["circle", {cx:12,cy:12,r:9}], ["path", {d:"M12 7v5l3 3"}]],
  act: [["path", {d:"M13 2 4 14h6l-1 8 9-12h-6z"}]],
  bell: [["path", {d:"M18 8a6 6 0 1 0-12 0c0 7-3 8-3 8h18s-3-1-3-8"}], ["path", {d:"M10 21a2 2 0 0 0 4 0"}]],
  plus: [["path", {d:"M12 5v14M5 12h14"}]]
};
function goTab(tab) { currentTab = tab; render(); }
function seriesVals(series, key, days) {
  return (series || []).slice(-days).map(d => d[key] || 0);
}
function deltaChip(series, key) {
  const vals = seriesVals(series, key, 60);
  const last = vals.slice(-30).reduce((a, b) => a + b, 0);
  const prev = vals.slice(0, Math.max(0, vals.length - 30)).reduce((a, b) => a + b, 0);
  if (prev === 0 && last === 0) return el("span", "بدون رویداد در ۳۰ روز گذشته", "delta flat");
  if (prev === 0) return el("span", "تازه در ۳۰ روز گذشته", "delta");
  const pct = Math.round((last - prev) * 100 / prev);
  const chip = el("span", (pct >= 0 ? "↗ " : "↘ ") + faNum(Math.abs(pct)) + "٪ در ۳۰ روز",
    "delta" + (pct < 0 ? " down" : pct === 0 ? " flat" : ""));
  return chip;
}
function sparkline(values) {
  const w = 104, h = 34, max = Math.max.apply(null, values.concat([1]));
  const pts = values.map((v, i) => [
    (i * (w - 4) / Math.max(1, values.length - 1) + 2).toFixed(1),
    (h - 3 - v * (h - 8) / max).toFixed(1)
  ]);
  const svg = svgEl("svg", {width: w, height: h, "class": "spark", "aria-hidden": "true"});
  const area = pts.map(p => p.join(",")).join(" ") + " " + (w - 2) + "," + h + " 2," + h;
  svg.appendChild(svgEl("polygon", {points: area, fill: "#DCFCE7"}));
  svg.appendChild(svgEl("polyline", {
    points: pts.map(p => p.join(",")).join(" "),
    fill: "none", stroke: "#16A34A", "stroke-width": "2",
    "stroke-linecap": "round", "stroke-linejoin": "round"
  }));
  const last = pts[pts.length - 1];
  if (last) svg.appendChild(svgEl("circle", {cx: last[0], cy: last[1], r: "3", fill: "#064E3B"}));
  return svg;
}
function statCard(label, value, icon, series, key) {
  const c = el("div", null, "stat-card");
  const head = el("div", null, "head");
  head.appendChild(iconTile(icon));
  head.appendChild(el("span", label, "l"));
  c.appendChild(head);
  c.appendChild(el("div", faNum(value), "n"));
  const foot = el("div", null, "foot");
  foot.appendChild(deltaChip(series, key));
  foot.appendChild(sparkline(seriesVals(series, key, 14)));
  c.appendChild(foot);
  return c;
}
const JALALI_MONTHS = ["فروردین","اردیبهشت","خرداد","تیر","مرداد","شهریور",
  "مهر","آبان","آذر","دی","بهمن","اسفند"];
function monthlyBuckets(series) {
  const fmt = new Intl.DateTimeFormat("en-u-ca-persian", {year: "numeric", month: "numeric"});
  const map = {};
  (series || []).forEach(d => {
    const parts = fmt.formatToParts(new Date(d.day * 1000));
    let y = 0, m = 0;
    parts.forEach(p => {
      if (p.type === "year") y = parseInt(p.value, 10);
      if (p.type === "month") m = parseInt(p.value, 10);
    });
    const k = y * 12 + (m - 1);
    if (!map[k]) map[k] = {activations: 0, businesses: 0};
    map[k].activations += d.activations || 0;
    map[k].businesses += d.businesses || 0;
  });
  const nowParts = fmt.formatToParts(new Date());
  let cy = 0, cm = 0;
  nowParts.forEach(p => {
    if (p.type === "year") cy = parseInt(p.value, 10);
    if (p.type === "month") cm = parseInt(p.value, 10);
  });
  const cur = cy * 12 + (cm - 1);
  const out = [];
  for (let k = cur - 11; k <= cur; k++) {
    const b = map[k] || {activations: 0, businesses: 0};
    out.push({label: JALALI_MONTHS[((k % 12) + 12) % 12],
      activations: b.activations, businesses: b.businesses, current: k === cur});
  }
  return out;
}
function monthlyChart(series) {
  const months = monthlyBuckets(series);
  const total = months.reduce((a, m) => a + m.activations + m.businesses, 0);
  if (!total) return el("div", "هنوز فعال‌سازی یا ثبت کسب‌وکاری در دوازده ماه گذشته ثبت نشده است.", "empty");
  const w = 720, h = 250, base = 214, top = 34;
  const max = Math.max.apply(null, months.map(m => Math.max(m.activations, m.businesses)).concat([1]));
  const step = w / months.length, bw = Math.min(34, step * 0.52);
  const svg = svgEl("svg", {viewBox: "0 0 " + w + " " + h, width: "100%", role: "img"});
  [0.25, 0.5, 0.75, 1].forEach(f => {
    const y = base - f * (base - top);
    svg.appendChild(svgEl("line", {x1: 0, x2: w, y1: y, y2: y, stroke: "#E5E7EB", "stroke-width": 1}));
  });
  const linePts = [];
  months.forEach((m, i) => {
    // RTL: newest month at the right edge, oldest at the left.
    const cx = w - step * (i + 0.5);
    const bh = Math.max(m.activations ? 4 : 0, m.activations * (base - top) / max);
    svg.appendChild(svgEl("rect", {
      x: (cx - bw / 2).toFixed(1), y: (base - bh).toFixed(1),
      width: bw, height: bh, rx: 7,
      fill: m.current ? "#16A34A" : "#BBF7D0"
    }));
    if (m.current && m.activations) {
      const t = svgEl("text", {x: cx, y: base - bh - 10, "text-anchor": "middle",
        "font-size": "13", "font-weight": "800", fill: "#064E3B"});
      t.textContent = faNum(m.activations);
      svg.appendChild(t);
    }
    const ly = base - Math.max(m.businesses ? 3 : 0, m.businesses * (base - top) / max);
    linePts.push(cx.toFixed(1) + "," + ly.toFixed(1));
    const lbl = svgEl("text", {x: cx, y: base + 22, "text-anchor": "middle",
      "font-size": "11.5", fill: m.current ? "#064E3B" : "#6B7280",
      "font-weight": m.current ? "800" : "500"});
    lbl.textContent = m.label;
    svg.appendChild(lbl);
  });
  svg.appendChild(svgEl("polyline", {points: linePts.join(" "), fill: "none",
    stroke: "#064E3B", "stroke-width": "2.2", "stroke-linecap": "round", "stroke-linejoin": "round"}));
  linePts.forEach(p => {
    const xy = p.split(",");
    svg.appendChild(svgEl("circle", {cx: xy[0], cy: xy[1], r: "3.2",
      fill: "#fff", stroke: "#064E3B", "stroke-width": "2"}));
  });
  return svg;
}
function donutCard(s) {
  const segs = [
    ["مجوز فعال پولی", s.licenses_active_paid || 0, "#16A34A"],
    ["دوره آزمایشی فعال", s.trial_claims_active || 0, "#4ADE80"],
    ["لغوشده", s.licenses_revoked || 0, "#EF4444"],
    ["غیرفعال", s.licenses_disabled || 0, "#F59E0B"]
  ];
  const total = segs.reduce((a, x) => a + x[1], 0);
  const wrap = el("div", null, "donut-wrap");
  if (!total) {
    wrap.appendChild(el("div", "هنوز مجوزی ثبت نشده است.", "empty"));
    return wrap;
  }
  const r = 62, c = 2 * Math.PI * r;
  const svg = svgEl("svg", {width: 168, height: 168, viewBox: "0 0 168 168", role: "img"});
  svg.appendChild(svgEl("circle", {cx: 84, cy: 84, r: r, fill: "none",
    stroke: "#E5E7EB", "stroke-width": 20}));
  let offset = 0;
  segs.forEach(seg => {
    if (!seg[1]) return;
    const frac = seg[1] / total;
    svg.appendChild(svgEl("circle", {cx: 84, cy: 84, r: r, fill: "none",
      stroke: seg[2], "stroke-width": 20,
      "stroke-dasharray": (frac * c).toFixed(1) + " " + c.toFixed(1),
      "stroke-dashoffset": (-offset * c).toFixed(1),
      transform: "rotate(-90 84 84)"}));
    offset += frac;
  });
  const center = svgEl("text", {x: 84, y: 82, "text-anchor": "middle",
    "font-size": "30", "font-weight": "800", fill: "#111827"});
  center.textContent = faNum(s.licenses);
  svg.appendChild(center);
  const centerSub = svgEl("text", {x: 84, y: 106, "text-anchor": "middle",
    "font-size": "11.5", fill: "#6B7280"});
  centerSub.textContent = "همه مجوزها";
  svg.appendChild(centerSub);
  wrap.appendChild(svg);
  const legend = el("div", null, "donut-legend");
  segs.forEach(seg => {
    const item = el("div");
    const dot = el("i");
    dot.style.cssText = "display:inline-block;width:10px;height:10px;border-radius:3px;" +
      "margin-inline-end:7px;background:" + seg[2];
    item.appendChild(dot);
    item.appendChild(el("span",
      seg[0] + " (" + faNum(Math.round(seg[1] * 100 / total)) + "٪) · " + faNum(seg[1])));
    legend.appendChild(item);
  });
  wrap.appendChild(legend);
  return wrap;
}
function chartCard(title, legendItems, body) {
  const card = el("div", null, "card");
  card.style.marginBottom = "0";
  card.style.height = "100%";
  const head = el("div", null, "chart-head");
  head.appendChild(el("h2", title));
  const legend = el("div", null, "legend");
  legendItems.forEach(item => {
    const span = el("span");
    const dot = el("i"); dot.style.background = item[1];
    span.appendChild(dot);
    span.appendChild(el("span", item[0]));
    legend.appendChild(span);
  });
  head.appendChild(legend);
  card.appendChild(head);
  card.appendChild(body);
  return card;
}

async function viewHome(view) {
  const s = await api("/admin/api/stats");
  const series = s.series_daily || [];

  const row1 = el("div", null, "ov-grid");
  const stackCell = el("div", null, "span5");
  const stackWrap = el("div", null, "stack-wrap");
  stackWrap.appendChild(el("div", null, "stack-card back2"));
  stackWrap.appendChild(el("div", null, "stack-card back1"));
  const front = el("div", null, "stack-front");
  const r1 = el("div", null, "row1");
  r1.appendChild(el("span", "هلیوم", "mark"));
  r1.appendChild(actionBtn("مشاهده همه", "seeall", async () => goTab("licenses")));
  front.appendChild(r1);
  front.appendChild(el("div", "مجوزهای فعال", "lbl"));
  front.appendChild(el("div", faNum(s.licenses_active), "big"));
  const mini = el("div", null, "mini");
  [["کسب‌وکارها", s.businesses], ["دوره‌های آزمایشی فعال", s.trial_claims_active],
   ["فعال‌سازی‌ها", s.activations], ["اعلان‌های فعال", s.notifications_active]
  ].forEach(pair => {
    const d = el("div");
    d.appendChild(el("b", faNum(pair[1])));
    d.appendChild(el("span", pair[0]));
    mini.appendChild(d);
  });
  front.appendChild(mini);
  stackWrap.appendChild(front);
  stackCell.appendChild(stackWrap);
  row1.appendChild(stackCell);

  const statsCell = el("div", null, "span7");
  const stats = el("div", null, "stat-grid");
  stats.appendChild(statCard("کسب‌وکارها", s.businesses, ICONS.biz, series, "businesses"));
  stats.appendChild(statCard("مجوزهای فعال", s.licenses_active, ICONS.lic, series, "licenses"));
  stats.appendChild(statCard("دوره‌های آزمایشی فعال", s.trial_claims_active, ICONS.trial, series, "trials"));
  stats.appendChild(statCard("فعال‌سازی‌ها", s.activations, ICONS.act, series, "activations"));
  statsCell.appendChild(stats);
  row1.appendChild(statsCell);
  view.appendChild(row1);

  const strip = el("div", null, "mini-strip");
  [["مراجعه در ۲۴ ساعت گذشته", s.businesses_seen_24h],
   ["مراجعه در ۷ روز گذشته", s.businesses_seen_7d],
   ["همه مجوزها", s.licenses], ["درخواست‌های آزمایشی", s.trial_claims],
   ["مجوزهای لغوشده", s.licenses_revoked], ["مجوزهای غیرفعال", s.licenses_disabled]
  ].forEach(pair => {
    const b = el("span", null, "badge");
    b.appendChild(el("span", pair[0] + " "));
    b.appendChild(el("b", faNum(pair[1])));
    strip.appendChild(b);
  });
  view.appendChild(strip);

  const row2 = el("div", null, "ov-grid");
  row2.style.marginTop = "16px";
  const chartCell = el("div", null, "span8");
  chartCell.appendChild(chartCard("روند ماهانه فعال‌سازی و ثبت کسب‌وکار",
    [["فعال‌سازی", "#16A34A"], ["ثبت کسب‌وکار", "#064E3B"]], monthlyChart(series)));
  row2.appendChild(chartCell);
  const donutCell = el("div", null, "span4");
  donutCell.appendChild(chartCard("سهم وضعیت مجوزها", [], donutCard(s)));
  row2.appendChild(donutCell);
  view.appendChild(row2);

  const row3 = el("div", null, "ov-grid");
  row3.style.marginTop = "16px";
  const actCell = el("div", null, "span8");
  const actCard = el("div", null, "card");
  actCard.style.marginBottom = "0";
  actCard.style.height = "100%";
  const actHead = el("div", null, "chart-head");
  actHead.appendChild(el("h2", "فعالیت‌های اخیر"));
  actHead.appendChild(actionBtn("گزارش کامل", "", async () => goTab("audit")));
  actCard.appendChild(actHead);
  const recent = s.recent_activity || [];
  if (!recent.length) {
    actCard.appendChild(el("div", "هنوز رویدادی ثبت نشده است.", "empty"));
  } else {
    actCard.appendChild(table(["رویداد", "جزئیات", "زمان"], recent.map(e => row([
      el("span", ACTION_FA[e.action] || "رویداد", "pill active"),
      monoCell(short(e.detail, 42)), fmtTime(e.at)
    ]))));
  }
  actCell.appendChild(actCard);
  row3.appendChild(actCell);

  const quickCell = el("div", null, "span4");
  const quickCard = el("div", null, "card");
  quickCard.style.marginBottom = "0";
  quickCard.style.height = "100%";
  quickCard.appendChild(el("h2", "دسترسی سریع"));
  const quick = el("div", null, "quick");
  [["ساخت مجوز", "صدور کد مجوز تازه برای مشتری", ICONS.plus, "licenses"],
   ["ارسال اعلان", "پیام همگانی یا هدفمند به مشتریان", ICONS.bell, "notifications"],
   ["مشاهده کسب‌وکارها", "کسب‌وکارهای ثبت‌شده و آخرین مراجعه", ICONS.biz, "businesses"]
  ].forEach(q => {
    const b = el("button");
    b.appendChild(iconTile(q[2]));
    const txt = el("span", q[0]);
    txt.appendChild(el("small", q[1]));
    b.appendChild(txt);
    b.addEventListener("click", () => goTab(q[3]));
    quick.appendChild(b);
  });
  quickCard.appendChild(quick);
  const dl = el("dl", null, "kv");
  dl.style.marginTop = "16px";
  dl.style.gridTemplateColumns = "104px 1fr";
  dl.appendChild(el("dt", "زمان سرور"));
  dl.appendChild(el("dd", fmtTime(s.server_time)));
  dl.appendChild(el("dt", "کلید عمومی سرور"));
  const dd = el("dd"); dd.appendChild(monoCell(short(s.public_key, 16))); dl.appendChild(dd);
  quickCard.appendChild(dl);
  quickCell.appendChild(quickCard);
  row3.appendChild(quickCell);
  view.appendChild(row3);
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
  const affRow = el("div", null, "row");
  const affSel2 = el("select");
  const none2 = el("option", "بدون همکار"); none2.value = "";
  affSel2.appendChild(none2);
  try {
    const affs = await api("/admin/api/affiliates");
    affs.affiliates.forEach(a => {
      const o = el("option", a.name + " (" + a.referral_code + ")");
      o.value = a.id; affSel2.appendChild(o);
    });
  } catch (e) { /* بدون فهرست */ }
  affSel2.value = b.affiliate_id || "";
  affRow.appendChild(field("همکار فروش این کسب‌وکار", affSel2));
  const affBtnWrap = el("div", null, "shrink");
  affBtnWrap.appendChild(actionBtn("ثبت همکار", "primary", async () => {
    await api("/admin/api/businesses/" + b.id + "/affiliate",
      {method: "POST", body: {affiliate_id: affSel2.value}});
    await viewBizDetail(view, b.id);
  }));
  affRow.appendChild(affBtnWrap);
  card.appendChild(affRow);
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
  const price = el("input"); price.type = "number"; price.min = "0";
  price.placeholder = "قیمت فروش (تومان)";
  const affSel = el("select");
  const noneOpt = el("option", "بدون همکار"); noneOpt.value = "";
  affSel.appendChild(noneOpt);
  let affiliateList = [];
  try {
    const affs = await api("/admin/api/affiliates");
    affiliateList = affs.affiliates || [];
    affiliateList.forEach(a => {
      const o = el("option", a.name + " (" + a.referral_code + ")");
      o.value = a.id; affSel.appendChild(o);
    });
  } catch (e) { /* فهرست همکاران در دسترس نیست */ }
  r.appendChild(field("طرح", plan));
  r.appendChild(field("مدت اعتبار (روز)", days));
  r.appendChild(field("بیشترین تعداد فعال‌سازی", max));
  r.appendChild(field("یادداشت", note));
  r.appendChild(field("قیمت فروش (تومان)", price));
  r.appendChild(field("همکار فروش", affSel));
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("ساخت کد مجوز", "primary", async () => {
    const data = await api("/admin/api/licenses", {method: "POST", body: {
      plan: plan.value, duration_days: parseInt(days.value, 10) || 365,
      max_activations: parseInt(max.value, 10) || 1, note: note.value,
      affiliate_id: affSel.value, price_minor: parseInt(price.value, 10) || 0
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
  const filterCard = el("div", null, "card");
  const filterRow = el("div", null, "row");
  const filterSel = el("select"); filterSel.id = "license-filter";
  [["", "همه مجوزها"], ["creator:admin", "فقط ساخته مدیر"],
   ["creator:affiliate", "ساخته همکاران فروش"]].forEach(pair => {
    const o = el("option", pair[1]); o.value = pair[0];
    filterSel.appendChild(o);
  });
  affiliateList.forEach(a => {
    const o = el("option", "همکار: " + a.name);
    o.value = "aff:" + a.id; filterSel.appendChild(o);
  });
  filterSel.addEventListener("change", async () => {
    try { await refreshLicenseTable(view); } catch (e) { showErr(e.message); }
  });
  filterRow.appendChild(field("پالایه بر اساس سازنده / همکار", filterSel));
  filterCard.appendChild(filterRow);
  view.appendChild(filterCard);
  const holder = el("div"); holder.id = "license-table";
  view.appendChild(holder);
  await refreshLicenseTable(view);
}

async function refreshLicenseTable(view) {
  const holder = view.querySelector("#license-table");
  if (!holder) return;
  holder.textContent = "";
  let query = "/admin/api/licenses?limit=200";
  const filterSel = view.querySelector("#license-filter");
  const fv = filterSel ? filterSel.value : "";
  if (fv.indexOf("creator:") === 0) {
    query += "&creator=" + encodeURIComponent(fv.slice(8));
  } else if (fv.indexOf("aff:") === 0) {
    query += "&affiliate_id=" + encodeURIComponent(fv.slice(4));
  }
  const data = await api(query);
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
      monoCell(l.id), l.plan === "trial" ? "آزمایشی" : l.plan, KIND_FA[l.kind] || l.kind,
      l.creator_name || "مدیر", pill(l.status),
      monoCell(l.code_hint ? "…" + l.code_hint : "—"),
      faNum(l.activations_count) + " از " + faNum(l.max_activations),
      faNum(l.duration_days) + " روز",
      l.price_minor ? faMoney(l.price_minor) : "—",
      l.latest_expires_at ? fmtTime(l.latest_expires_at) : "هنوز فعال نشده است",
      l.note, actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["شناسه", "طرح", "نوع", "سازنده", "وضعیت", "کد", "فعال‌سازی‌ها", "مدت", "قیمت", "پایان اعتبار", "یادداشت", "عملیات"], rows));
  holder.appendChild(card);
}

async function viewAffiliates(view) {
  const form = el("div", null, "card");
  form.appendChild(el("h2", "ثبت همکار فروش"));
  form.appendChild(el("p",
    "پس از ثبت، نام کاربری و رمز عبور ساخته‌شده فقط یک بار نمایش داده می‌شود تا برای همکار بفرستید؛ رمز در سرور فقط به‌صورت هش ذخیره می‌شود.",
    "muted"));
  const r = el("div", null, "row");
  const name = el("input"); name.placeholder = "نام همکار";
  const username = el("input"); username.placeholder = "نام کاربری"; username.dir = "ltr";
  const email = el("input"); email.placeholder = "ایمیل (اختیاری)"; email.dir = "ltr";
  const phone = el("input"); phone.placeholder = "تلفن (اختیاری)"; phone.dir = "ltr";
  const rate = el("input"); rate.placeholder = "مثلاً ۱۰ یا ۱۲٫۵"; rate.dir = "ltr";
  const code = el("input"); code.placeholder = "خالی = ساخت خودکار"; code.dir = "ltr";
  r.appendChild(field("نام همکار", name));
  r.appendChild(field("نام کاربری", username));
  r.appendChild(field("ایمیل", email));
  r.appendChild(field("تلفن", phone));
  r.appendChild(field("نرخ کمیسیون (درصد)", rate));
  r.appendChild(field("کد معرف", code));
  form.appendChild(r);
  form.appendChild(el("p",
    "همکار می‌تواند در داشبورد خود برای مشتریانش مجوز بسازد. محدودیت‌های زیر اختیاری‌اند؛ صفر یا خالی یعنی بدون محدودیت.",
    "muted"));
  const r2 = el("div", null, "row");
  const maxDays = el("input"); maxDays.type = "number"; maxDays.min = "0";
  maxDays.placeholder = "۰ = نامحدود";
  const plans = el("input"); plans.placeholder = "خالی = همه طرح‌ها"; plans.dir = "ltr";
  const minPrice = el("input"); minPrice.type = "number"; minPrice.min = "0";
  minPrice.placeholder = "۰ = بدون حداقل";
  const monthlyCap = el("input"); monthlyCap.type = "number"; monthlyCap.min = "0";
  monthlyCap.placeholder = "۰ = نامحدود";
  r2.appendChild(field("بیشترین مدت مجوز همکار (روز)", maxDays));
  r2.appendChild(field("طرح‌های مجاز (با ویرگول)", plans));
  r2.appendChild(field("حداقل قیمت فروش (تومان)", minPrice));
  r2.appendChild(field("سقف ساخت مجوز در ماه", monthlyCap));
  form.appendChild(r2);
  const activeWrap = el("div");
  const active = el("input"); active.type = "checkbox"; active.checked = true;
  active.style.width = "auto";
  const activeLbl = el("label", "همکار فعال است");
  activeLbl.appendChild(active);
  activeWrap.appendChild(activeLbl);
  form.appendChild(activeWrap);
  let editingId = "";
  const onEdit = (a) => {
    editingId = a.id;
    name.value = a.name; username.value = a.username; username.disabled = true;
    email.value = a.email || ""; phone.value = a.phone || "";
    rate.value = String(a.commission_bps / 100);
    code.value = a.referral_code; active.checked = a.active;
    maxDays.value = a.max_duration_days || "";
    plans.value = (a.allowed_plans || []).join(", ");
    minPrice.value = a.min_price_minor || "";
    monthlyCap.value = a.monthly_license_cap || "";
    submitBtn.textContent = "ذخیره ویرایش همکار";
    window.scrollTo(0, 0);
  };
  const submitBtn = actionBtn("ثبت همکار و ساخت رمز عبور", "primary", async () => {
    const bps = parsePercentBps(rate.value);
    if (bps === null) { showErr("نرخ کمیسیون باید عددی بین ۰ تا ۱۰۰ درصد باشد."); return; }
    const body = {name: name.value, username: username.value, email: email.value,
      phone: phone.value, commission_bps: bps, referral_code: code.value,
      active: active.checked,
      max_duration_days: parseInt(maxDays.value, 10) || 0,
      allowed_plans: plans.value.split(",").map(s => s.trim()).filter(s => s),
      min_price_minor: parseInt(minPrice.value, 10) || 0,
      monthly_license_cap: parseInt(monthlyCap.value, 10) || 0};
    if (editingId) {
      await api("/admin/api/affiliates/" + editingId + "/update",
        {method: "POST", body});
      editingId = ""; username.disabled = false;
      submitBtn.textContent = "ثبت همکار و ساخت رمز عبور";
      await render();
      return;
    }
    const data = await api("/admin/api/affiliates", {method: "POST", body});
    showCredentials(form, data.username, data.password_once,
      data.affiliate.referral_code);
    await refreshAffiliateTables(view, onEdit);
  });
  form.appendChild(submitBtn);
  view.appendChild(form);
  const holder = el("div"); holder.id = "affiliate-tables";
  view.appendChild(holder);
  await refreshAffiliateTables(view, onEdit);
}

function showCredentials(form, username, password, referralCode) {
  const banner = el("div", null, "banner");
  banner.appendChild(el("div",
    "مشخصات ورود همکار فقط همین یک بار نمایش داده می‌شود؛ آن را برای همکار بفرستید. نشانی داشبورد همکار: /affiliate",
    "muted"));
  banner.appendChild(el("div", "نام کاربری: " + username, "code mono"));
  banner.appendChild(el("div", "رمز عبور: " + password, "code mono"));
  if (referralCode) {
    banner.appendChild(el("div", "کد معرف: " + referralCode, "code mono"));
  }
  banner.appendChild(actionBtn("کپی مشخصات ورود", "", async () => {
    if (navigator.clipboard) {
      await navigator.clipboard.writeText(
        "نام کاربری: " + username + "\nرمز عبور: " + password +
        (referralCode ? "\nکد معرف: " + referralCode : ""));
    }
  }));
  form.insertBefore(banner, form.children[2]);
}

async function refreshAffiliateTables(view, onEdit) {
  const holder = view.querySelector("#affiliate-tables");
  if (!holder) return;
  holder.textContent = "";
  const data = await api("/admin/api/affiliates");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "همکاران فروش (" + faNum(data.total) + ")"));
  if (!data.affiliates.length) {
    card.appendChild(el("div", "هنوز همکاری ثبت نشده است.", "empty"));
  } else {
    const rows = data.affiliates.map(a => {
      const acts = [];
      if (onEdit) acts.push(actionBtn("ویرایش", "", async () => onEdit(a)));
      acts.push(actionBtn("بازنشانی رمز", "", async () => {
        if (!confirm("رمز همکار " + a.name + " بازنشانی شود؟ نشست‌های او بسته می‌شود.")) return;
        const res = await api("/admin/api/affiliates/" + a.id + "/reset-password",
          {method: "POST", body: {}});
        const form = view.querySelector(".card");
        showCredentials(form, res.username, res.password_once, a.referral_code);
        window.scrollTo(0, 0);
      }));
      acts.push(actionBtn(a.active ? "غیرفعال‌سازی" : "فعال‌سازی", "", async () => {
        await api("/admin/api/affiliates/" + a.id + "/update", {method: "POST", body: {
          name: a.name, email: a.email || "", phone: a.phone || "",
          commission_bps: a.commission_bps, referral_code: a.referral_code,
          active: !a.active,
          max_duration_days: a.max_duration_days || 0,
          allowed_plans: a.allowed_plans || [],
          min_price_minor: a.min_price_minor || 0,
          monthly_license_cap: a.monthly_license_cap || 0}});
        await render();
      }));
      acts.push(actionBtn("حذف", "danger", async () => {
        if (!confirm("همکار " + a.name + " حذف شود؟")) return;
        await api("/admin/api/affiliates/" + a.id + "/delete",
          {method: "POST", body: {}});
        await render();
      }));
      const limitParts = [];
      if (a.max_duration_days) limitParts.push("مدت ≤ " + faNum(a.max_duration_days) + " روز");
      if (a.allowed_plans && a.allowed_plans.length) {
        limitParts.push("طرح: " + a.allowed_plans.join("، "));
      }
      if (a.min_price_minor) limitParts.push("حداقل قیمت " + faMoney(a.min_price_minor));
      if (a.monthly_license_cap) {
        limitParts.push("سقف ماهانه " + faNum(a.monthly_license_cap));
      }
      return row([
        a.name, monoCell(a.username), monoCell(a.referral_code), rateFa(a.commission_bps),
        limitParts.length ? limitParts.join("؛ ") : "بدون محدودیت",
        a.active ? pill("active") : pill("disabled"),
        faNum(a.totals.businesses), faNum(a.totals.active_licenses),
        faMoney(a.totals.earned_minor),
        faMoney(a.totals.pending_minor + a.totals.approved_minor),
        faMoney(a.totals.paid_minor), actionsCell(acts)
      ]);
    });
    card.appendChild(table(
      ["نام", "نام کاربری", "کد معرف", "نرخ کمیسیون", "محدودیت ساخت مجوز", "وضعیت", "کسب‌وکارها",
       "مجوزهای فعال", "کسب‌شده", "در انتظار پرداخت", "پرداخت‌شده", "عملیات"], rows));
  }
  holder.appendChild(card);

  const comms = await api("/admin/api/commissions");
  const ccard = el("div", null, "card");
  ccard.appendChild(el("h2", "دفتر کمیسیون‌ها (" + faNum(comms.total) + ")"));
  if (!comms.commissions.length) {
    ccard.appendChild(el("div",
      "هنوز کمیسیونی ثبت نشده است؛ با فعال‌سازی مجوز پولیِ دارای قیمت و همکار، کمیسیون ساخته می‌شود.",
      "empty"));
  } else {
    const rows = comms.commissions.map(c => {
      const acts = [];
      if (c.status === "pending") {
        acts.push(actionBtn("تأیید", "primary", async () => {
          await api("/admin/api/commissions/" + c.id + "/approve",
            {method: "POST", body: {}});
          await render();
        }));
      }
      if (c.status === "pending" || c.status === "approved") {
        acts.push(actionBtn("ثبت پرداخت", "", async () => {
          await api("/admin/api/commissions/" + c.id + "/paid",
            {method: "POST", body: {}});
          await render();
        }));
        acts.push(actionBtn("لغو", "danger", async () => {
          await api("/admin/api/commissions/" + c.id + "/cancel",
            {method: "POST", body: {}});
          await render();
        }));
      }
      return row([
        c.affiliate_name, c.business_name || "—", faMoney(c.price_minor),
        rateFa(c.rate_bps), faMoney(c.amount_minor), pill(c.status),
        fmtTime(c.created_at), c.note || "—", actionsCell(acts)
      ]);
    });
    ccard.appendChild(table(
      ["همکار", "کسب‌وکار", "مبلغ مجوز", "نرخ", "کمیسیون", "وضعیت", "تاریخ", "یادداشت", "عملیات"],
      rows));
  }
  holder.appendChild(ccard);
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
document.getElementById("global-search").addEventListener("keydown", (ev) => {
  if (ev.key !== "Enter") return;
  bizQuery = ev.target.value.trim();
  currentTab = "businesses";
  render();
});
boot();
</script>
</body>
</html>
`
