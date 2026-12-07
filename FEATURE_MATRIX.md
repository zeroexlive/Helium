# Helium feature matrix

Audit against `docs/FUNCTIONAL-UI-SPEC.md`, `docs/UI-ACTION-CONTRACT-V2.md`
and `docs/OFFLINE-ONBOARDING-SPEC.md`
(944 actions: 106 implemented / 838 partial in `UI_ACTION_MATRIX.md` +
`ui_actions.json`; partial = real handler, full per-action oracle not run).
Status meanings: **implemented** = handler + service + persistence work;
**tested** = covered by an automated test in `tests/test_core.c` /
`tests/test_text.c`; **partial** = real but incomplete vs spec;
**blocked** = not implemented / cannot work yet. Rendered-only controls
are never marked done. Alpha: not production-ready, no tax compliance.

Summary (routes): 0 fully implemented, 51 partial, 0 blocked (plus 22 onboarding/security/connect routes, all partial).
Core acceptance §6.2 and the original acceptance scenario are tested.

## Global shell

| Control | Status | Evidence / gap |
|---|---|---|
| Sidebar modules, active highlight | implemented | `sidebar()` groups; gallery nav removed |
| Sidebar collapse + persisted width/collapsed | implemented | `prefs_save()` `ui.sidebar_*`; appearance slider/switch |
| Responsive breakpoints | implemented, tested | effective width (viewport/zoom): wide >=1280, medium >=1024, compact >=760 icons-only, small <760 drawer nav + stacked header/forms/invoice lines; min window 720x520; table column priority (3/4/5/all) with hidden-column note, details/CSV complete; `src/ui/responsive.h`, `tests/test_responsive.c`, screenshot matrix `screenshots/resp-*.png` (local) |
| Breadcrumbs | partial | text only, not clickable parents |
| route.action dispatch | implemented, tested | registry `src/ui/action_dispatch.h`, typed payload, unknown = assertion; `tests/test_actions.c` two-record oracles |
| Dirty guard / destructive confirm | implemented | Stay/Discard/Save-draft dialog; confirm Cancel default, Esc cancels |
| Back with filters/selection | partial | no history stack; selection IDs retained in App state |
| Global search contacts/products/documents/commands | implemented, tested (core) | `hl_search_global`, normalized ی/ي ک/ك + Persian/Arabic digits; Enter opens first, Esc dismisses; arrow-key selection missing |
| Theme toggle persists | implemented | header toggle writes `ui.theme_mode` |
| Lock (explicit label/tooltip) | implemented, tested | header lock + user menu; `hl_session_lock` persists locked state across restart, forces login until successful login |
| Notifications low-stock/due/cheques | implemented, tested (core) | `hl_notifications`; click navigates |
| User menu (profile/appearance/settings/users/lock/logout) | partial | پروفایل من opens own user profile; no profile edit / switch business (single file) |
| Native title bar | partial | OS/CUI window controls; no unsaved-work close confirm |
| Lists: search/status filter/sort/pagination | implemented | normalized filter, status select applied, header-click sort, dynamic rows (no 512 cap) |
| Lists: date/type filters, resizable columns, context menu | partial | not implemented |
| Export filtered CSV (all matching rows) | implemented, tested (core helper) | `hl_export_table_csv`; XLSX not implemented (not offered) |
| Forms: validation via core, status after commit | partial | inline field errors / dirty-cancel confirm missing |
| Shortcuts Ctrl+K/N/S/P, Esc, Tab | implemented | frame `cui_shortcut`; Tab in custom fields |
| Document duplicate/void/delete-draft | implemented, tested | `hl_duplicate_document`, void dependency check, `hl_delete_draft` |
| Correct posted (revision) | blocked | void-by-reversal only |
| Loading/empty/no-results/error states | partial | empty/no-results + status errors; no loading/permission-denied screens |

## Routes

| Route | Status | Evidence / gap |
|---|---|---|
| dashboard | partial | Approved New Layouts v2: داشبورد مالی, Jalali range selector (ماه جاری/۳۰ روز/امروز/سال جاری), 4 metric cards with sparkline + % vs yesterday, monthly sales/profit bar+line, expense-category donut, quick actions, account balances, latest transactions (click opens doc), recent activity — all real DB data via `hl_dashboard_home_data`, honest empty state; low-stock/overdue banner kept; hover/pressed states app-wide (accent-derived tokens, nav/quick-tile/table-row/menu/button states, pointer cursor, focus ring); design system centralized for all 79 routes (page-header icon tile, radius-16 shadow cards, section icon tiles, mint table headers, status chips, empty states, pagination) |
| contacts | partial | search/filter/sort/export, details/edit/archive/reactivate; type/balance filters missing |
| contact | partial | buyer profile (پروفایل خریدار, suppliers too): header company/phone/national+tax id/address, balance + invoiced/paid/open/returns/standalone totals, Instagram-like status-labeled invoice blocks in chronological order (cover = first payment screenshot or placeholder, chip پرداخت‌شده/جزئی/نشده/پیش‌نویس/قطعی/ابطال‌شده/مرجوعی, total/paid/remaining, item/payment/screenshot counts, whole block opens detail), payments listed below blocks, همه/فاکتورها/پرداخت‌ها filters, Jalali timestamps; timeline capped at 512 events, date filter/statement export missing |
| contact-edit | partial | create + update selected; opening balance document, full fields missing |
| sales / purchases / returns | partial | details correct ID, duplicate, void (confirm+deps), delete draft, filtered export; correct-posted, settlement filters missing |
| sale-edit / purchase-edit | partial | contact/warehouse/cash/product pickers, add row via picker (re-adding a product merges quantity, no duplicate row; tested `tests/test_lines.c`), «اسکن بارکد» camera QR/barcode dialog (Linux V4L2 + Windows Media Foundation live preview + optional ZXing-C++ decode, continuous +1 merge preserving price/per-item discount, ~1.2 s debounce, unknown-code create/assign, PNG/JPEG image + manual/USB-wedge fallback, honest unavailable state without ZXing; also return/quotation/draft editors; tested `tests/test_scan.cpp`, image-decode screenshots; live camera unverified in VM/on Windows hardware, Windows TU zig cross-compiled), remove exactly one line, per-item discount percent per line (تخفیف ٪ beside qty/price, net line total, merge preserves/changing product resets; tested) + optional whole-invoice discount percent after item discounts + tax recalc, draft/post, due date; availability warning, dirty confirm missing |
| return-edit | partial | source by document number, core eligibility/original cost, per-item discount prefilled from and validated against the original line; source picker + eligible-lines UI missing |
| quotation | partial | no settlement controls, validity field, per-item discount stored net, no stock/accounting effect (tested); convert-to-sale missing |
| invoice-view | partial | correct ID header, full price breakdown (gross/item discounts/subtotal/whole discount %/tax/total/paid/remaining), lines with per-item discount percent/amount/net total, related-payments list (allocated + immediate), buyer-profile button, payment screenshots (add/thumbnails/zoom viewer/confirmed delete, PNG/JPEG/WebP magic-validated ≤10 MiB BLOB, migration v7), duplicate/void/delete/return/payment/PDF; revisions/allocations/journal links missing; WebP preview placeholder (stb_image cannot decode WebP) |
| products | partial | search/domain filter/export, barcode column (migration v8, unique among active products), detail vs Kardex distinct (Kardex scoped), edit, archive/reactivate; category filters missing |
| product-edit | partial | create + update selected incl. «بارکد» field (duplicate active barcode rejected in Persian, retry updates the same product); category/unit management, image, opening-stock flow missing |
| inventory | partial | DB balances/value, filters/sort/export; scoped actions limited |
| warehouses | partial | list + create editor; edit/archive missing |
| stock-ledger | partial | movement ledger scoped to selected product (clear-scope button) |
| stock-adjust / stock-count / stock-transfer | partial | product/warehouse pickers, core posting; multi-line count sheet missing |
| payments | partial | list + document actions; allocation editor/auto-allocate missing |
| payment-edit | partial | contact/cash/assignee pickers, date, related-invoice number, optional payment screenshot staged and attached to the allocated invoice after posting; allocation picker/auto-allocate missing |
| cash | partial | balances list, cash.new master editor, transfer separate (toolbar + per-row); reconcile/archive missing |
| cash-transfer | partial | from/to cash pickers, core transfer |
| expenses | partial | list; details link generic |
| expense-edit | partial | cash/contact pickers, core posting; category picker is free text |
| cheques | partial | list, due notifications, settle lifecycle transition with confirm; bounce/cancel transitions missing |
| cheque-edit | partial | contact picker, due date; status not editable (derived from transitions) |
| accounts | partial | chart list + create editor; edit/archive/ledger drill partial |
| journal | partial | list; details opens read-only journal-detail lines; reversal UI missing |
| journal-edit | partial | two-line balanced manual journal; multi-line editor missing |
| reports | partial | hub links to 9 reports + Jalali date-range controls applied to the opened report |
| report-contacts/sales/stock/profit/balance/trial/ledger/cash/returns | partial | DB-derived; Jalali time-range filter (period reports in [from,to], snapshot reports as-of end date; tested), filtered CSV + branded A4 report PDF (all filtered rows, repeated header, page numbers); drill-down missing |
| settings | partial | business/currency/language save (owner), Networking section + link to appearance; numbering/defaults missing |
| networking | partial | Settings → شبکه + management nav: host enable/disable/port/autostart/LAN addresses/fingerprint/connected-client list+disconnect, client probe/fingerprint confirm/connect/disconnect/local-mode; no artificial authenticated-client limit; see `docs/NETWORKING.md` |
| fiscal | partial | rename/close period; create/edit periods, opening wizard, reopen missing |
| backup | partial | real SQLite backup + last-backup row from settings; schedule/retention/verify/restore UI missing (core restore exists) |
| audit | partial | append-only list + export; search/filter missing |
| users | partial | list (display name/username/role/status/protection) + create user with owner/accountant/viewer role + password; rows open user profile; network accounts require password; role matrix/reset/disable UI missing |
| user-profile | partial | header counts/totals/open amount; chronological invoice-grouped timeline (allocated receipts/payments, immediate settlement, returns, standalone payments) with Jalali `YYYY/MM/DD HH:MM:SS` timestamps, creator/assignee, filters + order toggle, click opens document; owner all + unassigned bucket, others own only (core/RPC enforced, tested); timeline capped at 512 events in GUI, no pagination/export |
| print | partial | selected document, A4/A5/thermal PDF, draft marker; printer pipeline, zoom, margins missing |
| setup | partial | authenticated shell/nav hidden; first use only: business/currency/fiscal/warehouse/cash/bank/owner + optional owner password; completing setup saves owner session (tested); storage path/browse/restore missing |
| login | partial | authenticated shell/nav hidden; password verify when set (PBKDF2); login saves persisted session, business/username prefilled from it, logout clears it (tested across reopen); business selector, rate limiting, show/hide missing |
| appearance | partial | theme light/dark/system, accent presets + custom HEX contrast check, font/table/icon size, zoom 50-200% (slider/steppers/presets, Ctrl+Plus/Minus/0, persisted ui.zoom+ui.scale), density, radius, sidebar width/collapsed, zebra/grid, contrast, motion, live preview, apply/save-close/cancel/reset, theme JSON export/import (validated), persisted `ui.*`; Latin digits + full English LTR are stored/partial only |

## Core (§4/§6)

| Requirement | Status | Evidence |
|---|---|---|
| Integer money / milli quantities, overflow checks | tested | `hl_add_money`, `hl_mul_qty_price` |
| Atomic posting, idempotency, rollback | tested | duplicate key, negative-stock multi-line rollback |
| Double-entry journals balanced | tested | `hl_journals_balanced` in acceptance tests |
| Weighted-average cost, original-cost returns | tested | §6.2 + original acceptance |
| Over-return / over-allocation rejection | tested | both acceptance tests |
| Void dependency check | tested | void with return+allocation rejected |
| Draft/quotation no effects | tested | draft test |
| Closed-period rejection | tested | fiscal test |
| Backup/restore (SQLite backup API) | tested | backup/restore test |
| Password hashing PBKDF2-HMAC-SHA256 (OpenSSL) | tested | set/verify/wrong-password; clear error if OpenSSL absent |
| Persisted session (setup/login/lock/logout/legacy) | tested | `hl_session_*`; restart = close+reopen in tests; no password/token stored |
| Role checks | partial | local UI gates for viewer/accountant; network RPC permissions enforced server-side per method (owner/accountant/viewer) |
| Backdated recosting | blocked | not replayed |
| Single-instance, clean shutdown | partial | not enforced |
| Windows/MSVC | partial | platform layer + CI workflow (MSVC/vcpkg, ctest, artifact) prepared locally, landing pending workflow permission; first hosted run pending |
| IME composition | partial | committed text only, joined/shaped display |


## Offline onboarding & local security

| Control | Status | Evidence / gap |
|---|---|---|
| Startup state machine | implemented, tested | `hl_workspace_inspect`/`hl_startup_state`: no workspace -> welcome (no DB file created), protected -> login (never auto-login; remember business/username only), unprotected single/saved -> dashboard, multi-user -> account select, corrupt -> startup-error with retry/choose/restore; `tests/test_onboarding.c` |
| Setup wizard | partial | welcome -> business -> fiscal -> warehouse/cash -> admin protection choice -> recovery-key (protected) -> backup/appearance -> review -> atomic create -> success; back preserves nonsecret draft, cancel confirmation, inline Persian validation, no predefined values; window-close cancel confirm not implemented |
| Atomic workspace create | implemented, tested | temp sibling + validate + publish, refuses overwrite of configured/corrupt workspace, zero opening balances create no documents; no explicit setup operation key/idempotency record |
| Password verifier | implemented, tested | Argon2id via libsodium (`crypto_pwhash`, ops=2, mem=16 MiB) when available; PBKDF2-HMAC-SHA256 (OpenSSL, 210k) fallback + legacy verify with upgrade on login; never plaintext, never hand-rolled |
| Recovery key | implemented, tested | 160-bit CSPRNG, Crockford grouped, salted verifier only, shown once, acknowledgement required; one-shot 300s grant (hash stored) for remove/rotate, consumed on use |
| Set/change/remove password | implemented, tested (core) | current-password or recovery-key verification, confirm-remove, removed/no-password states, sessions invalidated on credential change; UI-event oracle not run |
| Auth errors + throttling | implemented, tested | generic error; persistent capped delay (from 3 failures, 2^(n-3)s, cap 300s), no permanent lockout |
| Lock/logout | implemented | protected lock -> login; unprotected lock explains and suggests logout; logout clears session/secrets, protected -> login, unprotected -> account select |
| Restore | partial | inspect integrity/version on temp copy, import to new workspace only (never replaces active DB), routes by restored protection; encrypted-backup decryption not implemented (secret field does not decrypt) |
| Service-layer session/role checks | partial | startup/UI gating only; not every accounting service checks session/role |
| Multi-business switching | partial | workspace manifest + choose/restore-to-new; login business field is prefill/display, not a full selector |
| Auto-backup scheduling | partial | preference persisted; no background scheduler while running |
| English LTR onboarding | partial | language choice persisted; onboarding UI remains Persian-first |
| Reference visuals/assets | partial | New Layouts v2 design system on all setup layouts (1160/990x680 card radius 16, 340 deep-green brand panel, approved logo on white tile + compact logo header small, mint icon tiles, stepper mint/check completed + filled current, info/warning/error notices, license card; light+dark, 720x520 stacking); provided approved logo `helium-approved-logo.png` embedded base64 text (`src/helium_mark_asset.h`); `illustration.svg`/`background.svg`/onboarding tokens recolored to new greens; CUI select/eye-button styling differ slightly |

## Networking (LAN host + clients)

| Capability | Status | Evidence / gap |
|---|---|---|
| Host-authoritative TLS RPC | implemented, tested | Embedded OpenSSL TLS server in host process; typed/versioned/length-prefixed frames, limits/timeouts, no SQL/file paths/raw structs; `src/core/net.c`, `tests/test_network.c` |
| Authenticated clients | implemented, tested | No artificial product limit; loopback test proves 16 concurrent accountant clients read/write plus a 17th viewer connection; practical capacity is host/OS/SQLite resources. Only unauthenticated handshakes are DoS-bounded |
| Fingerprint pinning | implemented, tested | Password-free probe, explicit confirmation, pin stored locally, mismatch hard-fails before password |
| Roles | implemented, tested | owner full; accountant business read/write without user/networking/backup/fiscal/business-admin; viewer read-only; enforced server-side |
| Remote GUI coverage | partial | Remote core proxy covers dashboard/search/tables/reports/pickers/documents/master data/invoices/payments/stock/cheques/journals/settings/users/password/PDF bytes; backup/restore host-local; appearance/network config local |
| Client caching | implemented | Short-TTL read cache with host version invalidation; mutations never cached |
| Docs | implemented | `docs/NETWORKING.md` host/client setup, LAN-only warning, firewall, backup responsibility, security model/limits |

## Licensing

| Capability | Status | Evidence / gap |
|---|---|---|
| Go license server + admin dashboard | implemented, tested | `server/license/` stdlib-only, atomic JSON store, Ed25519 entitlements, businesses/licenses/activations/trial-claims/notifications/audit, Persian admin + TOTP 2FA, affiliates with commission ledger + separate /affiliate dashboard (affiliates create licenses for their clients under admin-set limits); `go vet` + Go tests incl. race; not deployed |
| Server-claimed 14-day trial (`Helium`) | implemented, tested | One online claim per hashed device/business identity; reinstall/same-business second trial refused; 72h offline provisional + disclosed marker; admin reset |
| Read-only enforcement | implemented, tested | Core mutating APIs + host RPC deny writes without entitlement; reads/reports/PDF/backup allowed; `tests/test_license.c` |
| Setup/Settings license UI + notification center | implemented | Endpoint (HTTPS except localhost), code activation, optional کد معرف referral field, consent disclosure, days-left/<4-day reminder, bell popover with server messages |
| Docs | implemented | `docs/LICENSING.md`, `server/license/README.md` |
