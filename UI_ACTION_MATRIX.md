# Helium UI action matrix (Contract v2 + Offline Onboarding)

Inventory of all 944 named actions (825 contract/zoom + 119 onboarding) in `docs/UI-ACTION-CONTRACT-V2.md` and `docs/OFFLINE-ONBOARDING-SPEC.md`.
Counts: implemented 106, partial 838, blocked 0.
Onboarding actions are partial: stable dispatch + real handler + core service (state machine/credentials/recovery/throttling/restore covered by `tests/test_onboarding.c`), but the full per-action UI-event oracle has not been run.
Machine-readable version: `ui_actions.json` (same rows).

Status honesty: **implemented** = stable `route.action` registered in
`src/ui/action_dispatch.h` and dispatched with typed payload, or an
explicit contract removal (quotation settlement, report status selector,
login/setup overview). **partial** = a real control/handler exists in
`src/ui/main.c` but the full per-action oracle (two-record, disabled,
stale, permission, rollback, actual UI event) has not been run for that
action. Nothing is marked complete from rendering/screenshot alone.

| Action ID | Caption | Status | Handler | Payload | Test |
|---|---|---|---|---|---|
| `shell.search` | جست‌وجوی سراسری | implemented | dispatch_action | origin_route |  |
| `shell.theme` | تغییر تم | implemented | dispatch_action | origin_route |  |
| `shell.backup` | پشتیبان / shield icon | implemented | dispatch_action | origin_route |  |
| `shell.avatar` | منوی کاربر | implemented | dispatch_action | origin_route |  |
| `shell.zoom-in` | Ctrl+Plus | implemented | dispatch_action | origin_route | test_zoom |
| `shell.zoom-out` | Ctrl+Minus | implemented | dispatch_action | origin_route | test_zoom |
| `shell.zoom-reset` | Ctrl+0 | implemented | dispatch_action | origin_route | test_zoom |
| `shell.profile` | پروفایل من | implemented | dispatch_action -> user-profile (own profile; users rows open any profile for owner) | origin_route | test_core user_profiles |
| `shell.switch-business` | تغییر کسب‌وکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.lock` | قفل | implemented | dispatch_action | origin_route |  |
| `shell.logout` | خروج از حساب | implemented | dispatch_action | origin_route |  |
| `shell.notifications` | اعلان‌ها | implemented | dispatch_action | origin_route |  |
| `shell.sidebar-toggle` | جمع / باز کردن منو | implemented | dispatch_action | origin_route |  |
| `shell.breadcrumb` | مسیر صفحه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.back` | بازگشت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.minimize` | کوچک کردن | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.maximize` | بزرگ کردن / بازگرداندن | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.close` | بستن | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.dialog-close` | بستن پنجره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `shell.nav-dashboard` | نمای کلی | implemented | dispatch_action | origin_route |  |
| `shell.nav-contacts` | اشخاص | implemented | dispatch_action | origin_route |  |
| `shell.nav-sales` | فروش | implemented | dispatch_action | origin_route |  |
| `shell.nav-purchases` | خرید | implemented | dispatch_action | origin_route |  |
| `shell.nav-returns` | مرجوعی | implemented | dispatch_action | origin_route |  |
| `shell.nav-products` | کالا و خدمات | implemented | dispatch_action | origin_route |  |
| `shell.nav-inventory` | موجودی انبار | implemented | dispatch_action | origin_route |  |
| `shell.nav-warehouses` | انبارها | implemented | dispatch_action | origin_route |  |
| `shell.nav-stock-ledger` | کاردکس کالا | implemented | dispatch_action | origin_route |  |
| `shell.nav-stock-adjust` | تعدیل / رسید و حواله | implemented | dispatch_action | origin_route |  |
| `shell.nav-stock-count` | انبارگردانی | implemented | dispatch_action | origin_route |  |
| `shell.nav-stock-transfer` | انتقال انبار | implemented | dispatch_action | origin_route |  |
| `shell.nav-payments` | دریافت و پرداخت | implemented | dispatch_action | origin_route |  |
| `shell.nav-cash` | صندوق و بانک | implemented | dispatch_action | origin_route |  |
| `shell.nav-expenses` | هزینه و درآمد | implemented | dispatch_action | origin_route |  |
| `shell.nav-cheques` | چک‌ها | implemented | dispatch_action | origin_route |  |
| `shell.nav-accounts` | کدینگ حساب‌ها | implemented | dispatch_action | origin_route |  |
| `shell.nav-journal` | اسناد حسابداری | implemented | dispatch_action | origin_route |  |
| `shell.nav-reports` | گزارش‌ها | implemented | dispatch_action | origin_route |  |
| `shell.nav-settings` | تنظیمات | implemented | dispatch_action | origin_route |  |
| `shell.nav-fiscal` | دوره مالی و افتتاحیه | implemented | dispatch_action | origin_route |  |
| `shell.nav-backup` | پشتیبان‌گیری و بازیابی | implemented | dispatch_action | origin_route |  |
| `shell.nav-audit` | تاریخچه اصلاحات | implemented | dispatch_action | origin_route |  |
| `shell.nav-users` | کاربران و دسترسی | implemented | dispatch_action | origin_route |  |
| `dashboard.new-sale` | فاکتور فروش جدید / فاکتور فروش | implemented | dispatch_action | origin_route |  |
| `dashboard.new-purchase` | فاکتور خرید | implemented | dispatch_action | origin_route |  |
| `dashboard.receipt` | دریافت وجه | implemented | dispatch_action | origin_route |  |
| `dashboard.new-product` | افزودن کالا | implemented | dispatch_action | origin_route |  |
| `dashboard.return` | ثبت مرجوعی | implemented | dispatch_action | origin_route |  |
| `dashboard.net-sales` | فروش خالص | implemented | dispatch_action | origin_route |  |
| `dashboard.receivables` | طلب از مشتریان | implemented | dispatch_action | origin_route |  |
| `dashboard.payables` | بدهی تأمین‌کنندگان | implemented | dispatch_action | origin_route |  |
| `dashboard.stock-value` | ارزش موجودی | implemented | dispatch_action | origin_route |  |
| `dashboard.low-stock` | کالاهای کم‌موجودی | implemented | dispatch_action | origin_route |  |
| `dashboard.overdue` | مطالبات سررسید گذشته / مشاهده بدهکاران | implemented | dispatch_action | origin_route |  |
| `dashboard.recent-detail` | جزئیات / شماره سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `dashboard.period` | بازه زمانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `dashboard.refresh` | بازخوانی | implemented | dispatch_action | origin_route |  |
| `dashboard.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.new` | شخص جدید | implemented | dispatch_action | origin_route |  |
| `contacts.detail` | جزئیات / کد شخص / double-click | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `contacts.edit` | ویرایش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `contacts.archive` | غیرفعال کردن | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `contacts.reactivate` | فعال کردن | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `contacts.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contacts.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact.new-sale` | فاکتور جدید | implemented | dispatch_action | origin_route |  |
| `contact.new-purchase` | خرید جدید | implemented | dispatch_action | origin_route |  |
| `contact.edit` | ویرایش شخص | implemented | dispatch_action | entity_kind+entity_id |  |
| `contact.receive` | دریافت | implemented | dispatch_action | origin_route |  |
| `contact.pay` | پرداخت | implemented | dispatch_action | origin_route |  |
| `contact.return` | مرجوعی | implemented | dispatch_action | origin_route |  |
| `contact.print-statement` | چاپ صورت حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact.ledger-tab` | گردش حساب | implemented | dispatch_action | origin_route |  |
| `contact.invoices-tab` | فاکتورها | implemented | dispatch_action | origin_route | tests/test_actions.c |
| `contact.payments-tab` | پرداخت‌ها | implemented | dispatch_action | origin_route |  |
| `contact.returns-tab` | مرجوعی‌ها | implemented | dispatch_action | origin_route |  |
| `contact.info-tab` | اطلاعات | implemented | dispatch_action | origin_route |  |
| `contact.detail` | جزئیات / سند | implemented | dispatch_action | entity_kind+entity_id |  |
| `contact.export-statement` | خروجی صورت حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact.date` | بازه تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact.overview` | نمای کلی | implemented | dispatch_action | origin_route |  |
| `contact-edit.save` | ذخیره شخص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact-edit.opening` | مانده اولیه / نوع مانده | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact-edit.clear` | پاک کردن فیلدهای اختیاری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `contact-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.new` | سند جدید | implemented | dispatch_action | origin_route |  |
| `sales.detail` | جزئیات / شماره سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `sales.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `sales.correct` | اصلاح سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.duplicate` | کپی سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `sales.void` | ابطال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `sales.delete` | حذف پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `sales.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.new-quote` | پیش‌فاکتور جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.receive` | دریافت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.return` | برگشت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sales.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.new` | سند جدید | implemented | dispatch_action | origin_route |  |
| `purchases.detail` | جزئیات / شماره سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `purchases.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `purchases.correct` | اصلاح سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.duplicate` | کپی سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `purchases.void` | ابطال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `purchases.delete` | حذف پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `purchases.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.pay` | پرداخت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.return` | برگشت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchases.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.new` | سند جدید | implemented | dispatch_action | origin_route |  |
| `returns.detail` | جزئیات / شماره سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `returns.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `returns.correct` | اصلاح سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.duplicate` | کپی سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `returns.void` | ابطال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `returns.delete` | حذف پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `returns.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.source` | سند مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.refund` | استرداد وجه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `returns.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.add-line` | افزودن ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.remove-line` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.qty` | تعداد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.price` | قیمت واحد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.party` | مشتری / طرف حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.new-party` | شخص جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.warehouse` | انبار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.number` | شماره سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.discount` | تخفیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.tax` | مالیات درصد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.notes` | توضیحات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.preview` | پیش‌نمایش چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.primary` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.settlement` | روش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.amount` | مبلغ پرداخت / دریافت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.due` | سررسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `sale-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.add-line` | افزودن ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.remove-line` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.qty` | تعداد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.price` | قیمت واحد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.party` | تأمین‌کننده | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.new-party` | شخص جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.warehouse` | انبار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.number` | شماره سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.discount` | تخفیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.tax` | مالیات درصد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.notes` | توضیحات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.preview` | پیش‌نمایش چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.primary` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.settlement` | روش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.amount` | مبلغ پرداخت / دریافت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.due` | سررسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.freight` | هزینه حمل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `purchase-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.add-line` | افزودن ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.remove-line` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.qty` | تعداد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.price` | قیمت واحد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.party` | مشتری / طرف حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.new-party` | شخص جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.warehouse` | انبار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.number` | شماره سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.discount` | تخفیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.tax` | مالیات درصد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.notes` | توضیحات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.preview` | پیش‌نمایش چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.primary` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.settlement` | روش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.amount` | مبلغ پرداخت / دریافت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.due` | سررسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.source` | فاکتور مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.type` | نوع مرجوعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.return-all` | برگشت همه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.reason` | علت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.open-source` | مشاهده سند مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `return-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.add-line` | افزودن ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.remove-line` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.qty` | تعداد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.price` | قیمت واحد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.party` | مشتری / طرف حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.new-party` | شخص جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.warehouse` | انبار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.number` | شماره سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.discount` | تخفیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.tax` | مالیات درصد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.notes` | توضیحات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.preview` | پیش‌نمایش چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.primary` | ذخیره پیش‌فاکتور | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.convert` | تبدیل به فروش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.duplicate` | کپی | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `quotation.expire` | انقضا / لغو پیش‌فاکتور | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.validity` | اعتبار تا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.settlement-hidden` | تسویه | implemented | dispatch_action | origin_route |  |
| `quotation.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `quotation.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `invoice-view.correct` | اصلاح سند | implemented | dispatch_action | origin_route |  |
| `invoice-view.return` | مرجوعی | implemented | dispatch_action | origin_route |  |
| `invoice-view.print` | چاپ | implemented | dispatch_action | origin_route |  |
| `invoice-view.history` | تاریخچه | implemented | dispatch_action | origin_route |  |
| `invoice-view.void` | ابطال سند | implemented | dispatch_action | entity_kind+entity_id |  |
| `invoice-view.settle` | دریافت / پرداخت / استرداد | implemented | dispatch_action | entity_kind+entity_id |  |
| `invoice-view.source` | سند مبدأ | implemented | dispatch_action | origin_route |  |
| `invoice-view.related` | اسناد مرتبط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `invoice-view.line-detail` | جزئیات ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `invoice-view.duplicate` | کپی | implemented | dispatch_action | entity_kind+entity_id |  |
| `invoice-view.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `invoice-view.delete` | حذف پیش‌نویس | implemented | dispatch_action | entity_kind+entity_id |  |
| `invoice-view.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.new` | کالای جدید | implemented | dispatch_action | origin_route |  |
| `products.detail` | جزئیات / کد کالا | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `products.edit` | ویرایش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `products.kardex` | کاردکس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id | tests/test_actions.c |
| `products.purchase` | خرید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.sale` | فروش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.archive` | غیرفعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `products.reactivate` | فعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `products.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `products.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.save` | ذخیره کالا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.category` | دسته / مدیریت دسته | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.unit` | واحد / مدیریت واحد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.barcode-add` | افزودن بارکد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.barcode-remove` | حذف بارکد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.image-select` | انتخاب تصویر | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.image-remove` | حذف تصویر | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.opening` | موجودی اولیه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.kardex` | کاردکس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `product-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `product-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.adjust` | تعدیل موجودی | implemented | dispatch_action | origin_route |  |
| `inventory.purchase` | خرید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.count` | انبارگردانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.transfer` | انتقال انبار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.detail` | جزئیات / کاردکس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `inventory.refresh` | بازخوانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `inventory.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.new` | انبار جدید | implemented | dispatch_action | origin_route |  |
| `warehouses.edit` | ویرایش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `warehouses.detail` | جزئیات / مشاهده موجودی | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `warehouses.transfer` | انتقال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.archive` | غیرفعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `warehouses.reactivate` | فعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `warehouses.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `warehouses.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.detail` | جزئیات / سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `stock-ledger.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.product` | کالا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.warehouse` | انبار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.movement-type` | نوع گردش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.apply` | اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-ledger.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.add` | افزودن کالا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.remove` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.line-detail` | جزئیات ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.warehouse` | انبار مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.reason` | دلیل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.preview` | پیش‌نمایش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.post` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.qty` | تعداد واقعی / انتقال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.operation` | نوع ورود / خروج | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-adjust.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.add` | افزودن کالا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.remove` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.line-detail` | جزئیات ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.warehouse` | انبار مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.reason` | دلیل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.preview` | پیش‌نمایش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.post` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.qty` | تعداد واقعی / انتقال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.load` | بارگذاری کالاها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.uncounted` | شمارش نشده / بازنشانی ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.print-count` | چاپ برگه شمارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-count.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.add` | افزودن کالا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.remove` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.line-detail` | جزئیات ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.warehouse` | انبار مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.reason` | دلیل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.preview` | پیش‌نمایش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.post` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.qty` | تعداد واقعی / انتقال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.destination` | انبار مقصد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `stock-transfer.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.new` | دریافت / پرداخت جدید | implemented | dispatch_action | origin_route |  |
| `payments.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `payments.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `payments.correct` | اصلاح | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.void` | ابطال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `payments.print` | چاپ رسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.invoice` | فاکتور مرتبط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payments.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.direction` | نوع سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.party` | شخص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.amount` | مبلغ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.method` | روش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.reference` | شماره پیگیری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.invoice` | فاکتور مرتبط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.allocate` | تخصیص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.auto` | تخصیص خودکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.clear` | پاک کردن تخصیص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.post` | ثبت سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.print` | چاپ رسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.new` | حساب جدید | implemented | dispatch_action | origin_route | tests/test_actions.c |
| `cash.detail` | جزئیات / نام حساب | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `cash.edit` | ویرایش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `cash.transfer` | انتقال وجه | implemented | dispatch_action | origin_route | tests/test_actions.c |
| `cash.receive` | دریافت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.pay` | پرداخت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.reconcile` | مغایرت‌گیری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.archive` | غیرفعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `cash.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.source` | مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.destination` | مقصد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.amount` | مبلغ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.date` | تاریخ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.fee` | کارمزد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.preview` | پیش‌نمایش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.post` | ثبت انتقال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-transfer.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.new` | ثبت هزینه / درآمد | implemented | dispatch_action | origin_route |  |
| `expenses.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `expenses.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `expenses.correct` | اصلاح | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.void` | ابطال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `expenses.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expenses.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.type` | نوع | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.category` | دسته | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.amount` | مبلغ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.party` | طرف حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.mode` | نقدی / تعهدی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.attach` | پیوست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.remove-attachment` | حذف پیوست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.post` | ثبت سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `expense-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.new` | چک جدید | implemented | dispatch_action | origin_route |  |
| `cheques.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `cheques.deposit` | واگذاری به بانک | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.clear` | وصول | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.bounce` | برگشت چک | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.cancel-cheque` | لغو چک | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheques.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.direction` | نوع | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.party` | شخص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.number` | شماره چک | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.bank` | بانک | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.amount` | مبلغ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.due` | سررسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.status` | وضعیت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.invoice` | فاکتور مرتبط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.open-invoice` | مشاهده فاکتور | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.register` | ذخیره چک | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.new` | حساب جدید | implemented | dispatch_action | origin_route |  |
| `accounts.child` | زیرحساب جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.edit` | ویرایش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `accounts.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `accounts.ledger` | دفتر حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.expand` | باز کردن درخت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.collapse` | بستن درخت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.archive` | غیرفعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `accounts.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `accounts.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.new` | سند دستی | implemented | dispatch_action | origin_route |  |
| `journal.detail` | جزئیات / شماره سند | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id | tests/test_actions.c |
| `journal.source` | سند مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.edit` | ویرایش پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `journal.reverse` | سند معکوس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.add` | افزودن ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.remove` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.line-detail` | جزئیات ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.party` | طرف حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.debit` | بدهکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.credit` | بستانکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.calculate` | محاسبه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.save-draft` | ذخیره پیش‌نویس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.post` | ثبت قطعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.print` | پیش‌نمایش چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-edit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.export-report` | خروجی گزارش | implemented | dispatch_action | origin_route |  |
| `reports.search` | جست‌وجوی گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-contacts` | بدهکاران و بستانکاران | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-sales` | گزارش خرید و فروش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-stock` | ارزش موجودی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-profit` | سود و زیان | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-balance` | ترازنامه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-trial` | تراز آزمایشی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-ledger` | دفتر کل و معین | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-cash` | گردش نقدینگی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `reports.tile-report-returns` | گزارش مرجوعی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-contacts.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-contacts.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-contacts.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-sales.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-sales.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-sales.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-stock.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-stock.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-stock.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-profit.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-profit.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-profit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-balance.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-balance.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-balance.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-trial.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-trial.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-trial.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-ledger.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-ledger.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-ledger.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-cash.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-cash.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-cash.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.filters` | فیلترهای گزارش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.run` | نمایش گزارش / اعمال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.reset` | بازنشانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `report-returns.print-export` | چاپ / خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.search-results` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `report-returns.status-selector` | همه وضعیت‌ها | implemented | dispatch_action | origin_route |  |
| `report-returns.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.save` | ذخیره تنظیمات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.appearance` | ظاهر برنامه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.preview-theme` | تغییر پوسته پیش‌نمایش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.backup` | پشتیبان‌گیری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.fiscal` | دوره مالی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.users` | کاربران | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.logo` | انتخاب لوگو | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.numbering` | شماره فاکتور بعدی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.reset` | بازنشانی بخش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.about` | درباره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `settings.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.new` | سال مالی جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.save` | ذخیره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.opening` | مانده افتتاحیه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.validate` | اعتبارسنجی افتتاحیه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.post-opening` | ثبت افتتاحیه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.close` | بستن دوره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.reopen` | بازگشایی دوره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `fiscal.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.new` | پشتیبان جدید | implemented | dispatch_action | origin_route |  |
| `backup.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `backup.folder` | انتخاب پوشه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.verify` | بررسی سلامت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.restore` | بازیابی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.open-folder` | باز کردن پوشه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.delete` | حذف پشتیبان | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `backup.schedule` | زمان‌بندی و نگهداری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.export-log` | خروجی گزارش پشتیبان | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `backup.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `audit.source` | مشاهده سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.refresh` | بازخوانی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `audit.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.new` | کاربر جدید | implemented | dispatch_action | origin_route |  |
| `users.detail` | جزئیات | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `users.edit` | ویرایش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `users.role` | نقش و دسترسی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.reset-password` | بازنشانی رمز | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.disable` | غیرفعال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.enable` | فعال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.audit` | فعالیت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.search` | جست‌وجو در فهرست | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.filter` | همه وضعیت‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.clear-filters` | پاک کردن فیلترها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.sort` | مرتب‌سازی ستون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.page-prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.page-next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `users.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.source` | انتخاب سند | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.paper` | اندازه کاغذ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.orientation` | جهت صفحه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.margins` | حاشیه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.printer` | چاپگر | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.zoom` | بزرگ‌نمایی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.prev` | صفحه قبل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.next` | صفحه بعد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.logo` | نمایش لوگو | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.notes` | نمایش توضیحات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.signature` | محل امضا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.print` | چاپ / چاپ پیش‌نمایش | implemented | dispatch_action | origin_route |  |
| `print.pdf` | ذخیره PDF | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.line-detail` | جزئیات ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `print.overview` | نمای کلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.browse` | انتخاب مسیر | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.next` | بعدی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.back-step` | قبلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.create` | شروع کار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.restore` | بازیابی نسخه قبلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `setup.overview-hidden` | نمای کلی | implemented | dispatch_action | origin_route |  |
| `login.business` | کسب‌وکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.username` | نام کاربری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.password` | رمز عبور | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.show` | نمایش / مخفی کردن رمز | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.login` | ورود | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.create` | ایجاد کسب‌وکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.restore` | بازیابی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.exit` | خروج | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.language` | زبان | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `login.overview-hidden` | نمای کلی | implemented | dispatch_action | origin_route |  |
| `appearance.theme` | پوسته | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.accent` | رنگ اصلی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.font` | فونت رابط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.table-font` | فونت جدول | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.font-size` | اندازه فونت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.table-size` | اندازه فونت جدول | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.icon-size` | اندازه آیکون | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.zoom` | بزرگ‌نمایی (Zoom) ۵۰–۲۰۰٪ | partial | main.c (see FEATURE_MATRIX) | origin_route | test_zoom |
| `appearance.density` | تراکم | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.radius` | گردی گوشه‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.sidebar-mode` | نوار کناری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.sidebar-width` | عرض نوار کناری | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.zebra` | رنگ متناوب ردیف‌ها | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.grid` | خطوط جدول | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.header-contrast` | کنتراست سربرگ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.row-height` | ارتفاع ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.motion` | انیمیشن | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.reduced-motion` | کاهش حرکت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.speed` | سرعت انیمیشن | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.contrast` | کنتراست بالا | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.language` | زبان | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.direction` | جهت رابط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.digits` | اعداد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.grouping` | جداکننده اعداد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.preview` | پیش‌نمایش زنده | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.apply` | اعمال | implemented | dispatch_action | origin_route |  |
| `appearance.save-close` | ذخیره و بستن | implemented | dispatch_action | origin_route |  |
| `appearance.cancel` | انصراف | implemented | dispatch_action | origin_route |  |
| `appearance.reset` | بازنشانی پیش‌فرض | implemented | dispatch_action | origin_route |  |
| `appearance.export` | خروجی تم | implemented | dispatch_action | origin_route |  |
| `appearance.import` | ورود تم | implemented | dispatch_action | origin_route |  |
| `appearance.font-size-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.font-size-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.table-size-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.table-size-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.icon-size-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.icon-size-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.zoom-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route | test_zoom |
| `appearance.zoom-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route | test_zoom |
| `appearance.zoom-preset` | ۷۵٪–۲۰۰٪ | partial | main.c (see FEATURE_MATRIX) | origin_route | test_zoom |
| `appearance.radius-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.radius-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.sidebar-width-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.sidebar-width-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.row-height-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.row-height-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.speed-minus` | − | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `appearance.speed-plus` | + | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-product.search` | جست‌وجو / بارکد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-product.select` | انتخاب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-product.new` | کالای جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-product.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-contact.search` | جست‌وجو | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-contact.select` | انتخاب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-contact.new` | شخص جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `picker-contact.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `master-dialog.save` | ذخیره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `master-dialog.archive` | غیرفعال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `master-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `correction-dialog.reason` | دلیل اصلاح | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `correction-dialog.preview` | پیش‌نمایش آثار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `correction-dialog.confirm` | تأیید اصلاح | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `correction-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `void-dialog.reason` | دلیل ابطال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `void-dialog.preview` | پیش‌نمایش ابطال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `void-dialog.confirm` | تأیید ابطال | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `void-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `allocation-dialog.amount` | مبلغ تخصیص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `allocation-dialog.auto` | تخصیص خودکار | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `allocation-dialog.clear` | پاک کردن | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `allocation-dialog.confirm` | تأیید تخصیص | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `allocation-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `export-dialog.format` | فرمت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `export-dialog.path` | مسیر | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `export-dialog.scope` | محدوده | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `export-dialog.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `export-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-transition.date` | تاریخ عملیات | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-transition.account` | حساب | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-transition.reason` | دلیل | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-transition.preview` | پیش‌نمایش | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-transition.confirm` | تأیید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cheque-transition.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `role-dialog.permission` | مجوز | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `role-dialog.save` | ذخیره | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `role-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `password-dialog.password` | رمز جدید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `password-dialog.save` | تغییر رمز | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `password-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `opening-dialog.add` | افزودن ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `opening-dialog.remove` | حذف ردیف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `opening-dialog.validate` | اعتبارسنجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `opening-dialog.post` | ثبت افتتاحیه | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `opening-dialog.cancel` | انصراف | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-detail.source` | سند مبدأ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-detail.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-detail.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-detail.reverse` | سند معکوس | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `journal-detail.back` | بازگشت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-detail.invoice` | فاکتور مرتبط | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-detail.print` | چاپ رسید | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-detail.correct` | اصلاح | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `payment-detail.void` | ابطال | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `payment-detail.back` | بازگشت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-detail.detail` | جزئیات گردش | partial | main.c (see FEATURE_MATRIX) | entity_kind+entity_id |  |
| `cash-detail.export` | خروجی | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-detail.print` | چاپ | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `cash-detail.back` | بازگشت | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `confirm-dialog.confirm` | تأیید | implemented | dispatch_action | origin_route |  |
| `confirm-dialog.cancel` | انصراف | implemented | dispatch_action | origin_route |  |
| `confirm-dialog.retry` | تلاش مجدد | partial | main.c (see FEATURE_MATRIX) | origin_route |  |
| `welcome.new` | Start clean in-memory setup draft; do not create database yet. Navigate business. | partial | ob_action | origin_route | test_onboarding (core) |
| `welcome.restore` | Open restore flow with origin welcome; do not create workspace. | partial | ob_action | origin_route | test_onboarding (core) |
| `welcome.exit` | Close application safely; no database or credential mutation; confirm only if unsaved work exists. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.name` | Trim, require nonempty if marked required, UTF-8 bounded; preserve original display spelling. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.owner` | Optional owner display name; no authentication effect. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.tax` | Optional identifier as string; preserve leading zeros; no online verification. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.phone` | Optional telephone string; no SMS. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.address` | Optional multiline Unicode address. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.next` | Validate this step, retain staged nonsecret values, navigate `fiscal`; invalid stays on page and focuses first | partial | ob_action | origin_route | test_onboarding (core) |
| `business.back` | Navigate `welcome` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `business.cancel` | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard i | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.start` | Required valid canonical date; display using selected calendar. | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.end` | Required date not before start; reject overlapping fiscal periods. | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.currency` | Persist ISO base currency; never silently convert ledger values. | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.display` | Presentation only; تومان allowed for IRR, otherwise base unit; exact conversion. | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.calendar` | Display preference only, store canonical date. | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.next` | Validate this step, retain staged nonsecret values, navigate `warehouse`; invalid stays on page and focuses fi | partial | ob_action | origin_route | test_onboarding (core) |
| `fiscal.back` | Navigate `business` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `warehouse.warehouse` | Required unique nonempty warehouse name; create zero stock. | partial | ob_action | origin_route | test_onboarding (core) |
| `warehouse.cash` | Required unique cash account name; create zero balance. | partial | ob_action | origin_route | test_onboarding (core) |
| `warehouse.next` | Validate this step, retain staged nonsecret values, navigate `admin`; invalid stays on page and focuses first  | partial | ob_action | origin_route | test_onboarding (core) |
| `warehouse.back` | Navigate `fiscal` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `warehouse.cancel` | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard i | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.name` | Required display name for local administrator; separate from unique login ID. | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.username` | Normalize consistently for lookup; nonempty, unique per workspace; do not alter password. | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.mode` | Toggle password fields; no-password clears both secrets and suppresses recovery step. | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.password` | Masked secret; verify or stage according to route; do not log or retain on navigation. Clear on cancel or rout | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.password.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.confirm` | Must match new password exactly; no trimming. Clear on cancel or route change. | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.confirm.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.next` | Validate account and mode. If protected require matching strong password; generate key and navigate recovery-k | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.back` | Navigate `warehouse` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `admin.cancel` | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard i | partial | ob_action | origin_route | test_onboarding (core) |
| `recovery-key.key` | Read-only one-time generated key; mockup value is not valid. | partial | ob_action | origin_route | test_onboarding (core) |
| `recovery-key.ack` | Explicit unchecked acknowledgement; required before destructive or final operation. | partial | ob_action | origin_route | test_onboarding (core) |
| `recovery-key.copy` | Copy currently generated key only after explicit click; warn clipboard exposure; never copy demo value. | partial | ob_action | origin_route | test_onboarding (core) |
| `recovery-key.save` | Open native save dialog, write key to selected new file with restrictive permissions; no overwrite without con | partial | ob_action | origin_route | test_onboarding (core) |
| `recovery-key.next` | Require acknowledgement; setup context goes backup; security set/rotate context commits verifier transaction t | partial | ob_action | origin_route | test_onboarding (core) |
| `recovery-key.back` | Return to admin during setup or originating security form; discard staged key if abandoning flow. | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.path` | Canonical writable directory; validate permissions and free space; do not overwrite unrelated files. | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.auto` | Schedule backup while app is running; missed job on next launch; never promise background backup while closed. | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.theme` | Stage light/dark/system preference; preview immediately; persist after setup. | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.language` | Stage fa/en, apply direction and translations; persist on commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.browse` | Native folder picker; cancel preserves old path; selection stages path only. | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.next` | Validate this step, retain staged nonsecret values, navigate `review`; invalid stays on page and focuses first | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.back` | Return recovery-key if protected setup, otherwise admin; if key was discarded generate fresh key and require a | partial | ob_action | origin_route | test_onboarding (core) |
| `backup.cancel` | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard i | partial | ob_action | origin_route | test_onboarding (core) |
| `review.summary` | Read-only actual staged values or inspected backup metadata; no passwords or keys. | partial | ob_action | origin_route | test_onboarding (core) |
| `review.ack` | Explicit unchecked acknowledgement; required before destructive or final operation. | partial | ob_action | origin_route | test_onboarding (core) |
| `review.create` | Require acknowledgement and revalidate entire draft; atomic workspace creation; success only after commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `review.back` | Navigate `backup` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `review.cancel` | Navigate `cancel-setup` without commit; clear secrets and pending authorization; confirm dirty setup discard i | partial | ob_action | origin_route | test_onboarding (core) |
| `success.start` | Enter dashboard using newly authorized setup session; never bypass existing workspace login. | partial | ob_action | origin_route | test_onboarding (core) |
| `login.password.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `login.remember` | Persist only selected workspace/user identifiers after successful login; unchecked clears previous preference. | partial | ob_action | origin_route | test_onboarding (core) |
| `login.submit` | Authenticate selected workspace/account; throttle failures; success creates session and routes dashboard; fail | partial | ob_action | origin_route | test_onboarding (core) |
| `login.remove` | Open scoped local password removal with account selection preserved; no deletion yet. | partial | ob_action | origin_route | test_onboarding (core) |
| `login-error.username` | Normalize consistently for lookup; nonempty, unique per workspace; do not alter password. | partial | ob_action | origin_route | test_onboarding (core) |
| `login-error.password` | Masked secret; verify or stage according to route; do not log or retain on navigation. Clear on cancel or rout | partial | ob_action | origin_route | test_onboarding (core) |
| `login-error.password.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `login-error.retry` | Return login with username/business retained, secret cleared; throttle still enforced. | partial | ob_action | origin_route | test_onboarding (core) |
| `login-error.remove` | Open local removal for selected account; no auth bypass. | partial | ob_action | origin_route | test_onboarding (core) |
| `remove-password.method` | Switch between current password and local emergency key, clear old secret and reset throttle context safely. | partial | ob_action | origin_route | test_onboarding (core) |
| `remove-password.secret` | Masked route-specific secret; never reuse across login, restore or removal. Clear on cancel or route change. | partial | ob_action | origin_route | test_onboarding (core) |
| `remove-password.secret.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `remove-password.verify` | Verify chosen credential; create short-lived one-shot removal authorization; route confirm-remove only on succ | partial | ob_action | origin_route | test_onboarding (core) |
| `remove-password.cancel` | Destroy pending authorization and secret; return origin (login or security). | partial | ob_action | origin_route | test_onboarding (core) |
| `confirm-remove.ack` | Explicit unchecked acknowledgement; required before destructive or final operation. | partial | ob_action | origin_route | test_onboarding (core) |
| `confirm-remove.remove` | Require acknowledgement and valid authorization; atomic removal of verifier and key, audit without secrets; re | partial | ob_action | origin_route | test_onboarding (core) |
| `confirm-remove.cancel` | Destroy authorization; preserve old protection; return origin. | partial | ob_action | origin_route | test_onboarding (core) |
| `removed.continue` | Apply normal startup policy: single unprotected account dashboard, multiuser no-password selection; do not aut | partial | ob_action | origin_route | test_onboarding (core) |
| `no-password.user` | Select accessible unprotected local account by ID; reject protected or disabled account. | partial | ob_action | origin_route | test_onboarding (core) |
| `no-password.continue` | Validate account enabled and unprotected; enforce workspace policy; start session. | partial | ob_action | origin_route | test_onboarding (core) |
| `no-password.exit` | Close application safely; no database or credential mutation; confirm only if unsaved work exists. | partial | ob_action | origin_route | test_onboarding (core) |
| `security.set` | Only for authorized unprotected account; open set-password. | partial | ob_action | origin_route | test_onboarding (core) |
| `security.change` | Only for protected current account; open change-password. | partial | ob_action | origin_route | test_onboarding (core) |
| `security.remove` | Open removal with current account and origin security; require reauthentication. | partial | ob_action | origin_route | test_onboarding (core) |
| `security.rotate` | Protected account only; require current password reauthentication dialog, generate new key; commit only after  | partial | ob_action | origin_route | test_onboarding (core) |
| `security.lock` | Protected account only; clear session and secrets then login; disabled when unprotected. | partial | ob_action | origin_route | test_onboarding (core) |
| `security.back` | Navigate `dashboard` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `set-password.new` | New password: enforce reasonable length (e.g. 12–128 characters), allow paste, no arbitrary composition rules. | partial | ob_action | origin_route | test_onboarding (core) |
| `set-password.new.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `set-password.confirm` | Must match new password exactly; no trimming. Clear on cancel or route change. | partial | ob_action | origin_route | test_onboarding (core) |
| `set-password.confirm.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `set-password.save` | Validate new and confirmation, require authenticated current account; stage verifier, generate recovery key; c | partial | ob_action | origin_route | test_onboarding (core) |
| `set-password.cancel` | Navigate `security` without commit; clear secrets and pending authorization; confirm dirty setup discard if ap | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.current` | Verify current password before any change. Clear on cancel or route change. | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.current.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.new` | New password: enforce reasonable length (e.g. 12–128 characters), allow paste, no arbitrary composition rules. | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.new.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.confirm` | Must match new password exactly; no trimming. Clear on cancel or route change. | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.confirm.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.save` | Verify current password; validate new/confirmation; atomic replace verifier, revoke sessions; retain recovery  | partial | ob_action | origin_route | test_onboarding (core) |
| `change-password.cancel` | Navigate `security` without commit; clear secrets and pending authorization; confirm dirty setup discard if ap | partial | ob_action | origin_route | test_onboarding (core) |
| `restore.file` | Native open dialog; read-only inspect; no mutation of source file. | partial | ob_action | origin_route | test_onboarding (core) |
| `restore.secret` | Masked route-specific secret; never reuse across login, restore or removal. Clear on cancel or route change. | partial | ob_action | origin_route | test_onboarding (core) |
| `restore.secret.visibility` | Toggle visibility of this exact field only; no value change, logging, submit or navigation; reset on focus los | partial | ob_action | origin_route | test_onboarding (core) |
| `restore.inspect` | Validate selected file read-only in temp area; parse manifest, integrity and compatibility; show real summary  | partial | ob_action | origin_route | test_onboarding (core) |
| `restore.back` | Navigate `welcome` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `restore-review.summary` | Read-only actual staged values or inspected backup metadata; no passwords or keys. | partial | ob_action | origin_route | test_onboarding (core) |
| `restore-review.ack` | Explicit unchecked acknowledgement; required before destructive or final operation. | partial | ob_action | origin_route | test_onboarding (core) |
| `restore-review.restore` | Require acknowledgement; safely publish as new workspace; preserve auth, route by restored account protection; | partial | ob_action | origin_route | test_onboarding (core) |
| `restore-review.back` | Navigate `restore` preserving nonsecret draft or original context; no commit. | partial | ob_action | origin_route | test_onboarding (core) |
| `cancel-setup.stay` | Dismiss confirmation and restore exact previous step without committing. | partial | ob_action | origin_route | test_onboarding (core) |
| `cancel-setup.discard` | Clear staged setup and secrets, remove only owned temporary files, return welcome. | partial | ob_action | origin_route | test_onboarding (core) |
| `dashboard.security` | Navigate `security` with existing authorized context; no business mutation. | partial | ob_action | origin_route | test_onboarding (core) |
| `dashboard.logout` | Clear session and sensitive UI; route startup policy, not hardcoded login for unprotected account. | partial | ob_action | origin_route | test_onboarding (core) |
| `security.rotate-auth.current` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `security.rotate-auth.verify` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `security.rotate-auth.cancel` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `startup-error.retry` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `startup-error.choose` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `startup-error.restore` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `startup-error.exit` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `operation-error.retry` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `operation-error.dismiss` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `shell.window-close` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `shell.window-minimize` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
| `shell.window-maximize` | Onboarding spec modal/state control | partial | ob_action | origin_route | test_onboarding (core) |
