# Helium — Offline Login, First-run Setup & Local Security

**Native C11 + CUI + SQLite | Implementation contract | supersedes earlier login/setup/security descriptions.**

## Agent mandate
Preserve the existing accounting application and data. Implement the supplied visual references natively, not in a WebView. The HTML preview is a design-only gallery; its page selector, theme switch and simulated transitions are not production authentication. All sample values are fictitious. Register every control with its exact `route.control` ID; map to typed handlers, never captions or generic callbacks. Keep previous UI action contract for unrelated modules. No email, SMS, cloud, network, forgotten-password flow or remote account. Password removal is a distinct local action. Do not silently bypass authentication.

## State machine and storage
- Startup: inspect workspace manifest and schema without modifying them. No workspace -> welcome. Existing healthy workspace -> resolve selected business/account and protection policy. Protected -> login; unprotected single-user -> dashboard, unprotected multi-user -> account selection (only if explicitly permitted). Corrupt or inaccessible workspace -> error with retry, choose workspace or restore; never pretend first run or overwrite. A valid backup is not a reason to reset credentials.
- Before login, never instantiate protected navigation, reports, or data queries. Every protected service checks local session and role, not merely route visibility. Logout clears session, selected data and secrets; lock clears session and returns to login if protected. Unprotected accounts have no meaningful password lock; show disabled lock with explanation or allow explicit sign-out. Remember only business/user identifier, never credentials or automatic protected login.
- Setup is staged in memory. Create database in a temporary location, apply migrations, seed chart of accounts, create fiscal year, zero-balance main warehouse and cash account, admin account and preferences in one transaction. Validate, close, atomically publish workspace and update manifest. On failure preserve nonsecret draft and remove only temporary files; retry safely using a unique setup operation key. Never overwrite existing workspace. No financial documents or stock movements are generated for zero opening balances. Initial actual balances entered later through opening documents. Never store cleartext password or recovery key in draft, config, logs or SQLite.
- Store per-user password verifier with unique salt and Argon2id (use vetted library e.g. libsodium; benchmark parameters on target 2 GB hardware; do not implement cryptography). Explicit protection mode; empty password is not a protected account. Use OS CSPRNG for at least 128 bits of recovery entropy; encode with grouping; store separate salted verifier, never plaintext. Key is local, one-time, account/workspace scoped, not a remote recovery feature. Reveal only when generated; require acknowledgement before commit. Verify current password or valid key before removal, use short-lived one-shot authorization bound to account and operation. Consume key on successful removal; revoke prior verifier and recovery key atomically. If no valid credential exists, refuse removal; no backdoor or deleting database. Another administrator reset is not in this design; implement separately only if approved. For multiuser roles, do not allow removal that breaks configured access policy. Existing sessions invalidated on credential changes.
- Use bounded input, checked allocations and secure wiping; password visibility is transient and resets on leave/focus loss. No real secret in screenshot or clipboard without explicit copy; warn clipboard/file exposure. Generic authentication errors, local persistent throttling with capped delays; avoid permanent lockout. Local login is not disk encryption: OS-level file permissions, disk encryption as separate feature. Do not promise protection against an OS administrator. Preserve hashes in backup; warn old backups may contain old credentials.
- Restore: inspect format/version/checksum and SQLite integrity on temporary copy, validate path and size, authenticate encrypted backup with its own secret if supported. Import to new workspace only; preserve credentials/roles, never replace active DB. If unsupported format/encryption, explicit error. Restore success routes according to restored protection status. No real data mutations in previews.
- All mutations: disable repeated clicks, show real error on failure, no success before commit. Back preserves nonsecret draft only; re-enter secrets when necessary. Cancel never commits. Esc maps to cancel or confirmation; Enter submits only the focused valid form. Window close during setup opens cancel confirmation; during mutation waits for safe completion. Use CUI event-driven redraw, no writes in render loop. Keyboard focus, Persian shaping/BiDi, RTL and LTR, contrast, labels and 1024×768 scrolling required. No bundled fonts; use licensed installed fonts with fallback. 

## Visual assets
`assets/helium-original-logo.png` is the previous approved image; `helium-mark.png` is a cropped transparent raster approximation, `app-icon-256.png` a resized icon. `background.svg`, `illustration.svg` and SVG icons are editable sources for the new mockups. Use PNG rasterization at build time if native SVG is unavailable. Tokens are in `assets/tokens.json`. The original reference screenshots are inspiration only; their old forgotten-password wording is obsolete. Use `screens/` as normative layout reference and this MD for behavior. The gallery header is preview-only, not a production control.

## Page-by-page action registry
Each input is staged only; each button is a separate action. For every input test invalid/valid, locale, focus, and persistence. For every action test actual destination and payload, disabled conditions, cancel, failure and double click, and confirm that sibling actions do not fire. All authentication/security/setup actions must leave accounting and inventory unchanged except creation of empty workspace or intentional restore into a new workspace.


### `welcome` — به هلیوم خوش آمدید

Reference: `screens/welcome.png`. برای شروع، یک کسب‌وکار جدید بسازید یا نسخه پشتیبان خود را بازیابی کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `welcome.new` | راه‌اندازی کسب‌وکار | Start clean in-memory setup draft; do not create database yet. Navigate business. |
| `welcome.restore` | بازیابی نسخه پشتیبان | Open restore flow with origin welcome; do not create workspace. |
| `welcome.exit` | خروج | Close application safely; no database or credential mutation; confirm only if unsaved work exists. |

### `business` — اطلاعات کسب‌وکار

Reference: `screens/business.png`. مشخصات مورد استفاده در فاکتورها و گزارش‌ها.

| Stable ID | Label | Contract |
|---|---|---|
| `business.name` | نام کسب‌وکار * | Trim, require nonempty if marked required, UTF-8 bounded; preserve original display spelling. |
| `business.owner` | نام مالک | Optional owner display name; no authentication effect. |
| `business.tax` | کد اقتصادی | Optional identifier as string; preserve leading zeros; no online verification. |
| `business.phone` | شماره تماس | Optional telephone string; no SMS. |
| `business.address` | نشانی | Optional multiline Unicode address. |
| `business.next` | ادامه | Validate this step, retain staged nonsecret values, navigate `fiscal`; invalid stays on page and focuses first invalid field. |
| `business.back` | بازگشت | Navigate `welcome` preserving nonsecret draft or original context; no commit. |
| `business.cancel` | لغو راه‌اندازی | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `fiscal` — دوره مالی و واحد پول

Reference: `screens/fiscal.png`. تنظیمات مبنای حسابداری را تعیین کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `fiscal.start` | شروع سال مالی * | Required valid canonical date; display using selected calendar. |
| `fiscal.end` | پایان سال مالی * | Required date not before start; reject overlapping fiscal periods. |
| `fiscal.currency` | واحد پول پایه | Persist ISO base currency; never silently convert ledger values. |
| `fiscal.display` | نمایش مبلغ | Presentation only; تومان allowed for IRR, otherwise base unit; exact conversion. |
| `fiscal.calendar` | تقویم نمایشی | Display preference only, store canonical date. |
| `fiscal.next` | ادامه | Validate this step, retain staged nonsecret values, navigate `warehouse`; invalid stays on page and focuses first invalid field. |
| `fiscal.back` | بازگشت | Navigate `business` preserving nonsecret draft or original context; no commit. |
| `fiscal.cancel` | لغو راه‌اندازی | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `warehouse` — انبار و صندوق اولیه

Reference: `screens/warehouse.png`. نام انبار اصلی و صندوق پیش‌فرض را تعیین کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `warehouse.warehouse` | نام انبار * | Required unique nonempty warehouse name; create zero stock. |
| `warehouse.cash` | نام صندوق * | Required unique cash account name; create zero balance. |
| `warehouse.next` | ادامه | Validate this step, retain staged nonsecret values, navigate `admin`; invalid stays on page and focuses first invalid field. |
| `warehouse.back` | بازگشت | Navigate `fiscal` preserving nonsecret draft or original context; no commit. |
| `warehouse.cancel` | لغو راه‌اندازی | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `admin` — حساب مدیر محلی

Reference: `screens/admin.png`. حساب مدیر تنها روی همین دستگاه ایجاد می‌شود.

| Stable ID | Label | Contract |
|---|---|---|
| `admin.name` | نام نمایشی * | Required display name for local administrator; separate from unique login ID. |
| `admin.username` | نام کاربری * | Normalize consistently for lookup; nonempty, unique per workspace; do not alter password. |
| `admin.mode` | محافظت از برنامه | Toggle password fields; no-password clears both secrets and suppresses recovery step. |
| `admin.password` | رمز عبور | Masked secret; verify or stage according to route; do not log or retain on navigation. Clear on cancel or route change. |
| `admin.password.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `admin.confirm` | تکرار رمز عبور | Must match new password exactly; no trimming. Clear on cancel or route change. |
| `admin.confirm.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `admin.next` | ادامه | Validate account and mode. If protected require matching strong password; generate key and navigate recovery-key; otherwise clear secrets and go backup. |
| `admin.back` | بازگشت | Navigate `warehouse` preserving nonsecret draft or original context; no commit. |
| `admin.cancel` | لغو راه‌اندازی | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `recovery-key` — کلید اضطراری آفلاین

Reference: `screens/recovery-key.png`. کلید را در مکانی امن خارج از دستگاه نگه دارید.

| Stable ID | Label | Contract |
|---|---|---|
| `recovery-key.key` | نمونه نمایشی کلید | Read-only one-time generated key; mockup value is not valid. |
| `recovery-key.ack` | کلید را در جای امن ذخیره کرده‌ام | Explicit unchecked acknowledgement; required before destructive or final operation. |
| `recovery-key.copy` | کپی کلید | Copy currently generated key only after explicit click; warn clipboard exposure; never copy demo value. |
| `recovery-key.save` | ذخیره کلید | Open native save dialog, write key to selected new file with restrictive permissions; no overwrite without confirmation; handle failure. |
| `recovery-key.next` | ادامه | Require acknowledgement; setup context goes backup; security set/rotate context commits verifier transaction then returns security. Invalidate old key only on successful rotation. |
| `recovery-key.back` | بازگشت | Return to admin during setup or originating security form; discard staged key if abandoning flow. |

### `backup` — پشتیبان‌گیری و ظاهر

Reference: `screens/backup.png`. تنظیمات قابل تغییر در آینده.

| Stable ID | Label | Contract |
|---|---|---|
| `backup.path` | مسیر پشتیبان | Canonical writable directory; validate permissions and free space; do not overwrite unrelated files. |
| `backup.auto` | پشتیبان خودکار هنگام اجرای برنامه | Schedule backup while app is running; missed job on next launch; never promise background backup while closed. |
| `backup.theme` | پوسته | Stage light/dark/system preference; preview immediately; persist after setup. |
| `backup.language` | زبان | Stage fa/en, apply direction and translations; persist on commit. |
| `backup.browse` | انتخاب پوشه | Native folder picker; cancel preserves old path; selection stages path only. |
| `backup.next` | ادامه | Validate this step, retain staged nonsecret values, navigate `review`; invalid stays on page and focuses first invalid field. |
| `backup.back` | بازگشت | Return recovery-key if protected setup, otherwise admin; if key was discarded generate fresh key and require acknowledgement. |
| `backup.cancel` | لغو راه‌اندازی | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `review` — بازبینی و ایجاد کسب‌وکار

Reference: `screens/review.png`. قبل از ایجاد پایگاه داده، تنظیمات را مرور کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `review.summary` | خلاصه تنظیمات | Read-only actual staged values or inspected backup metadata; no passwords or keys. |
| `review.ack` | اطلاعات را بررسی کردم | Explicit unchecked acknowledgement; required before destructive or final operation. |
| `review.create` | ایجاد و شروع | Require acknowledgement and revalidate entire draft; atomic workspace creation; success only after commit. |
| `review.back` | بازگشت | Navigate `backup` preserving nonsecret draft or original context; no commit. |
| `review.cancel` | لغو راه‌اندازی | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `success` — هلیوم آماده استفاده است

Reference: `screens/success.png`. کسب‌وکار شما با موفقیت ایجاد شد.

| Stable ID | Label | Contract |
|---|---|---|
| `success.start` | شروع استفاده | Enter dashboard using newly authorized setup session; never bypass existing workspace login. |

### `login` — به هلیوم خوش آمدید

Reference: `screens/login.png`. برای ورود، اطلاعات حساب محلی را وارد کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `login.business` | کسب‌وکار | Select workspace by stable ID, clear stale account and secret. |
| `login.username` | نام کاربری | Normalize consistently for lookup; nonempty, unique per workspace; do not alter password. |
| `login.password` | رمز عبور | Masked secret; verify or stage according to route; do not log or retain on navigation. Clear on cancel or route change. |
| `login.password.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `login.remember` | نام کاربری را به خاطر بسپار | Persist only selected workspace/user identifiers after successful login; unchecked clears previous preference. |
| `login.submit` | ورود | Authenticate selected workspace/account; throttle failures; success creates session and routes dashboard; failure login-error with generic message. |
| `login.remove` | حذف رمز عبور | Open scoped local password removal with account selection preserved; no deletion yet. |
| `login.exit` | خروج | Close application safely; no database or credential mutation; confirm only if unsaved work exists. |

### `login-error` — ورود ناموفق

Reference: `screens/login-error.png`. نام کاربری یا رمز عبور صحیح نیست.

| Stable ID | Label | Contract |
|---|---|---|
| `login-error.username` | نام کاربری | Normalize consistently for lookup; nonempty, unique per workspace; do not alter password. |
| `login-error.password` | رمز عبور | Masked secret; verify or stage according to route; do not log or retain on navigation. Clear on cancel or route change. |
| `login-error.password.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `login-error.retry` | تلاش مجدد | Return login with username/business retained, secret cleared; throttle still enforced. |
| `login-error.remove` | حذف رمز عبور | Open local removal for selected account; no auth bypass. |

### `remove-password` — حذف رمز عبور

Reference: `screens/remove-password.png`. این عملیات محافظت ورود را حذف می‌کند، نه اطلاعات حسابداری.

| Stable ID | Label | Contract |
|---|---|---|
| `remove-password.method` | روش تأیید مالکیت | Switch between current password and local emergency key, clear old secret and reset throttle context safely. |
| `remove-password.secret` | رمز فعلی یا کلید اضطراری | Masked route-specific secret; never reuse across login, restore or removal. Clear on cancel or route change. |
| `remove-password.secret.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `remove-password.verify` | تأیید مالکیت | Verify chosen credential; create short-lived one-shot removal authorization; route confirm-remove only on success; invalid stays with generic error and throttle. |
| `remove-password.cancel` | انصراف | Destroy pending authorization and secret; return origin (login or security). |

### `confirm-remove` — تأیید حذف محافظت

Reference: `screens/confirm-remove.png`. بعد از حذف رمز، دسترسی به حساب محلی بدون رمز خواهد بود.

| Stable ID | Label | Contract |
|---|---|---|
| `confirm-remove.ack` | از پیامد حذف رمز آگاه هستم | Explicit unchecked acknowledgement; required before destructive or final operation. |
| `confirm-remove.remove` | حذف قطعی رمز | Require acknowledgement and valid authorization; atomic removal of verifier and key, audit without secrets; revoke sessions; route removed on commit only. |
| `confirm-remove.cancel` | انصراف | Destroy authorization; preserve old protection; return origin. |

### `removed` — رمز عبور حذف شد

Reference: `screens/removed.png`. محافظت ورود حساب محلی غیرفعال شده است.

| Stable ID | Label | Contract |
|---|---|---|
| `removed.continue` | ورود به هلیوم | Apply normal startup policy: single unprotected account dashboard, multiuser no-password selection; do not authorize unrelated accounts. |

### `no-password` — انتخاب حساب محلی

Reference: `screens/no-password.png`. این حساب برای ورود به رمز عبور نیاز ندارد.

| Stable ID | Label | Contract |
|---|---|---|
| `no-password.user` | حساب محلی | Select accessible unprotected local account by ID; reject protected or disabled account. |
| `no-password.continue` | ورود | Validate account enabled and unprotected; enforce workspace policy; start session. |
| `no-password.exit` | خروج | Close application safely; no database or credential mutation; confirm only if unsaved work exists. |

### `security` — امنیت و ورود

Reference: `screens/security.png`. مدیریت محافظت حساب محلی.

| Stable ID | Label | Contract |
|---|---|---|
| `security.set` | تعریف رمز جدید | Only for authorized unprotected account; open set-password. |
| `security.change` | تغییر رمز | Only for protected current account; open change-password. |
| `security.remove` | حذف رمز | Open removal with current account and origin security; require reauthentication. |
| `security.rotate` | تولید کلید اضطراری جدید | Protected account only; require current password reauthentication dialog, generate new key; commit only after acknowledgement. |
| `security.lock` | قفل برنامه | Protected account only; clear session and secrets then login; disabled when unprotected. |
| `security.back` | بازگشت | Navigate `dashboard` preserving nonsecret draft or original context; no commit. |

### `set-password` — تعریف رمز جدید

Reference: `screens/set-password.png`. برای محافظت از حساب محلی رمز تعیین کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `set-password.new` | رمز جدید | New password: enforce reasonable length (e.g. 12–128 characters), allow paste, no arbitrary composition rules. Clear on cancel or route change. |
| `set-password.new.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `set-password.confirm` | تکرار رمز جدید | Must match new password exactly; no trimming. Clear on cancel or route change. |
| `set-password.confirm.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `set-password.save` | ذخیره رمز | Validate new and confirmation, require authenticated current account; stage verifier, generate recovery key; commit after acknowledgement only. |
| `set-password.cancel` | انصراف | Navigate `security` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `change-password` — تغییر رمز عبور

Reference: `screens/change-password.png`. رمز فعلی را تأیید و رمز جدید را وارد کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `change-password.current` | رمز فعلی | Verify current password before any change. Clear on cancel or route change. |
| `change-password.current.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `change-password.new` | رمز جدید | New password: enforce reasonable length (e.g. 12–128 characters), allow paste, no arbitrary composition rules. Clear on cancel or route change. |
| `change-password.new.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `change-password.confirm` | تکرار رمز جدید | Must match new password exactly; no trimming. Clear on cancel or route change. |
| `change-password.confirm.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `change-password.save` | تغییر رمز | Verify current password; validate new/confirmation; atomic replace verifier, revoke sessions; retain recovery key unless explicitly rotated; reauthenticate or establish fresh current session. |
| `change-password.cancel` | انصراف | Navigate `security` without commit; clear secrets and pending authorization; confirm dirty setup discard if applicable. |

### `restore` — بازیابی نسخه پشتیبان

Reference: `screens/restore.png`. فایل پشتیبان محلی را انتخاب کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `restore.file` | فایل پشتیبان | Native open dialog; read-only inspect; no mutation of source file. |
| `restore.secret` | رمز فایل (اگر رمزگذاری شده) | Masked route-specific secret; never reuse across login, restore or removal. Clear on cancel or route change. |
| `restore.secret.visibility` | Show/hide | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus loss. |
| `restore.inspect` | بررسی فایل | Validate selected file read-only in temp area; parse manifest, integrity and compatibility; show real summary or explicit error. |
| `restore.back` | بازگشت | Navigate `welcome` preserving nonsecret draft or original context; no commit. |

### `restore-review` — بازبینی نسخه پشتیبان

Reference: `screens/restore-review.png`. صحت و سازگاری نسخه پشتیبان را بررسی کنید.

| Stable ID | Label | Contract |
|---|---|---|
| `restore-review.summary` | خلاصه نمونه | Read-only actual staged values or inspected backup metadata; no passwords or keys. |
| `restore-review.ack` | بازیابی به محل جدید را تأیید می‌کنم | Explicit unchecked acknowledgement; required before destructive or final operation. |
| `restore-review.restore` | بازیابی | Require acknowledgement; safely publish as new workspace; preserve auth, route by restored account protection; failure rollback and keep original intact. |
| `restore-review.back` | بازگشت | Navigate `restore` preserving nonsecret draft or original context; no commit. |

### `cancel-setup` — لغو راه‌اندازی؟

Reference: `screens/cancel-setup.png`. اطلاعات واردشده در این جلسه ذخیره نخواهد شد.

| Stable ID | Label | Contract |
|---|---|---|
| `cancel-setup.stay` | ادامه راه‌اندازی | Dismiss confirmation and restore exact previous step without committing. |
| `cancel-setup.discard` | حذف پیش‌نویس و بازگشت | Clear staged setup and secrets, remove only owned temporary files, return welcome. |

### `dashboard` — محیط هلیوم

Reference: `screens/dashboard.png`. پیش‌نمایش مقصد پس از ورود موفق.

| Stable ID | Label | Contract |
|---|---|---|
| `dashboard.security` | تنظیمات امنیت | Navigate `security` with existing authorized context; no business mutation. |
| `dashboard.logout` | خروج از حساب | Clear session and sensitive UI; route startup policy, not hardcoded login for unprotected account. |

## Additional required dialog/state contracts (native)
These are supporting states of the above pages rather than separate artboards. Use existing CUI modal patterns.

| ID | Control | Behavior |
|---|---|---|
| security.rotate-auth.current | Current password | Masked, bounded, clear on close. |
| security.rotate-auth.verify | Verify | Reauthenticate scoped protected account; issue short-lived rotate grant; only then open recovery-key. |
| security.rotate-auth.cancel | Cancel | Clear secret; no rotation. |
| startup-error.retry | Retry | Reinspect same workspace read-only. |
| startup-error.choose | Choose workspace | Native picker; validate manifest; no overwrite. |
| startup-error.restore | Restore backup | Open restore with error origin. |
| startup-error.exit | Exit | Safe close. |
| operation-error.retry | Retry | Revalidate exact operation and idempotency key; no duplicate records. |
| operation-error.dismiss | Dismiss | Preserve valid draft; no success state. |
| shell.window-close | Close | Follow dirty/cancel and active transaction rules. |
| shell.window-minimize | Minimize | OS window only. |
| shell.window-maximize | Maximize/restore | OS window only; recompute layout. |

## Acceptance suite and implementation handoff
1. Clean install with no password creates exactly one workspace and admin, zero stock and balances, then next startup opens dashboard. Cancel at every step creates no published workspace.
2. Protected setup requires password match and recovery acknowledgement; database contains salted verifiers only. Restart shows login; invalid password stays locked; valid password enters correct workspace. Remember preference contains identifiers only.
3. Remove with incorrect password/key fails without changes; valid credential alone does not remove until explicit confirmation; cancel leaves old password valid. Successful removal disables authentication for that account only and invalidates old key. Compare hashes/counts of all financial and stock tables before/after; identical. No credential-free bypass. Repeated confirm idempotent or rejected.
4. Set password, change password, rotate key, logout and lock each use distinct handlers; old credentials fail after relevant change. Key rotation does not alter password. Test no-password and multi-user policy, disabled users and wrong workspace.
5. Inject SQLite write error, disk full, crash before publish, corrupt manifest, bad backup and incompatible schema. No overwrites or partial workspace, no false success. Restore new workspace preserves old credentials and financial records; original untouched.
6. Test all input visibility, focus, Enter/Esc, native folder/file picker cancel, RTL shaping, mixed numbers, long strings, light/dark/system, 1024×768 and high DPI. Verify labels and icons map to correct action IDs. No HTTP requests in runtime. Use ASan/UBSan and native integration tests; test RAM and startup separately, no invented benchmark.
7. Update existing UI_ACTION_MATRIX.md and ui_actions.json using supplied registry plus modal controls. Record route, widget, action ID, typed handler, service, prerequisites, actual DB effect, test ID, result and evidence. Audit all actual source controls including dynamically created ones. Missing or placeholder handlers are release blockers. Report blockers honestly.

## Suggested implementation order
Inspect repository -> isolate pre-auth shell -> implement workspace bootstrap/restore -> local auth and credential storage -> wizard screens -> login and removal -> security settings -> test state machine and database invariants -> package. Use supplied artwork locally; never replace business logic with HTML prototype. Do not remove or change existing financial features.
