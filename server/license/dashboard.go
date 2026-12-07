package main

// dashboardHTML is the entire admin UI: one embedded page, no external
// assets. All server/user data is rendered with textContent/createElement
// (never innerHTML), so stored business names etc. cannot inject markup.
const dashboardHTML = `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Helium License Admin</title>
<style>
:root{--bg:#0f1220;--card:#1a1e33;--card2:#222743;--text:#eef0ff;--muted:#9aa3c7;--accent:#7c6cff;--accent2:#2dd4bf;--danger:#f87171;--border:#2e3460}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:radial-gradient(1000px 500px at 20% -10%,#2a2f5e,transparent),var(--bg);color:var(--text)}
header{display:flex;align-items:center;gap:14px;padding:16px 24px;border-bottom:1px solid var(--border)}
.logo{width:38px;height:38px;border-radius:10px;background:linear-gradient(135deg,var(--accent),var(--accent2));display:flex;align-items:center;justify-content:center;font-weight:800;font-size:20px;color:#fff}
h1{font-size:19px;margin:0}h2{font-size:16px;margin:0 0 12px}.sub{color:var(--muted);font-size:13px}
main{max-width:1180px;margin:0 auto;padding:22px 18px 60px}
nav{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:18px}
button{background:var(--card2);color:var(--text);border:1px solid var(--border);border-radius:9px;padding:8px 14px;cursor:pointer;font-size:14px}
button:hover{border-color:var(--accent)}button.primary{background:linear-gradient(135deg,var(--accent),#5b8cff);border:none;color:#fff;font-weight:600}
button.danger{color:var(--danger)}button.active{background:var(--accent);color:#fff;border-color:var(--accent)}
.card{background:var(--card);border:1px solid var(--border);border-radius:14px;padding:18px;margin-bottom:16px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(170px,1fr));gap:12px}
.stat{background:var(--card2);border:1px solid var(--border);border-radius:12px;padding:14px}
.stat .n{font-size:26px;font-weight:700}.stat .l{color:var(--muted);font-size:12px;text-transform:uppercase;letter-spacing:.05em}
table{width:100%;border-collapse:collapse;font-size:13px}th,td{text-align:left;padding:8px 8px;border-bottom:1px solid var(--border);vertical-align:top;word-break:break-word}
th{color:var(--muted);font-weight:600}tr.clickable{cursor:pointer}tr.clickable:hover td{background:#ffffff08}
input,select,textarea{background:#12152a;color:var(--text);border:1px solid var(--border);border-radius:9px;padding:9px 11px;font-size:14px;width:100%}
label{display:block;font-size:12px;color:var(--muted);margin:10px 0 4px}
.row{display:flex;gap:10px;flex-wrap:wrap;align-items:end}.row>*{flex:1;min-width:140px}.row>.shrink{flex:0 0 auto}
.pill{display:inline-block;padding:2px 9px;border-radius:99px;font-size:11px;border:1px solid var(--border)}
.pill.active,.pill.trial{color:var(--accent2)}.pill.revoked,.pill.disabled,.pill.expired{color:var(--danger)}.pill.reset{color:var(--muted)}
.mono{font-family:ui-monospace,Menlo,monospace;font-size:12px}
.banner{border:1px solid var(--accent2);background:#2dd4bf18;border-radius:12px;padding:14px;margin-bottom:14px}
.banner .code{font-size:20px;font-weight:700;letter-spacing:.04em}
.err{color:var(--danger);min-height:20px;font-size:14px}
.hidden{display:none}.right{margin-left:auto}.muted{color:var(--muted)}
#login-wrap{max-width:400px;margin:9vh auto}
.kv{display:grid;grid-template-columns:190px 1fr;gap:6px 14px;font-size:14px}.kv dt{color:var(--muted)}.kv dd{margin:0;word-break:break-word}
</style>
</head>
<body>
<header>
  <div class="logo">H</div>
  <div><h1>Helium License Admin</h1><div class="sub">Licenses, trials, businesses &amp; notifications</div></div>
  <div class="right"><button id="logout" class="hidden">Log out</button></div>
</header>
<main>
  <section id="login-wrap" class="card hidden">
    <h2>Sign in</h2>
    <label for="password">Admin password</label>
    <input id="password" type="password" autocomplete="current-password">
    <p class="err" id="login-err"></p>
    <button id="login-btn" class="primary" style="width:100%">Sign in</button>
  </section>

  <section id="app" class="hidden">
    <nav id="tabs">
      <button data-tab="overview" class="active">Overview</button>
      <button data-tab="businesses">Businesses</button>
      <button data-tab="licenses">Licenses</button>
      <button data-tab="activations">Activations</button>
      <button data-tab="trial-claims">Trial claims</button>
      <button data-tab="notifications">Notifications</button>
      <button data-tab="audit">Audit log</button>
    </nav>
    <p class="err" id="app-err"></p>
    <div id="view"></div>
  </section>
</main>
<script>
"use strict";
let csrf = "";
let currentTab = "overview";

function el(tag, text, cls) {
  const n = document.createElement(tag);
  if (text !== undefined && text !== null) n.textContent = String(text);
  if (cls) n.className = cls;
  return n;
}
function fmtTime(ts) {
  if (!ts) return "—";
  return new Date(ts * 1000).toLocaleString();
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
  try { data = await res.json(); } catch (e) { /* non-JSON */ }
  if (!res.ok || data.ok === false) {
    throw new Error(data.error || ("HTTP " + res.status));
  }
  return data;
}
function showErr(msg) { document.getElementById("app-err").textContent = msg || ""; }
function pill(status) { const p = el("span", status || "—", "pill " + (status || "")); return p; }
function table(headers, rows) {
  const t = el("table");
  const thead = el("thead"); const hr = el("tr");
  headers.forEach(h => hr.appendChild(el("th", h)));
  thead.appendChild(hr); t.appendChild(thead);
  const tb = el("tbody");
  rows.forEach(r => tb.appendChild(r));
  t.appendChild(tb);
  return t;
}
function row(cells, onclick) {
  const tr = el("tr");
  if (onclick) { tr.className = "clickable"; tr.addEventListener("click", onclick); }
  cells.forEach(c => {
    const td = el("td");
    if (c instanceof Node) td.appendChild(c); else td.textContent = (c === undefined || c === null || c === "") ? "—" : String(c);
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
function actionsCell(buttons) {
  const d = el("div"); d.style.display = "flex"; d.style.gap = "6px"; d.style.flexWrap = "wrap";
  buttons.forEach(b => d.appendChild(b));
  return d;
}

async function render() {
  showErr("");
  const view = document.getElementById("view");
  view.textContent = "";
  document.querySelectorAll("#tabs button").forEach(b =>
    b.classList.toggle("active", b.dataset.tab === currentTab));
  try {
    if (currentTab === "overview") await viewOverview(view);
    else if (currentTab === "businesses") await viewBusinesses(view);
    else if (currentTab === "licenses") await viewLicenses(view);
    else if (currentTab === "activations") await viewActivations(view);
    else if (currentTab === "trial-claims") await viewTrialClaims(view);
    else if (currentTab === "notifications") await viewNotifications(view);
    else if (currentTab === "audit") await viewAudit(view);
  } catch (e) { showErr(e.message); }
}

async function viewOverview(view) {
  const s = await api("/admin/api/stats");
  const grid = el("div", null, "grid");
  [["Businesses", s.businesses], ["Seen 24h", s.businesses_seen_24h], ["Seen 7d", s.businesses_seen_7d],
   ["Licenses", s.licenses], ["Active licenses", s.licenses_active], ["Trials", s.trials],
   ["Revoked", s.licenses_revoked], ["Disabled", s.licenses_disabled],
   ["Activations", s.activations], ["Trial claims", s.trial_claims],
   ["Active trial claims", s.trial_claims_active], ["Active notifications", s.notifications_active]
  ].forEach(pair => {
    const c = el("div", null, "stat");
    c.appendChild(el("div", pair[1], "n")); c.appendChild(el("div", pair[0], "l"));
    grid.appendChild(c);
  });
  view.appendChild(grid);
  const card = el("div", null, "card");
  card.appendChild(el("h2", "Server"));
  const dl = el("dl", null, "kv");
  [["Server time", fmtTime(s.server_time)], ["Public key (base64)", s.public_key]].forEach(pair => {
    dl.appendChild(el("dt", pair[0])); const dd = el("dd", pair[1], "mono"); dl.appendChild(dd);
  });
  card.appendChild(dl);
  view.appendChild(card);
}

async function viewBusinesses(view, query) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "Businesses"));
  const r = el("div", null, "row");
  const searchWrap = el("div");
  const input = el("input"); input.placeholder = "Search name, phone, tax id, device, fingerprint…";
  input.value = query || "";
  searchWrap.appendChild(input); r.appendChild(searchWrap);
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("Search", "primary", async () => {
    const v = document.getElementById("view"); v.textContent = "";
    await viewBusinesses(v, input.value);
  }));
  r.appendChild(btnWrap);
  card.appendChild(r);
  const data = await api("/admin/api/businesses?limit=200&q=" + encodeURIComponent(query || ""));
  card.appendChild(el("p", data.total + " business(es)", "muted"));
  const rows = data.businesses.map(b => row([
    b.name || "(no consent / unnamed)", b.owner_name, b.phone, pill(b.status),
    fmtTime(b.last_seen), short(b.device_id, 14), short(b.business_fingerprint, 14)
  ], () => viewBusinessDetail(view, b.id)));
  card.appendChild(table(["Name", "Owner", "Phone", "Status", "Last seen", "Device", "Fingerprint"], rows));
  view.appendChild(card);
}

async function viewBusinessDetail(view, id) {
  const data = await api("/admin/api/businesses/" + encodeURIComponent(id));
  view.textContent = "";
  const b = data.business;
  const card = el("div", null, "card");
  card.appendChild(el("h2", b.name || "Business " + b.id));
  const dl = el("dl", null, "kv");
  [["ID", b.id], ["Device", b.device_id], ["All devices", (b.device_ids || []).join(", ")],
   ["Fingerprint", b.business_fingerprint], ["Owner", b.owner_name], ["Username", b.username],
   ["Phone", b.phone], ["Tax ID", b.tax_id], ["Address", b.address], ["OS", b.os],
   ["App version", b.app_version], ["Consent", b.consent ? "yes" : "no"],
   ["Status", b.status], ["License", b.license_id],
   ["First seen", fmtTime(b.first_seen)], ["Last seen", fmtTime(b.last_seen)],
   ["Heartbeats", b.heartbeats]
  ].forEach(pair => { dl.appendChild(el("dt", pair[0])); dl.appendChild(el("dd", pair[1] || "—")); });
  card.appendChild(dl);
  view.appendChild(card);
  const card2 = el("div", null, "card");
  card2.appendChild(el("h2", "Activations"));
  const rows = data.activations.map(a => row([
    a.license_id, short(a.device_id, 16), fmtTime(a.issued_at), fmtTime(a.expires_at)
  ]));
  card2.appendChild(table(["License", "Device", "Issued", "Expires"], rows));
  const back = actionBtn("← Back to businesses", "", async () => render());
  card2.appendChild(back);
  view.appendChild(card2);
}

async function viewLicenses(view) {
  const form = el("div", null, "card");
  form.appendChild(el("h2", "Create license"));
  const r = el("div", null, "row");
  function field(label, input) {
    const w = el("div"); w.appendChild(el("label", label)); w.appendChild(input); return w;
  }
  const plan = el("input"); plan.value = "pro";
  const days = el("input"); days.type = "number"; days.value = "365"; days.min = "1";
  const max = el("input"); max.type = "number"; max.value = "1"; max.min = "1";
  const note = el("input"); note.placeholder = "Customer / note";
  r.appendChild(field("Plan", plan));
  r.appendChild(field("Duration (days)", days));
  r.appendChild(field("Max activations", max));
  r.appendChild(field("Note", note));
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("Create code", "primary", async () => {
    const data = await api("/admin/api/licenses", {method: "POST", body: {
      plan: plan.value, duration_days: parseInt(days.value, 10) || 365,
      max_activations: parseInt(max.value, 10) || 1, note: note.value
    }});
    const banner = el("div", null, "banner");
    banner.appendChild(el("div", "License code — shown once, copy it now:", "muted"));
    banner.appendChild(el("div", data.code, "code mono"));
    banner.appendChild(actionBtn("Copy", "", async () => {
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
  card.appendChild(el("h2", "Licenses (" + data.total + ")"));
  const rows = data.licenses.map(l => {
    const extendDays = el("input");
    extendDays.type = "number"; extendDays.value = "365"; extendDays.min = "1";
    extendDays.style.width = "76px"; extendDays.title = "Extend by days";
    const acts = [
      actionBtn("Extend", "", async () => {
        await api("/admin/api/licenses/" + l.id + "/extend",
          {method: "POST", body: {days: parseInt(extendDays.value, 10) || 0}});
        await refreshLicenseTable(view);
      }),
      extendDays
    ];
    if (l.status === "active") {
      acts.push(actionBtn("Disable", "", async () => {
        await api("/admin/api/licenses/" + l.id + "/disable", {method: "POST", body: {}});
        await refreshLicenseTable(view);
      }));
      acts.push(actionBtn("Revoke", "danger", async () => {
        if (!confirm("Revoke license " + l.id + "? Clients will lose write access on next heartbeat.")) return;
        await api("/admin/api/licenses/" + l.id + "/revoke", {method: "POST", body: {}});
        await refreshLicenseTable(view);
      }));
    } else if (l.status === "disabled") {
      acts.push(actionBtn("Enable", "", async () => {
        await api("/admin/api/licenses/" + l.id + "/enable", {method: "POST", body: {}});
        await refreshLicenseTable(view);
      }));
    }
    return row([
      l.id, l.plan, l.kind, pill(l.status),
      l.code_hint ? "…" + l.code_hint : "—",
      l.activations_count + " / " + l.max_activations,
      l.duration_days + "d",
      l.latest_expires_at ? fmtTime(l.latest_expires_at) : "not activated",
      l.note, actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["ID", "Plan", "Kind", "Status", "Code", "Activations", "Duration", "Expires", "Note", "Actions"], rows));
  holder.appendChild(card);
}

async function viewActivations(view) {
  const data = await api("/admin/api/activations?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "Activations (" + data.total + ")"));
  const rows = data.activations.map(a => row([
    a.license_id, a.plan, a.kind, pill(a.status), short(a.device_id, 16),
    short(a.business_fingerprint, 16), a.business_id,
    fmtTime(a.issued_at), fmtTime(a.expires_at)
  ]));
  card.appendChild(table(
    ["License", "Plan", "Kind", "Status", "Device", "Fingerprint", "Business", "Issued", "Expires"], rows));
  view.appendChild(card);
}

async function viewTrialClaims(view, query) {
  const card = el("div", null, "card");
  card.appendChild(el("h2", "Trial claims"));
  card.appendChild(el("p",
    "Server-side 14-day trial claims. Resetting a claim allows a new trial " +
    "(e.g. legitimate hardware change) and disables the old trial license.", "muted"));
  const r = el("div", null, "row");
  const searchWrap = el("div");
  const input = el("input");
  input.placeholder = "Search claim id, device, fingerprint, hash, license…";
  input.value = query || "";
  searchWrap.appendChild(input); r.appendChild(searchWrap);
  const btnWrap = el("div", null, "shrink");
  btnWrap.appendChild(actionBtn("Search", "primary", async () => {
    const v = document.getElementById("view"); v.textContent = "";
    await viewTrialClaims(v, input.value);
  }));
  r.appendChild(btnWrap);
  card.appendChild(r);
  const data = await api("/admin/api/trial-claims?limit=200&q=" + encodeURIComponent(query || ""));
  card.appendChild(el("p", data.total + " claim(s)", "muted"));
  const rows = data.trial_claims.map(c => {
    const acts = [];
    if (c.status !== "reset") {
      acts.push(actionBtn("Reset / allow new trial", "danger", async () => {
        if (!confirm("Reset trial claim " + c.id + "? A new trial will be allowed and the old trial license disabled.")) return;
        await api("/admin/api/trial-claims/" + c.id + "/reset", {method: "POST", body: {}});
        await render();
      }));
    }
    return row([
      c.id, pill(c.status), fmtTime(c.claimed_at), fmtTime(c.expires_at),
      short(c.device_id, 14), short(c.business_fingerprint, 14),
      short(c.device_fingerprint, 14),
      (c.device_signals || []).length + " signals",
      (c.business_identity_hashes || []).length + " identity",
      c.license_id, actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["Claim", "Status", "Claimed", "Expires", "Device", "Business FP",
     "Device FP", "Signals", "Identity", "License", "Actions"], rows));
  view.appendChild(card);
}

async function viewNotifications(view) {
  const form = el("div", null, "card");
  form.appendChild(el("h2", "Compose notification"));
  function field(label, input) {
    const w = el("div"); w.appendChild(el("label", label)); w.appendChild(input); return w;
  }
  const title = el("input"); title.placeholder = "Title";
  const body = el("textarea"); body.rows = 3; body.placeholder = "Message body";
  const url = el("input"); url.placeholder = "https://… (optional)";
  const targetType = el("select");
  [["broadcast", "Broadcast (everyone)"], ["fingerprint", "Business fingerprint"],
   ["device", "Device ID"], ["business", "Business ID"]].forEach(pair => {
    const o = el("option", pair[1]); o.value = pair[0]; targetType.appendChild(o);
  });
  const targetValue = el("input"); targetValue.placeholder = "Target value (not needed for broadcast)";
  form.appendChild(field("Title", title));
  form.appendChild(field("Body", body));
  const r = el("div", null, "row");
  r.appendChild(field("URL", url));
  r.appendChild(field("Target", targetType));
  r.appendChild(field("Target value", targetValue));
  form.appendChild(r);
  const send = actionBtn("Send notification", "primary", async () => {
    await api("/admin/api/notifications", {method: "POST", body: {
      title: title.value, body: body.value, url: url.value,
      target_type: targetType.value, target_value: targetValue.value
    }});
    await render();
  });
  send.style.marginTop = "12px";
  form.appendChild(send);
  view.appendChild(form);

  const data = await api("/admin/api/notifications?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "Notifications (" + data.total + ")"));
  const rows = data.notifications.map(n => {
    const acts = [];
    if (n.active) {
      acts.push(actionBtn("Deactivate", "danger", async () => {
        await api("/admin/api/notifications/" + n.id + "/deactivate", {method: "POST", body: {}});
        await render();
      }));
    } else {
      acts.push(actionBtn("Activate", "", async () => {
        await api("/admin/api/notifications/" + n.id + "/activate", {method: "POST", body: {}});
        await render();
      }));
    }
    return row([
      n.title, n.body, n.url, n.target_type,
      n.target_value || "—", n.active ? "active" : "inactive",
      fmtTime(n.created_at), actionsCell(acts)
    ]);
  });
  card.appendChild(table(
    ["Title", "Body", "URL", "Target", "Value", "State", "Created", "Actions"], rows));
  view.appendChild(card);
}

async function viewAudit(view) {
  const data = await api("/admin/api/audit?limit=200");
  const card = el("div", null, "card");
  card.appendChild(el("h2", "Audit log (" + data.total + ")"));
  const rows = data.audit.map(a => row([fmtTime(a.at), a.actor, a.action, a.detail]));
  card.appendChild(table(["Time", "Actor", "Action", "Detail"], rows));
  view.appendChild(card);
}

async function boot() {
  const me = await api("/admin/me");
  if (me.authenticated) {
    csrf = me.csrf_token;
    document.getElementById("login-wrap").classList.add("hidden");
    document.getElementById("app").classList.remove("hidden");
    document.getElementById("logout").classList.remove("hidden");
    await render();
  } else {
    document.getElementById("login-wrap").classList.remove("hidden");
    document.getElementById("app").classList.add("hidden");
    document.getElementById("logout").classList.add("hidden");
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
    await boot();
  } catch (e) { err.textContent = "Invalid credentials."; }
});
document.getElementById("password").addEventListener("keydown", (ev) => {
  if (ev.key === "Enter") document.getElementById("login-btn").click();
});
document.getElementById("logout").addEventListener("click", async () => {
  try { await api("/admin/logout", {method: "POST", body: {}}); } catch (e) { /* still show login */ }
  csrf = "";
  await boot();
});
document.querySelectorAll("#tabs button").forEach(b => {
  b.addEventListener("click", () => { currentTab = b.dataset.tab; render(); });
});
boot();
</script>
</body>
</html>
`
