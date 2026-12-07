package main

// affiliateDashboardHTML is the sales-partner dashboard at /affiliate:
// Persian-only RTL, same Helium design system as the admin dashboard,
// separate login/session. Data is rendered with textContent only.
var affiliateDashboardHTML = `<!DOCTYPE html>
<html lang="fa" dir="rtl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>داشبورد همکار فروش هلیوم</title>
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

.pill.pending{background:#FEF3C7;color:#92400E}
.pill.approved{background:#E0F2FE;color:#075985}
.pill.paid{background:var(--mint);color:var(--dark)}
.pill.cancelled{background:#E5E7EB;color:#374151}
.pill.unused{background:#E0F2FE;color:#075985}
</style>
</head>
<body>
<section id="login-wrap" class="hidden">
  <div class="login-card">
    <img src="data:image/png;base64,` + heliumLogoPNGBase64 + `" alt="هلیوم">
    <h1>داشبورد همکار فروش هلیوم</h1>
    <p class="sub">ساخت مجوز برای مشتریان و مشاهده کمیسیون‌های شما</p>
    <label for="username">نام کاربری</label>
    <input id="username" autocomplete="username" dir="ltr">
    <label for="password">رمز عبور</label>
    <input id="password" type="password" autocomplete="current-password">
    <p class="err" id="login-err"></p>
    <button id="login-btn" class="primary">ورود</button>
  </div>
</section>

<section id="app" class="hidden">
  <aside>
    <div class="brand">
      <img src="data:image/png;base64,` + heliumLogoPNGBase64 + `" alt="هلیوم">
      <div class="sub">داشبورد همکار فروش</div>
    </div>
    <nav id="tabs">
      <button data-tab="overview" class="active"><span class="ic"><svg viewBox="0 0 24 24"><path d="M3 10.5 12 3l9 7.5"/><path d="M5 9.5V21h14V9.5"/></svg></span>نمای کلی</button>
      <button data-tab="businesses"><span class="ic"><svg viewBox="0 0 24 24"><rect x="3" y="7" width="18" height="13" rx="2"/><path d="M8 7V5a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/></svg></span>کسب‌وکارهای من</button>
      <button data-tab="licenses"><span class="ic"><svg viewBox="0 0 24 24"><rect x="3" y="5" width="18" height="14" rx="2"/><path d="M3 10h18M7 15h4"/></svg></span>مجوزهای من</button>
      <button data-tab="commissions"><span class="ic"><svg viewBox="0 0 24 24"><rect x="3" y="5" width="18" height="14" rx="2"/><path d="M3 10h18"/></svg></span>کمیسیون‌ها و پرداخت‌ها</button>
      <button data-tab="settings"><span class="ic"><svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="3"/><path d="M19 12a7 7 0 0 0-.1-1.2l2-1.6-2-3.4-2.4 1a7 7 0 0 0-2-1.2L14 3h-4l-.5 2.6a7 7 0 0 0-2 1.2l-2.4-1-2 3.4 2 1.6A7 7 0 0 0 5 12c0 .4 0 .8.1 1.2l-2 1.6 2 3.4 2.4-1a7 7 0 0 0 2 1.2L10 21h4l.5-2.6a7 7 0 0 0 2-1.2l2.4 1 2-3.4-2-1.6c.1-.4.1-.8.1-1.2z"/></svg></span>تنظیمات حساب</button>
    </nav>
    <div class="spacer"></div>
    <div class="foot">
      <span id="who" class="badge"></span>
      <button id="logout">خروج از حساب</button>
    </div>
  </aside>
  <main>
    <div class="topbar hero" id="topbar">
      <div>
        <h1 id="page-title">داشبورد همکار فروش</h1>
        <div class="sub" id="page-sub">کسب‌وکارهای معرفی‌شده، مجوزها و کمیسیون‌های شما در یک نگاه</div>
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
let DATA = null;
const TAB_TITLES = {
  "overview": ["داشبورد همکار فروش", "کسب‌وکارهای معرفی‌شده، مجوزها و کمیسیون‌های شما در یک نگاه"],
  "businesses": ["کسب‌وکارهای من", "کسب‌وکارهایی که با کد معرف شما ثبت شده‌اند"],
  "licenses": ["مجوزهای من", "مجوز بسازید و کد آن را به مشتری یا خریدار خود بدهید"],
  "commissions": ["کمیسیون‌ها و پرداخت‌ها", "دفتر کمیسیون و تاریخچه پرداخت‌های شما"],
  "settings": ["تنظیمات حساب", "تغییر رمز عبور حساب همکار"]
};
const STATUS_FA = {
  active: "فعال", trial: "آزمایشی", revoked: "لغوشده", disabled: "غیرفعال",
  expired: "منقضی‌شده", unknown: "نامشخص", none: "بدون مجوز", unused: "استفاده‌نشده",
  pending: "در انتظار", approved: "تأییدشده", paid: "پرداخت‌شده", cancelled: "لغوشده"
};
const ERROR_FA = {
  invalid_credentials: "نام کاربری یا رمز عبور نادرست است.",
  rate_limited: "تلاش‌های زیادی انجام شده است؛ کمی صبر کنید و دوباره تلاش کنید.",
  unauthorized: "نشست شما پایان یافته است؛ دوباره وارد شوید.",
  invalid_request: "درخواست نامعتبر است؛ ورودی‌ها را بررسی کنید.",
  not_found: "موردی یافت نشد.",
  duration_limit: "مدت اعتبار از سقف تعیین‌شده برای شما بیشتر است.",
  plan_not_allowed: "این طرح برای شما مجاز نیست.",
  price_below_minimum: "قیمت فروش از حداقل تعیین‌شده کمتر است.",
  monthly_cap_reached: "سقف ساخت مجوز این ماه شما تمام شده است.",
  csrf_failed: "درخواست رد شد؛ صفحه را تازه‌سازی کنید."
};
function el(tag, text, cls) {
  const n = document.createElement(tag);
  if (text !== undefined && text !== null) n.textContent = String(text);
  if (cls) n.className = cls;
  return n;
}
function faNum(n) { return Number(n || 0).toLocaleString("fa-IR"); }
function faMoney(n) { return faNum(n) + " تومان"; }
function rateFa(bps) {
  return (Number(bps || 0) / 100).toLocaleString("fa-IR",
    {maximumFractionDigits: 2}) + "٪";
}
function fmtTime(ts) {
  if (!ts) return "—";
  return new Intl.DateTimeFormat("fa-IR-u-ca-persian", {
    year: "numeric", month: "2-digit", day: "2-digit",
    hour: "2-digit", minute: "2-digit"
  }).format(new Date(ts * 1000));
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
  t.appendChild(tb); wrap.appendChild(t);
  return wrap;
}
function row(cells) {
  const tr = el("tr");
  cells.forEach(c => {
    const td = el("td");
    if (c instanceof Node) td.appendChild(c);
    else td.textContent = (c === undefined || c === null || c === "") ? "—" : String(c);
    tr.appendChild(td);
  });
  return tr;
}
function actionBtn(label, cls, fn) {
  const b = el("button", label, cls || "");
  b.addEventListener("click", async (ev) => {
    ev.stopPropagation();
    try { showErr(""); await fn(); } catch (e) { showErr(e.message); }
  });
  return b;
}
function field(label, input) {
  const w = el("div"); w.appendChild(el("label", label)); w.appendChild(input); return w;
}
const SVGNS = "http" + "://www.w3.org/2000/svg";
function svgEl(tag, attrs) {
  const n = document.createElementNS(SVGNS, tag);
  Object.keys(attrs || {}).forEach(k => n.setAttribute(k, attrs[k]));
  return n;
}
function sparkline(values) {
  const w = 110, h = 34;
  const svg = svgEl("svg", {width: w, height: h, viewBox: "0 0 " + w + " " + h, "class": "spark"});
  const max = Math.max.apply(null, values.concat([1]));
  const pts = values.map((v, i) =>
    (w - i * (w / Math.max(values.length - 1, 1))).toFixed(1) + "," +
    (h - 3 - (v / max) * (h - 8)).toFixed(1)).join(" ");
  svg.appendChild(svgEl("polyline", {points: pts, fill: "none",
    stroke: "#16A34A", "stroke-width": 2.2, "stroke-linejoin": "round",
    "stroke-linecap": "round"}));
  return svg;
}
function seriesVals(series, key, days) {
  return (series || []).slice(-days).map(d => Number(d[key] || 0));
}
function statCard(label, value, series, key) {
  const card = el("div", null, "stat-card");
  const head = el("div", null, "head");
  head.appendChild(el("span", label, "l"));
  card.appendChild(head);
  card.appendChild(el("div", value, "n"));
  const foot = el("div", null, "foot");
  foot.appendChild(el("span", "۱۴ روز گذشته", "delta flat"));
  foot.appendChild(sparkline(seriesVals(series, key, 14)));
  card.appendChild(foot);
  return card;
}
function monthlyBuckets(series) {
  const fmt = new Intl.DateTimeFormat("fa-IR-u-ca-persian", {month: "long", year: "numeric"});
  const map = new Map();
  (series || []).forEach(d => {
    const key = fmt.format(new Date(d.day * 1000));
    if (!map.has(key)) map.set(key, {label: key, activations: 0, businesses: 0, commission: 0});
    const b = map.get(key);
    b.activations += Number(d.activations || 0);
    b.businesses += Number(d.businesses || 0);
    b.commission += Number(d.commission_minor || 0);
  });
  return Array.from(map.values()).slice(-12);
}
function monthlyChart(series) {
  const buckets = monthlyBuckets(series);
  const w = 720, h = 240, pad = 34;
  const svg = svgEl("svg", {viewBox: "0 0 " + w + " " + h, width: "100%"});
  const max = Math.max.apply(null, buckets.map(b => b.activations).concat([1]));
  const bw = (w - pad * 2) / Math.max(buckets.length, 1);
  buckets.forEach((b, i) => {
    const x = w - pad - (i + 1) * bw + bw * 0.22;
    const bh = (b.activations / max) * (h - 70);
    const isLast = i === buckets.length - 1;
    svg.appendChild(svgEl("rect", {x: x, y: h - 34 - bh, width: bw * 0.56,
      height: Math.max(bh, 2), rx: 5, fill: isLast ? "#16A34A" : "#DCFCE7"}));
    const t = svgEl("text", {x: x + bw * 0.28, y: h - 12, "text-anchor": "middle",
      "font-size": 11, fill: "#6B7280"});
    t.textContent = b.label.split(" ")[0];
    svg.appendChild(t);
    if (b.activations > 0) {
      const v = svgEl("text", {x: x + bw * 0.28, y: h - 42 - bh,
        "text-anchor": "middle", "font-size": 12, "font-weight": 700, fill: "#064E3B"});
      v.textContent = faNum(b.activations);
      svg.appendChild(v);
    }
  });
  // خط کسب‌وکارهای تازه
  const maxB = Math.max.apply(null, buckets.map(b => b.businesses).concat([1]));
  const pts = buckets.map((b, i) => {
    const x = w - pad - (i + 0.5) * bw;
    const y = h - 34 - (b.businesses / maxB) * (h - 70);
    return x.toFixed(1) + "," + y.toFixed(1);
  }).join(" ");
  if (buckets.length > 1) {
    svg.appendChild(svgEl("polyline", {points: pts, fill: "none",
      stroke: "#064E3B", "stroke-width": 2.4, "stroke-linejoin": "round"}));
  }
  return svg;
}
function donutCard(totals) {
  const parts = [
    ["در انتظار", totals.pending_minor, "#F59E0B"],
    ["تأییدشده", totals.approved_minor, "#0EA5E9"],
    ["پرداخت‌شده", totals.paid_minor, "#16A34A"]
  ];
  const total = parts.reduce((a, p) => a + Number(p[1] || 0), 0);
  const wrap = el("div", null, "donut-wrap");
  const size = 170, r = 66, c = 2 * Math.PI * r;
  const svg = svgEl("svg", {width: size, height: size, viewBox: "0 0 " + size + " " + size});
  svg.appendChild(svgEl("circle", {cx: size/2, cy: size/2, r: r, fill: "none",
    stroke: "#E5E7EB", "stroke-width": 24}));
  let offset = 0;
  parts.forEach(p => {
    const frac = total > 0 ? Number(p[1] || 0) / total : 0;
    if (frac > 0) {
      svg.appendChild(svgEl("circle", {cx: size/2, cy: size/2, r: r, fill: "none",
        stroke: p[2], "stroke-width": 24,
        "stroke-dasharray": (frac * c).toFixed(1) + " " + c.toFixed(1),
        "stroke-dashoffset": (-offset * c).toFixed(1),
        transform: "rotate(-90 " + size/2 + " " + size/2 + ")"}));
    }
    offset += frac;
  });
  const center = svgEl("text", {x: size/2, y: size/2 - 2, "text-anchor": "middle",
    "font-size": 17, "font-weight": 800, fill: "#111827"});
  center.textContent = faNum(total);
  svg.appendChild(center);
  const sub = svgEl("text", {x: size/2, y: size/2 + 20, "text-anchor": "middle",
    "font-size": 11, fill: "#6B7280"});
  sub.textContent = "تومان کمیسیون";
  svg.appendChild(sub);
  wrap.appendChild(svg);
  const legend = el("div", null, "donut-legend");
  parts.forEach(p => {
    const pct = total > 0 ? Math.round(Number(p[1] || 0) * 100 / total) : 0;
    const span = el("span");
    const dot = el("i"); dot.style.background = p[2];
    dot.style.display = "inline-block"; dot.style.width = "10px";
    dot.style.height = "10px"; dot.style.borderRadius = "3px";
    dot.style.marginInlineEnd = "6px";
    span.appendChild(dot);
    span.appendChild(el("span", p[0] + " " + faMoney(p[1]) +
      " (" + faNum(pct) + "٪)"));
    legend.appendChild(span);
  });
  wrap.appendChild(legend);
  return wrap;
}
function chartCard(title, body) {
  const card = el("div", null, "card");
  card.style.height = "100%"; card.style.marginBottom = "0";
  const head = el("div", null, "chart-head");
  head.appendChild(el("h2", title));
  card.appendChild(head);
  card.appendChild(body);
  return card;
}
async function loadData() {
  DATA = await api("/affiliate/api/overview");
  return DATA;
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
    if (!DATA) await loadData();
    if (currentTab === "overview") viewHome(view);
    else if (currentTab === "businesses") viewBiz(view);
    else if (currentTab === "licenses") await viewLicenses(view);
    else if (currentTab === "commissions") viewComms(view);
    else if (currentTab === "settings") viewSettings(view);
  } catch (e) { showErr(e.message); }
}
function viewHome(view) {
  const d = DATA, a = d.affiliate, t = d.totals, series = d.series_daily || [];
  const row1 = el("div", null, "ov-grid");
  const stackCell = el("div", null, "span5");
  const stackWrap = el("div", null, "stack-wrap");
  stackWrap.appendChild(el("div", null, "stack-card back2"));
  stackWrap.appendChild(el("div", null, "stack-card back1"));
  const front = el("div", null, "stack-front");
  const r1 = el("div", null, "row1");
  r1.appendChild(el("span", "هلیوم", "mark"));
  const copyBtn = actionBtn("کپی کد معرف", "seeall", async () => {
    if (navigator.clipboard) await navigator.clipboard.writeText(a.referral_code);
    copyBtn.textContent = "کپی شد";
  });
  r1.appendChild(copyBtn);
  front.appendChild(r1);
  front.appendChild(el("div", "کد معرف شما", "lbl"));
  const big = el("div", a.referral_code, "big mono");
  big.style.fontSize = "38px";
  front.appendChild(big);
  const mini = el("div", null, "mini");
  [["نرخ کمیسیون", rateFa(a.commission_bps)],
   ["کسب‌شده", faMoney(t.earned_minor)],
   ["در انتظار پرداخت", faMoney(t.pending_minor + t.approved_minor)],
   ["پرداخت‌شده", faMoney(t.paid_minor)]
  ].forEach(pair => {
    const dd = el("div");
    dd.appendChild(el("b", pair[1]));
    dd.appendChild(el("span", pair[0]));
    mini.appendChild(dd);
  });
  front.appendChild(mini);
  stackWrap.appendChild(front);
  stackCell.appendChild(stackWrap);
  row1.appendChild(stackCell);
  const statsCell = el("div", null, "span7");
  const stats = el("div", null, "stat-grid");
  stats.appendChild(statCard("کسب‌وکارهای معرفی‌شده", faNum(t.businesses), series, "businesses"));
  stats.appendChild(statCard("مجوزهای فعال", faNum(t.active_licenses), series, "activations"));
  stats.appendChild(statCard("دوره‌های آزمایشی", faNum(d.trials), series, "businesses"));
  stats.appendChild(statCard("نرخ تبدیل به خرید", faNum(d.conversion_percent) + "٪", series, "activations"));
  statsCell.appendChild(stats);
  row1.appendChild(statsCell);
  view.appendChild(row1);
  const row2 = el("div", null, "ov-grid");
  row2.style.marginTop = "16px";
  const chartCell = el("div", null, "span8");
  chartCell.appendChild(chartCard("روند ماهانه فعال‌سازی و کسب‌وکار تازه",
    monthlyChart(series)));
  row2.appendChild(chartCell);
  const donutCell = el("div", null, "span4");
  donutCell.appendChild(chartCard("سهم وضعیت کمیسیون", donutCard(t)));
  row2.appendChild(donutCell);
  view.appendChild(row2);
  const recent = el("div", null, "card");
  recent.style.marginTop = "16px";
  recent.appendChild(el("h2", "آخرین کمیسیون‌ها"));
  if (!d.commissions.length) {
    recent.appendChild(el("div", "هنوز کمیسیونی ثبت نشده است.", "empty"));
  } else {
    recent.appendChild(table(["کسب‌وکار", "کمیسیون", "وضعیت", "تاریخ"],
      d.commissions.slice(0, 8).map(c => row([
        c.business_name || "—", faMoney(c.amount_minor), pill(c.status),
        fmtTime(c.created_at)]))));
  }
  view.appendChild(recent);
}
function viewBiz(view) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "کسب‌وکارهای معرفی‌شده (" + faNum(DATA.businesses.length) + ")"));
  if (!DATA.businesses.length) {
    card.appendChild(el("div",
      "هنوز کسب‌وکاری با کد معرف شما ثبت نشده است؛ کد معرف را به مشتری بدهید تا هنگام راه‌اندازی وارد کند.",
      "empty"));
  } else {
    card.appendChild(table(
      ["نام کسب‌وکار", "وضعیت", "طرح", "پایان اعتبار", "کمیسیون کسب‌شده", "نخستین ثبت"],
      DATA.businesses.map(b => row([
        b.name, pill(b.status),
        b.kind === "trial" ? "آزمایشی" : (b.plan || "—"),
        b.expires_at ? fmtTime(b.expires_at) : "—",
        faMoney(b.commission_earned_minor), fmtTime(b.first_seen)]))));
  }
  view.appendChild(card);
}
async function viewLicenses(view) {
  const a = DATA.affiliate || {};
  const form = el("div", null, "card");
  form.appendChild(el("h2", "ساخت مجوز برای مشتری"));
  form.appendChild(el("p",
    "کد مجوز فقط یک بار نمایش داده می‌شود؛ آن را کپی کنید و به مشتری یا خریدار خود بدهید. " +
    "با فعال‌سازی مجوز توسط مشتری، کمیسیون شما از قیمت فروش محاسبه می‌شود.",
    "muted"));
  const limits = [];
  if (a.max_duration_days) limits.push("بیشترین مدت: " + faNum(a.max_duration_days) + " روز");
  if (a.allowed_plans && a.allowed_plans.length) {
    limits.push("طرح‌های مجاز: " + a.allowed_plans.join("، "));
  }
  if (a.min_price_minor) limits.push("حداقل قیمت: " + faMoney(a.min_price_minor));
  if (a.monthly_license_cap) {
    limits.push("سقف ساخت ماهانه: " + faNum(a.monthly_license_cap) + " مجوز");
  }
  if (limits.length) {
    form.appendChild(el("p", "محدودیت‌های تعیین‌شده برای شما: " + limits.join("؛ "), "muted"));
  }
  const r = el("div", null, "row");
  let plan;
  if (a.allowed_plans && a.allowed_plans.length) {
    plan = el("select");
    a.allowed_plans.forEach(p => {
      const o = el("option", p); o.value = p; plan.appendChild(o);
    });
  } else {
    plan = el("input"); plan.value = "pro"; plan.dir = "ltr";
  }
  const days = el("input"); days.type = "number"; days.min = "1";
  days.value = String(a.max_duration_days && a.max_duration_days < 365
    ? a.max_duration_days : 365);
  const max = el("input"); max.type = "number"; max.value = "1"; max.min = "1";
  const note = el("input"); note.placeholder = "نام مشتری یا خریدار (اختیاری)";
  const price = el("input"); price.type = "number"; price.min = "0";
  price.placeholder = "قیمت فروش (تومان)";
  r.appendChild(field("طرح", plan));
  r.appendChild(field("مدت اعتبار (روز)", days));
  r.appendChild(field("بیشترین تعداد فعال‌سازی", max));
  r.appendChild(field("مشتری / خریدار", note));
  r.appendChild(field("قیمت فروش (تومان)", price));
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("ساخت مجوز", "primary", async () => {
    const priceVal = parseInt(price.value, 10) || 0;
    if (priceVal === 0 &&
        !confirm("قیمت فروش صفر است؛ کمیسیون این مجوز صفر خواهد بود. ادامه می‌دهید؟")) {
      return;
    }
    const data = await api("/affiliate/api/licenses", {method: "POST", body: {
      plan: plan.value, duration_days: parseInt(days.value, 10) || 365,
      max_activations: parseInt(max.value, 10) || 1, note: note.value,
      price_minor: priceVal
    }});
    const banner = el("div", null, "banner");
    banner.appendChild(el("div",
      "کد مجوز فقط همین یک بار نمایش داده می‌شود؛ همین حالا آن را کپی کنید و به مشتری بدهید:",
      "muted"));
    banner.appendChild(el("div", data.code, "code mono"));
    banner.appendChild(actionBtn("کپی کردن کد", "", async () => {
      if (navigator.clipboard) await navigator.clipboard.writeText(data.code);
    }));
    form.insertBefore(banner, form.children[2]);
    DATA = null;
    await refreshAffiliateLicenseTable(view);
  }));
  r.appendChild(btnWrap);
  form.appendChild(r);
  form.appendChild(el("p",
    "اگر قیمت فروش را صفر بگذارید، کمیسیون این مجوز صفر خواهد بود.", "muted"));
  view.appendChild(form);
  const holder = el("div"); holder.id = "affiliate-license-table";
  view.appendChild(holder);
  await refreshAffiliateLicenseTable(view);
}
async function refreshAffiliateLicenseTable(view) {
  const holder = view.querySelector("#affiliate-license-table");
  if (!holder) return;
  holder.textContent = "";
  const data = await api("/affiliate/api/licenses");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "مجوزهای ساخته‌شده توسط شما (" + faNum(data.total) + ")"));
  if (!data.licenses.length) {
    card.appendChild(el("div",
      "هنوز مجوزی نساخته‌اید؛ از فرم بالا برای مشتری خود مجوز بسازید.", "empty"));
  } else {
    const rows = data.licenses.map(l => {
      const extendDays = el("input");
      extendDays.type = "number"; extendDays.value = "365"; extendDays.min = "1";
      extendDays.title = "تمدید به تعداد روز";
      const acts = [
        actionBtn("تمدید", "", async () => {
          await api("/affiliate/api/licenses/" + l.id + "/extend",
            {method: "POST", body: {days: parseInt(extendDays.value, 10) || 0}});
          DATA = null;
          await refreshAffiliateLicenseTable(view);
        }),
        extendDays
      ];
      if (l.status === "active" || l.status === "unused" || l.status === "expired") {
        acts.push(actionBtn("غیرفعال‌سازی", "", async () => {
          await api("/affiliate/api/licenses/" + l.id + "/disable",
            {method: "POST", body: {}});
          DATA = null;
          await refreshAffiliateLicenseTable(view);
        }));
        acts.push(actionBtn("لغو مجوز", "danger", async () => {
          if (!confirm("مجوز مشتری «" + (l.note || l.id) +
              "» لغو شود؟ مشتری در مراجعه بعدی دسترسی نوشتن را از دست می‌دهد و کمیسیون در انتظار آن لغو می‌شود.")) return;
          await api("/affiliate/api/licenses/" + l.id + "/revoke",
            {method: "POST", body: {}});
          DATA = null;
          await refreshAffiliateLicenseTable(view);
        }));
      } else if (l.status === "disabled") {
        acts.push(actionBtn("فعال‌سازی", "", async () => {
          await api("/affiliate/api/licenses/" + l.id + "/enable",
            {method: "POST", body: {}});
          DATA = null;
          await refreshAffiliateLicenseTable(view);
        }));
      }
      const actsWrap = el("div", null, "actions");
      acts.forEach(x => actsWrap.appendChild(x));
      const hint = el("span", l.code_hint ? "…" + l.code_hint : "—", "mono");
      return row([
        l.note || "—", l.plan, pill(l.status), hint,
        faNum(l.activations_count) + " از " + faNum(l.max_activations),
        faNum(l.duration_days) + " روز",
        l.price_minor ? faMoney(l.price_minor) : "—",
        l.latest_expires_at ? fmtTime(l.latest_expires_at) : "هنوز فعال نشده است",
        faMoney(l.commission_earned_minor), actsWrap
      ]);
    });
    card.appendChild(table(
      ["مشتری / خریدار", "طرح", "وضعیت", "کد", "فعال‌سازی‌ها", "مدت", "قیمت",
       "پایان اعتبار", "کمیسیون کسب‌شده", "عملیات"], rows));
  }
  holder.appendChild(card);
}
function viewComms(view) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "دفتر کمیسیون‌ها (" + faNum(DATA.commissions.length) + ")"));
  if (!DATA.commissions.length) {
    card.appendChild(el("div", "هنوز کمیسیونی ثبت نشده است.", "empty"));
  } else {
    card.appendChild(table(
      ["کسب‌وکار", "مبلغ مجوز", "نرخ", "کمیسیون", "وضعیت", "تاریخ", "یادداشت"],
      DATA.commissions.map(c => row([
        c.business_name || "—", faMoney(c.price_minor), rateFa(c.rate_bps),
        faMoney(c.amount_minor), pill(c.status), fmtTime(c.created_at),
        c.note || "—"]))));
  }
  view.appendChild(card);
  const pay = el("div", null, "card");
  pay.appendChild(el("h2", "تاریخچه پرداخت‌ها (" + faNum(DATA.payouts.length) + ")"));
  if (!DATA.payouts.length) {
    pay.appendChild(el("div", "هنوز پرداختی انجام نشده است.", "empty"));
  } else {
    pay.appendChild(table(["کسب‌وکار", "مبلغ پرداخت", "تاریخ پرداخت"],
      DATA.payouts.map(c => row([
        c.business_name || "—", faMoney(c.amount_minor),
        fmtTime(c.paid_at || c.updated_at)]))));
  }
  view.appendChild(pay);
}
function viewSettings(view) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "تغییر رمز عبور"));
  const cur = el("input"); cur.type = "password"; cur.autocomplete = "current-password";
  const next = el("input"); next.type = "password"; next.autocomplete = "new-password";
  const r = el("div", null, "row");
  r.appendChild(field("رمز عبور فعلی", cur));
  r.appendChild(field("رمز عبور تازه (دست‌کم ۱۰ نویسه)", next));
  card.appendChild(r);
  card.appendChild(actionBtn("تغییر رمز عبور", "primary", async () => {
    const data = await api("/affiliate/api/change-password", {method: "POST", body: {
      current_password: cur.value, new_password: next.value}});
    csrf = data.csrf_token || csrf;
    cur.value = ""; next.value = "";
    showErr("");
    const ok = el("div", "رمز عبور تغییر کرد.", "banner");
    card.insertBefore(ok, card.children[1]);
  }));
  view.appendChild(card);
}
function showLogin() {
  document.getElementById("login-wrap").classList.remove("hidden");
  document.getElementById("app").classList.add("hidden");
}
async function showApp(name) {
  document.getElementById("login-wrap").classList.add("hidden");
  document.getElementById("app").classList.remove("hidden");
  document.getElementById("who").textContent = name || "";
  document.getElementById("server-date").textContent =
    new Intl.DateTimeFormat("fa-IR-u-ca-persian",
      {weekday: "long", day: "numeric", month: "long", year: "numeric"})
      .format(new Date());
  DATA = null;
  await render();
}
async function boot() {
  try {
    const me = await api("/affiliate/me");
    if (me.authenticated) {
      csrf = me.csrf_token || "";
      await showApp(me.name);
      return;
    }
  } catch (e) { /* نمایش ورود */ }
  showLogin();
}
document.getElementById("login-btn").addEventListener("click", async () => {
  const err = document.getElementById("login-err");
  err.textContent = "";
  try {
    const data = await api("/affiliate/login", {method: "POST", body: {
      username: document.getElementById("username").value,
      password: document.getElementById("password").value}});
    csrf = data.csrf_token || "";
    const me = await api("/affiliate/me");
    await showApp(me.name);
  } catch (e) { err.textContent = e.message; }
});
document.getElementById("password").addEventListener("keydown", (ev) => {
  if (ev.key === "Enter") document.getElementById("login-btn").click();
});
document.getElementById("logout").addEventListener("click", async () => {
  try { await api("/affiliate/logout", {method: "POST", body: {}}); } catch (e) {}
  csrf = ""; DATA = null;
  showLogin();
});
document.querySelectorAll("#tabs button").forEach(b => {
  b.addEventListener("click", () => { currentTab = b.dataset.tab; render(); });
});
boot();
</script>
</body>
</html>
`
