# Helium — Exhaustive UI Action Contract / Coding Agent Handoff

**Revision 2.0 — December 2026 | C11 + CUI + SQLite | Windows/Linux | Offline-first**

## 0. Read this first

This is a corrective implementation contract, not a new visual design. It supersedes ambiguous action routing in the earlier Ledger design kit and Helium functional UI specification. Preserve Helium branding, native CUI layout, Persian/English support and working features. Source inventory: `Ledger-CUI-Design-Kit.zip` (`pages.js`, `app.js`, `index.html`) and `Helium-Functional-UI-Specification.md`. All 49 original routes plus Appearance are covered. The actual current C repository/executable was not supplied, so the agent must inventory additional implementation-only controls before claiming full coverage. Supporting dialogs and extra controls below are normative additions; not all appeared in the original screenshots.

### Mandatory dispatch architecture

- Every actionable widget (button, icon, menu item, hyperlink, row action, tab, picker, keyboard shortcut, context menu) must use a stable `route.action` identifier, with typed payload `{business_id, entity_kind, entity_id, expected_revision, origin_route, draft_id, line_id, scope, idempotency_key}` as applicable. Never dispatch by translated caption, icon, row index, generic `on_click`, or a default route. Repeated row controls use stable entity IDs. Numeric steppers are separate IDs. Multiple presentations of the same command on the same page may share a handler only when the payload and intent are identical. A shared service is fine; a shared ambiguous callback is not.
- Each row below specifies the action contract. The full ID is the route heading plus the local ID. `route.action` must map to exactly one typed handler; implement in C using a registry or explicit switch with no silent default. A missing handler is a development assertion and release blocker. Do not use prototype `data-demo` callbacks, sample toasts or fake success.
- Navigation or preview changes UI state only. Form inputs stage draft changes. Save draft changes draft storage only. Master/configuration saves affect metadata only. Posting/correction/void must use service permissions, exact checked integer/fixed-point arithmetic, SQLite transaction, unique operation key, source links and audit. Success after commit only; on failure rollback all, preserve input, explain cause and provide retry. Disable during in-flight action and reject stale version/selection. Never do writes during CUI redraw.
- Unless explicitly stated otherwise, row actions require one selected accessible record; no selection means disabled with tooltip. All write actions require permission and relevant valid fields; posted changes require open period and dependency checks. Cancel/Esc/close never commits. A dirty navigation guard offers Stay/Discard/Save draft where applicable; no implicit post. Destructive confirmations default to Cancel. For read-only operations report real OS/database errors and preserve context.
- Every control row includes an acceptance oracle: execute with two distinct records/drafts when applicable; verify exact effect described and assert that sibling actions did not fire. Test disabled state, stale record, permission failure, repeated click and rollback for mutation. For inputs check min/max, invalid text and persistence policy. For navigation assert target route AND payload, not just title. For export inspect file content. For print inspect submitted snapshot. For removed/hidden controls assert they are absent or noninteractive with explanatory tooltip. No test may merely assert a click or toast.

### Confirmed design-kit defects to repair

| Original control | Defect in prototype | Required correction |
|---|---|---|
| cash / حساب جدید | `next.cash = cash-transfer` | Create cash/bank master record; transfer is separate. |
| invoice-view / اصلاح سند | hardwired `sale-edit` | Dispatch by actual sale/purchase/return type and revision. |
| contact tabs | links to global sales/payments/returns | Stay in contact scope; no loss of contact ID. |
| contact ledger row details | hardwired invoice-view | Dispatch actual source type including payments and journals. |
| journal row details | hardwired journal-edit | Read-only journal detail; generated entries never directly edited. |
| products row details | hardwired stock-ledger | Product detail and Kardex are distinct explicit actions. |
| generic table Details | `data-demo` placeholder on many routes | Typed record-specific detail; stock/journal draft rows edit line, report rows drill down, print has no action column. |
| generic list status selector | same posted/draft options everywhere | Domain-specific filters; remove meaningless selector on reports. |
| quotation | reused invoice settlement fields | Remove payment controls; quotation has no financial/inventory effect. |
| stock pages | same source/destination/type inputs | Separate adjustment, count and transfer semantics. |
| top shield icon | actually navigates to backup | Label Backup; lock/security must be separate. |
| global search | filters sidebar labels only | Actual typed entity/command search. |
| cheque status | editable generic dropdown | Derived from explicit lifecycle transitions. |
| login/setup | generic Overview link and application shell | Hide authenticated navigation until login. |
| print table | generic Details buttons | Remove all action columns from printed output. |
| prototype buttons | generic demo dialog | Replace with real service/route or mark blocked, never fake success. |

## 1. Financial action invariants

- Sales, purchases, returns, stock adjustments, treasury and accounting operations are distinct commands. Posted documents are immutable; controlled corrections use reversal/replacement and retain history. Real return is not correction. Never delete posted rows physically. Draft and quote have no financial or stock effects.
- Inventory quantities and values come from signed movements; contact balances from posted journal lines; settlement from allocation ledger. Moving weighted-average per product/warehouse, original sale cost for sales returns, deterministic purchase-return variance. No negative stock, excess return or unbalanced journal. Backdated change must be safely recosted/reconciled in open periods or rejected. No mutation of closed-period history. Transfers conserve total quantity/value. Services do not move stock.
- Partial settlements and overpayments are not the same as returns. Keep gross AR/AP and credits/advances visible; do not silently net open invoices. Refund separate cash event. Reconcile after every post/void/correction. Exact arithmetic and deterministic rounding; monetary canonical storage independent of appearance/locale.

## 2. Route contracts

Each row is independently addressable. Persian captions are visual labels; IDs are English and immutable. For each route the earlier field definitions/rules are reproduced as reference, but the action table controls routing when there is a conflict.

### 2.1 `shell` — shell
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `search` | جست‌وجوی سراسری | Search permitted contacts, products, documents and commands; typed result ID; Enter opens selected result, Esc dismisses. |
| `theme` | تغییر تم | Toggle effective light/dark and persist current user preference; if System active switch to explicit opposite. Not backup/security. |
| `backup` | پشتیبان / shield icon | Open backup route; tooltip must say Backup, never lock or security. |
| `avatar` | منوی کاربر | Open user menu; no financial write. |
| `profile` | پروفایل | Open current user profile, no other user selection. |
| `switch-business` | تغییر کسب‌وکار | Dirty guard; close current DB/session and require authorized login to target. |
| `lock` | قفل | Lock current session; require password to resume. |
| `logout` | خروج از حساب | Dirty guard then invalidate session and return login. |
| `notifications` | اعلان‌ها | Show real low-stock and due alerts; each row opens exact filtered source. |
| `sidebar-toggle` | جمع / باز کردن منو | Toggle width, persist user preference. |
| `breadcrumb` | مسیر صفحه | Navigate to real parent with dirty guard. |
| `back` | بازگشت | Pop origin with filters/selection preserved. |
| `minimize` | کوچک کردن | Native window minimize. |
| `maximize` | بزرگ کردن / بازگرداندن | Toggle native maximized state. |
| `close` | بستن | Dirty guard, finish or safely cancel active writes, close native app. |
| `dialog-close` | بستن پنجره | Dismiss read-only dialog; for dirty/destructive dialog treat as Cancel, never Confirm. |
| `nav-dashboard` | نمای کلی | Open dashboard; authorize and dirty guard; preserve route context, no posting. |
| `nav-contacts` | اشخاص | Open contacts; authorize and dirty guard; preserve route context, no posting. |
| `nav-sales` | فروش | Open sales; authorize and dirty guard; preserve route context, no posting. |
| `nav-purchases` | خرید | Open purchases; authorize and dirty guard; preserve route context, no posting. |
| `nav-returns` | مرجوعی | Open returns; authorize and dirty guard; preserve route context, no posting. |
| `nav-products` | کالا و خدمات | Open products; authorize and dirty guard; preserve route context, no posting. |
| `nav-inventory` | موجودی انبار | Open inventory; authorize and dirty guard; preserve route context, no posting. |
| `nav-warehouses` | انبارها | Open warehouses; authorize and dirty guard; preserve route context, no posting. |
| `nav-stock-ledger` | کاردکس کالا | Open stock-ledger; authorize and dirty guard; preserve route context, no posting. |
| `nav-stock-adjust` | تعدیل / رسید و حواله | Open stock-adjust; authorize and dirty guard; preserve route context, no posting. |
| `nav-stock-count` | انبارگردانی | Open stock-count; authorize and dirty guard; preserve route context, no posting. |
| `nav-stock-transfer` | انتقال انبار | Open stock-transfer; authorize and dirty guard; preserve route context, no posting. |
| `nav-payments` | دریافت و پرداخت | Open payments; authorize and dirty guard; preserve route context, no posting. |
| `nav-cash` | صندوق و بانک | Open cash; authorize and dirty guard; preserve route context, no posting. |
| `nav-expenses` | هزینه و درآمد | Open expenses; authorize and dirty guard; preserve route context, no posting. |
| `nav-cheques` | چک‌ها | Open cheques; authorize and dirty guard; preserve route context, no posting. |
| `nav-accounts` | کدینگ حساب‌ها | Open accounts; authorize and dirty guard; preserve route context, no posting. |
| `nav-journal` | اسناد حسابداری | Open journal; authorize and dirty guard; preserve route context, no posting. |
| `nav-reports` | گزارش‌ها | Open reports; authorize and dirty guard; preserve route context, no posting. |
| `nav-settings` | تنظیمات | Open settings; authorize and dirty guard; preserve route context, no posting. |
| `nav-fiscal` | دوره مالی و افتتاحیه | Open fiscal; authorize and dirty guard; preserve route context, no posting. |
| `nav-backup` | پشتیبان‌گیری و بازیابی | Open backup; authorize and dirty guard; preserve route context, no posting. |
| `nav-audit` | تاریخچه اصلاحات | Open audit; authorize and dirty guard; preserve route context, no posting. |
| `nav-users` | کاربران و دسترسی | Open users; authorize and dirty guard; preserve route context, no posting. |

### 2.2 `dashboard` — نمای کلی
Original mockup primary caption: **فاکتور فروش جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new-sale` | فاکتور فروش جدید / فاکتور فروش | Open a blank sale-edit draft; no document or stock write until save/post. |
| `new-purchase` | فاکتور خرید | Open blank purchase-edit; supplier context, never sale. |
| `receipt` | دریافت وجه | Open payment-edit direction RECEIVE; no default person unless selected. |
| `return` | ثبت مرجوعی | Choose return direction and eligible source invoice, then return-edit. |
| `net-sales` | فروش خالص | Open report-sales with dashboard period and sales focus. |
| `receivables` | طلب از مشتریان | Open report-contacts with receivables only, as-of period end. |
| `payables` | بدهی تأمین‌کنندگان | Open report-contacts with payables only, as-of period end. |
| `stock-value` | ارزش موجودی | Open report-stock as of displayed date, all warehouses. |
| `low-stock` | کالاهای کم‌موجودی | Open inventory with below-minimum filter; exclude services. |
| `overdue` | مطالبات سررسید گذشته / مشاهده بدهکاران | Open report-contacts with overdue receivables only. |
| `recent-detail` | جزئیات / شماره سند | Open selected typed document and exact ID; payment rows must not open invoices. |
| `period` | بازه زمانی | Recompute flow totals and chart; balances as of end date. |
| `refresh` | بازخوانی | Reload committed dashboard data without resetting period. |
| `overview` | نمای کلی | Stay on dashboard; no financial action; omit redundant button if desired. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Sales and purchase charts are net of returns; distinguish period flows from balances as of period end; click KPI to drill down.

### 2.3 `contacts` — اشخاص
Original mockup primary caption: **شخص جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | شخص جدید | Open contact-edit in create mode with blank fields. |
| `detail` | جزئیات / کد شخص / double-click | Open contact with selected contact ID. |
| `edit` | ویرایش | Open contact-edit with selected contact ID; never create duplicate. |
| `archive` | غیرفعال کردن | Confirm and set active=false; preserve all ledger and historical references. |
| `reactivate` | فعال کردن | Set active=true for selected archived contact. |
| `search` | جست‌وجو در فهرست | Filter contacts by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with active/archived and customer/supplier type; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered contacts rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کد | نام شخص | شماره تماس | نوع | مانده حساب | وضعیت

Additional domain acceptance: One contact can be both customer and supplier; never delete a referenced contact; show debit/credit clearly.

### 2.4 `contact` — پرونده علی رضایی
Original mockup primary caption: **فاکتور جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new-sale` | فاکتور جدید | Open sale-edit with this contact ID; do not open contact-edit. |
| `new-purchase` | خرید جدید | Open purchase-edit with this contact ID. |
| `edit` | ویرایش شخص | Open contact-edit for current contact only. |
| `receive` | دریافت | Open payment-edit RECEIVE for current contact. |
| `pay` | پرداخت | Open payment-edit PAY for current contact. |
| `return` | مرجوعی | Show only this contact’s eligible posted invoices; select source and direction. |
| `print-statement` | چاپ صورت حساب | Open print in statement mode with contact, range, opening and closing balances; never print sample invoice. |
| `ledger-tab` | گردش حساب | Show this contact’s posted ledger rows and running net balance. |
| `invoices-tab` | فاکتورها | Show this contact’s sales and purchases only; stay in profile. |
| `payments-tab` | پرداخت‌ها | Show this contact’s receipts, payments and refunds only. |
| `returns-tab` | مرجوعی‌ها | Show this contact’s sales/purchase returns only. |
| `info-tab` | اطلاعات | Show this contact’s master data read-only. |
| `detail` | جزئیات / سند | Dispatch by row source type and ID to invoice, payment, journal or opening detail. |
| `export-statement` | خروجی صورت حساب | Export selected contact and range including opening/running/closing balance. |
| `date` | بازه تاریخ | Requery contact only; compute opening balance before range. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: تاریخ | سند | شرح | بدهکار | بستانکار | مانده

Additional domain acceptance: Never navigate to unfiltered global lists from profile tabs; net balance = receivable minus payable with advances included; distinguish outstanding invoice balances from contact net balance.

### 2.5 `contact-edit` — شخص جدید / ویرایش
Original mockup primary caption: **ذخیره شخص**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `save` | ذخیره شخص | Validate unique code/name and contact type; insert or update selected ID atomically. No stock or cash effect. If opening wizard requested, commit balanced opening separately or atomically with new contact. |
| `opening` | مانده اولیه / نوع مانده | Open opening-balance wizard with contact ID, debit/credit amount and offset account; existing opening cannot be overwritten. |
| `clear` | پاک کردن فیلدهای اختیاری | Clear optional draft fields only; do not touch saved data. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Opening balance is a posted opening document, not a mutable field; duplicate phone/name warning, unique contact code; preserve historical identity snapshots.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.6 `sales` — فروش
Original mockup primary caption: **سند جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | سند جدید | Open sale-edit in create mode. |
| `detail` | جزئیات / شماره سند | Open invoice-view with selected sale document ID, correct type and revision. |
| `edit` | ویرایش پیش‌نویس | Open correct editor with selected draft ID; no writes until save. |
| `correct` | اصلاح سند | Open revision workflow for selected posted sale; preview dependencies and compensating effects. |
| `duplicate` | کپی سند | Copy business fields into new draft with new ID; omit settlement and existing return links (return copy must reselect eligible source lines). |
| `void` | ابطال | Invoke typed void workflow for selected posted sale, not delete. |
| `delete` | حذف پیش‌نویس | Confirm and delete selected unposted draft only. |
| `print` | چاپ | Open print with selected document type and revision. |
| `new-quote` | پیش‌فاکتور جدید | Open quotation editor with no stock/account effect. |
| `receive` | دریافت | Open payment-edit RECEIVE with selected sale/contact and allocation suggestion. |
| `return` | برگشت | Open return-edit with selected posted source and sale return direction. |
| `search` | جست‌وجو در فهرست | Filter sales by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with draft/posted/revised/void and settlement; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered sales rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شماره سند | تاریخ | طرف حساب | مبلغ (تومان) | مانده | وضعیت

Additional domain acceptance: Settlement status is derived separately from lifecycle; quotations have no stock or accounting effects.

### 2.7 `purchases` — خرید
Original mockup primary caption: **سند جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | سند جدید | Open purchase-edit in create mode. |
| `detail` | جزئیات / شماره سند | Open invoice-view with selected purchase document ID, correct type and revision. |
| `edit` | ویرایش پیش‌نویس | Open correct editor with selected draft ID; no writes until save. |
| `correct` | اصلاح سند | Open revision workflow for selected posted purchase; preview dependencies and compensating effects. |
| `duplicate` | کپی سند | Copy business fields into new draft with new ID; omit settlement and existing return links (return copy must reselect eligible source lines). |
| `void` | ابطال | Invoke typed void workflow for selected posted purchase, not delete. |
| `delete` | حذف پیش‌نویس | Confirm and delete selected unposted draft only. |
| `print` | چاپ | Open print with selected document type and revision. |
| `pay` | پرداخت | Open payment-edit PAY with selected supplier purchase and allocation suggestion. |
| `return` | برگشت | Open return-edit with selected posted source and purchase return direction. |
| `search` | جست‌وجو در فهرست | Filter purchases by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with draft/posted/revised/void and settlement; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered purchases rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شماره سند | تاریخ | طرف حساب | مبلغ (تومان) | مانده | وضعیت

Additional domain acceptance: Posted purchases increase stock and payable, not revenue.

### 2.8 `returns` — مرجوعی
Original mockup primary caption: **سند جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | سند جدید | Choose sales/purchase return direction and source before opening return-edit. |
| `detail` | جزئیات / شماره سند | Open invoice-view with selected return document ID, correct type and revision. |
| `edit` | ویرایش پیش‌نویس | Open correct editor with selected draft ID; no writes until save. |
| `correct` | اصلاح سند | Open revision workflow for selected posted return; preview dependencies and compensating effects. |
| `duplicate` | کپی سند | Copy business fields into new draft with new ID; omit settlement and existing return links (return copy must reselect eligible source lines). |
| `void` | ابطال | Invoke typed void workflow for selected posted return, not delete. |
| `delete` | حذف پیش‌نویس | Confirm and delete selected unposted draft only. |
| `print` | چاپ | Open print with selected document type and revision. |
| `source` | سند مبدأ | Open exact original invoice, not another return. |
| `refund` | استرداد وجه | For sales return open PAY refund; for purchase return open RECEIVE refund; link selected return. |
| `search` | جست‌وجو در فهرست | Filter returns by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with return direction and lifecycle; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered returns rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شماره سند | تاریخ | طرف حساب | مبلغ (تومان) | مانده | وضعیت

Additional domain acceptance: Cumulative quantity cannot exceed eligible original line quantity; preserve source links.

### 2.9 `sale-edit` — فاکتور فروش
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add-line` | افزودن ردیف | Open searchable product/service picker; append selected ID and default price to draft. |
| `remove-line` | حذف ردیف | Remove selected draft line by stable line ID and recalculate; never delete stock movement. |
| `qty` | تعداد | Validate positive fixed-point quantity in product unit; recompute line, tax and totals; enforce available/eligible amount on posting. |
| `price` | قیمت واحد | Edit nonnegative exact unit price in draft, recalculate. |
| `party` | مشتری / طرف حساب | Open contact picker and set selected ID; preserve other draft fields. |
| `new-party` | شخص جدید | Open contact-create modal and select newly saved ID on success. |
| `warehouse` | انبار | Select active eligible warehouse; reload stock availability; no stock transfer on selection. |
| `number` | شماره سند | Show provisional number; allocate unique final number transactionally on save/post; never overwrite existing ID. |
| `date` | تاریخ | Validate canonical date and open period; update availability/valuation preview. |
| `discount` | تخفیف | Edit line/document discount; reject above gross, allocate deterministically. |
| `tax` | مالیات درصد | Set allowed tax rate and recompute exact rounded tax. |
| `notes` | توضیحات | Edit draft notes, persist on save. |
| `preview` | پیش‌نمایش چاپ | Open print from current draft snapshot; watermark unposted; no save or post. |
| `save-draft` | ذخیره پیش‌نویس | Persist only this draft and lines; no posted stock, journal, balance or payment. |
| `primary` | ثبت قطعی | Create stock issues at recorded weighted cost, Dr AR/Cr revenue and tax, Dr COGS/Cr stock; optional receipt in same transaction. Return to exact saved document after commit. |
| `settlement` | روش | Credit: zero immediate cash; cash: full settlement; mixed: positive amount below total; refund direction appropriate to return. |
| `account` | حساب | Select active cash/bank for actual payment, required only for nonzero immediate settlement. |
| `amount` | مبلغ پرداخت / دریافت | Validate exact amount and show remaining; no cash movement before posting. |
| `due` | سررسید | Set due date for unpaid balance, not posting date. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Show available stock, line totals, subtotal, allocated discount, tax, total, received and outstanding. Block negative stock and invalid amounts; anonymous sales must settle fully.

### 2.10 `purchase-edit` — فاکتور خرید
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add-line` | افزودن ردیف | Open searchable product/service picker; append selected ID and default price to draft. |
| `remove-line` | حذف ردیف | Remove selected draft line by stable line ID and recalculate; never delete stock movement. |
| `qty` | تعداد | Validate positive fixed-point quantity in product unit; recompute line, tax and totals; enforce available/eligible amount on posting. |
| `price` | قیمت واحد | Edit nonnegative exact unit price in draft, recalculate. |
| `party` | تأمین‌کننده | Open contact picker and set selected ID; preserve other draft fields. |
| `new-party` | شخص جدید | Open contact-create modal and select newly saved ID on success. |
| `warehouse` | انبار | Select active eligible warehouse; reload stock availability; no stock transfer on selection. |
| `number` | شماره سند | Show provisional number; allocate unique final number transactionally on save/post; never overwrite existing ID. |
| `date` | تاریخ | Validate canonical date and open period; update availability/valuation preview. |
| `discount` | تخفیف | Edit line/document discount; reject above gross, allocate deterministically. |
| `tax` | مالیات درصد | Set allowed tax rate and recompute exact rounded tax. |
| `notes` | توضیحات | Edit draft notes, persist on save. |
| `preview` | پیش‌نمایش چاپ | Open print from current draft snapshot; watermark unposted; no save or post. |
| `save-draft` | ذخیره پیش‌نویس | Persist only this draft and lines; no posted stock, journal, balance or payment. |
| `primary` | ثبت قطعی | Create stock receipts and valuation, Dr stock/input tax or expense, Cr AP; optional supplier payment in same transaction. Return to exact saved document after commit. |
| `settlement` | روش | Credit: zero immediate cash; cash: full settlement; mixed: positive amount below total; refund direction appropriate to return. |
| `account` | حساب | Select active cash/bank for actual payment, required only for nonzero immediate settlement. |
| `amount` | مبلغ پرداخت / دریافت | Validate exact amount and show remaining; no cash movement before posting. |
| `due` | سررسید | Set due date for unpaid balance, not posting date. |
| `freight` | هزینه حمل | Allocate landed costs deterministically to stock lines; no separate payment unless explicitly specified. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Allocate eligible landed costs deterministically; distinguish recoverable tax from inventory cost; purchase increases inventory.

### 2.11 `return-edit` — سند مرجوعی
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add-line` | افزودن ردیف | Open picker restricted to eligible source lines and remaining quantity. |
| `remove-line` | حذف ردیف | Remove selected draft line by stable line ID and recalculate; never delete stock movement. |
| `qty` | تعداد | Validate positive fixed-point quantity in product unit; recompute line, tax and totals; enforce available/eligible amount on posting. |
| `price` | قیمت واحد | Read-only original allocated net price; override prohibited in linked return. |
| `party` | مشتری / طرف حساب | Derived from selected original invoice; locked. |
| `new-party` | شخص جدید | Hidden for linked returns; source fixes party. |
| `warehouse` | انبار | Select active eligible warehouse; reload stock availability; no stock transfer on selection. |
| `number` | شماره سند | Show provisional number; allocate unique final number transactionally on save/post; never overwrite existing ID. |
| `date` | تاریخ | Validate canonical date and open period; update availability/valuation preview. |
| `discount` | تخفیف | Read-only prorated original discount. |
| `tax` | مالیات درصد | Read-only source tax allocation. |
| `notes` | توضیحات | Edit draft notes, persist on save. |
| `preview` | پیش‌نمایش چاپ | Open print from current draft snapshot; watermark unposted; no save or post. |
| `save-draft` | ذخیره پیش‌نویس | Persist only this draft and lines; no posted stock, journal, balance or payment. |
| `primary` | ثبت قطعی | Validate remaining eligible source quantities and reverse source revenue/tax or purchase amounts; restore original sale cost or apply documented purchase-return variance; optional separate linked refund atomically. Return to exact saved document after commit. |
| `settlement` | روش | Credit: zero immediate cash; cash: full settlement; mixed: positive amount below total; refund direction appropriate to return. |
| `account` | حساب | Select active cash/bank for actual payment, required only for nonzero immediate settlement. |
| `amount` | مبلغ پرداخت / دریافت | Validate exact amount and show remaining; no cash movement before posting. |
| `due` | سررسید | Set due date for unpaid balance, not posting date. |
| `source` | فاکتور مبدأ | Pick posted eligible invoice, populate party/type/lines; confirm before replacing existing draft. |
| `type` | نوع مرجوعی | Sales or purchase; clear incompatible source with confirmation. |
| `return-all` | برگشت همه | Set each eligible line to remaining returnable quantity, not original gross quantity. |
| `reason` | علت | Require reason; condition healthy/damaged determines destination; damaged stock not available for sale. |
| `open-source` | مشاهده سند مبدأ | Open exact source invoice read-only, preserve current draft. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Do not allow arbitrary new products or unapproved price changes; damaged goods not sellable; sales return restores original cost; purchase return cannot create negative stock.

### 2.12 `quotation` — پیش‌فاکتور
Original mockup primary caption: **ذخیره پیش‌فاکتور**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add-line` | افزودن ردیف | Open searchable product/service picker; append selected ID and default price to draft. |
| `remove-line` | حذف ردیف | Remove selected draft line by stable line ID and recalculate; never delete stock movement. |
| `qty` | تعداد | Validate positive fixed-point quantity in product unit; recompute line, tax and totals; enforce available/eligible amount on posting. |
| `price` | قیمت واحد | Edit nonnegative exact unit price in draft, recalculate. |
| `party` | مشتری / طرف حساب | Open contact picker and set selected ID; preserve other draft fields. |
| `new-party` | شخص جدید | Open contact-create modal and select newly saved ID on success. |
| `warehouse` | انبار | Select active eligible warehouse; reload stock availability; no stock transfer on selection. |
| `number` | شماره سند | Show provisional number; allocate unique final number transactionally on save/post; never overwrite existing ID. |
| `date` | تاریخ | Validate canonical date and open period; update availability/valuation preview. |
| `discount` | تخفیف | Edit line/document discount; reject above gross, allocate deterministically. |
| `tax` | مالیات درصد | Set allowed tax rate and recompute exact rounded tax. |
| `notes` | توضیحات | Edit draft notes, persist on save. |
| `preview` | پیش‌نمایش چاپ | Open print from current draft snapshot; watermark unposted; no save or post. |
| `save-draft` | ذخیره پیش‌نویس | Persist only this draft and lines; no posted stock, journal, balance or payment. |
| `primary` | ذخیره پیش‌فاکتور | Save quotation with validity and unique reference only; never create journal, stock movement or payment. Return to exact saved document after commit. |
| `convert` | تبدیل به فروش | Create one linked sale draft from quotation; revalidate stock/prices on sale posting; prevent accidental repeat conversion. |
| `duplicate` | کپی | New quotation draft with distinct ID, no conversion link. |
| `expire` | انقضا / لغو پیش‌فاکتور | Set quote lifecycle only; do not void a linked sale. |
| `validity` | اعتبار تا | Set expiry date, not receivable due date. |
| `settlement-hidden` | تسویه | Remove copied payment/account/amount controls from quotation; cannot settle an offer. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: No stock reservation or ledger impact by default; do not treat as invoice until separate sale is posted.

### 2.13 `invoice-view` — جزئیات سند فروش
Original mockup primary caption: **اصلاح سند**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `correct` | اصلاح سند | Route by actual source kind to matching editor revision mode; never hardwire sale-edit. |
| `return` | مرجوعی | Only posted original sale/purchase with eligible lines; open linked return editor. |
| `print` | چاپ | Open print for selected document/revision. |
| `history` | تاریخچه | Open audit filtered by selected document ID and revisions. |
| `void` | ابطال سند | Confirm reason, dependency checks and preview, post compensating journal/stock movements; keep original immutable. |
| `settle` | دریافت / پرداخت / استرداد | Open payment-edit with correct direction and current document allocation; not a return. |
| `source` | سند مبدأ | Open original source ID when viewing return or conversion. |
| `related` | اسناد مرتبط | Open selected linked payment, journal, return or revision by typed ID. |
| `line-detail` | جزئیات ردیف | Show line snapshot, discounts, tax, cost and linked movements read-only; not a new invoice. |
| `duplicate` | کپی | New draft of same type, no copied settlement; return revalidate eligibility. |
| `edit` | ویرایش پیش‌نویس | Open correct editor for draft only. |
| `delete` | حذف پیش‌نویس | Delete only selected draft after confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Render type-specific fields, original and revised versions, settlement allocations, journal links and stock effects; no generic sales-only hardcoded view.

### 2.14 `products` — کالا و خدمات
Original mockup primary caption: **کالای جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | کالای جدید | Open product-edit create mode. |
| `detail` | جزئیات / کد کالا | Open product-edit read-only/details for selected ID; separate Kardex action. |
| `edit` | ویرایش | Open selected product editable master data. |
| `kardex` | کاردکس | Open stock-ledger for selected physical product. |
| `purchase` | خرید | Open purchase-edit with selected product line; no stock change yet. |
| `sale` | فروش | Open sale-edit with selected product line. |
| `archive` | غیرفعال | Archive master data, preserve history. |
| `reactivate` | فعال | Restore eligibility for new documents. |
| `search` | جست‌وجو در فهرست | Filter products by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with active/archived, stock availability and product/service; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered products rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کد کالا | نام کالا | واحد | موجودی | قیمت فروش | وضعیت

Additional domain acceptance: Service has no stock; stock quantity read-only; unique SKU and nonempty name.

### 2.15 `product-edit` — شناسنامه کالا
Original mockup primary caption: **ذخیره کالا**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `save` | ذخیره کالا | Validate SKU, unit, type and prices; save master data only; no opening stock or cost rewrite. |
| `category` | دسته / مدیریت دسته | Choose category or open category editor, return selected ID. |
| `unit` | واحد / مدیریت واحد | Choose unit or create unit; prevent incompatible changes after movement history. |
| `barcode-add` | افزودن بارکد | Validate unique normalized barcode and append draft. |
| `barcode-remove` | حذف بارکد | Remove selected barcode from draft, persist on Save. |
| `image-select` | انتخاب تصویر | Choose valid local image, copy managed asset on save. |
| `image-remove` | حذف تصویر | Clear image reference in draft. |
| `opening` | موجودی اولیه | Open stock-adjust opening mode with selected product; only eligible opening period. |
| `kardex` | کاردکس | Open selected saved product stock ledger; not enabled for unsaved or service. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Do not change unit/type after movements unless safe migration; no direct edit of inventory cost or quantity.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.16 `inventory` — موجودی انبار
Original mockup primary caption: **تعدیل موجودی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `adjust` | تعدیل موجودی | Open stock-adjust; selected row preselects product/warehouse if available. |
| `purchase` | خرید | Open purchase-edit, optionally prefill selected product/warehouse; supplier payable only on post. |
| `count` | انبارگردانی | Open stock-count for selected warehouse. |
| `transfer` | انتقال انبار | Open stock-transfer with selected source warehouse/product. |
| `detail` | جزئیات / کاردکس | Open stock-ledger scoped to row product and warehouse. |
| `refresh` | بازخوانی | Reload committed stock balances, preserve filters. |
| `search` | جست‌وجو در فهرست | Filter inventory by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with available/low/out-of-stock, warehouse/category; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered inventory rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کالا | انبار | موجودی | حداقل | بهای واحد | ارزش موجودی

Additional domain acceptance: Show on-hand and sellable separately; valuation from ledger; no direct editing quantity.

### 2.17 `warehouses` — انبارها
Original mockup primary caption: **انبار جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | انبار جدید | Open warehouse-create modal; no stock movement. |
| `edit` | ویرایش | Open selected warehouse modal. |
| `detail` | جزئیات / مشاهده موجودی | Open inventory filtered by selected warehouse ID. |
| `transfer` | انتقال | Open stock-transfer with selected warehouse as source. |
| `archive` | غیرفعال | Block if nonzero stock/open dependencies/default; archive otherwise. |
| `reactivate` | فعال | Restore warehouse eligibility. |
| `search` | جست‌وجو در فهرست | Filter warehouses by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with active/archived and warehouse type; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered warehouses rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کد | نام انبار | نوع | تعداد اقلام | وضعیت

Additional domain acceptance: Block archive with nonzero stock or active dependencies; damaged warehouse not available for normal sales.

### 2.18 `stock-ledger` — کاردکس کالا
Original mockup primary caption: **خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `detail` | جزئیات / سند | Open actual source document type and ID for selected movement; never route every row to sale. |
| `print` | چاپ | Open stock-card print with filters and running quantity/value. |
| `product` | کالا | Select physical product ID; recalculate opening and movements. |
| `warehouse` | انبار | Scope movements and running balance by warehouse. |
| `movement-type` | نوع گردش | Filter movement types; label running balance as actual ledger balance, not filtered sum. |
| `apply` | اعمال | Run selected range and scope. |
| `reset` | بازنشانی | Restore initial product/warehouse context and default range. |
| `search` | جست‌وجو در فهرست | Filter stock-ledger by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with movement type, not document status; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered stock-ledger rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: تاریخ | سند | ورود | خروج | مانده | بهای واحد

Additional domain acceptance: Show opening quantity/value, inbound/outbound, running balance and cost; deterministic ordering; do not hide reversal rows.

### 2.19 `stock-adjust` — تعدیل / رسید و حواله
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add` | افزودن کالا | Open physical product picker; add unique product/warehouse line, no movement yet. |
| `remove` | حذف ردیف | Remove selected draft line only. |
| `line-detail` | جزئیات ردیف | Open row editor for quantity/cost or count, never open invoice. |
| `warehouse` | انبار مبدأ | Select active warehouse and load committed quantities. |
| `date` | تاریخ | Validate open period and snapshot date. |
| `reason` | دلیل | Require adjustment/transfer/count explanation. |
| `preview` | پیش‌نمایش | Calculate proposed quantities and valuation, no database writes. |
| `save-draft` | ذخیره پیش‌نویس | Persist document draft only. |
| `post` | ثبت قطعی | Post signed movement and balanced inventory offset journal; inbound needs exact cost, outbound uses recorded valuation; never silently create supplier purchase. |
| `qty` | تعداد واقعی / انتقال | Enter positive movement quantity or explicit target quantity for adjustment; derive delta, show sign. |
| `operation` | نوع ورود / خروج | Select receipt, issue, opening, scrap or adjustment; change sign/offset rules. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Require reason and balancing account; adjustment uses explicit delta; no fictitious supplier purchase; outgoing cost from ledger.

### 2.20 `stock-count` — انبارگردانی
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add` | افزودن کالا | Open physical product picker; add unique product/warehouse line, no movement yet. |
| `remove` | حذف ردیف | Remove selected draft line only. |
| `line-detail` | جزئیات ردیف | Open row editor for quantity/cost or count, never open invoice. |
| `warehouse` | انبار مبدأ | Select active warehouse and load committed quantities. |
| `date` | تاریخ | Validate open period and snapshot date. |
| `reason` | دلیل | Require adjustment/transfer/count explanation. |
| `preview` | پیش‌نمایش | Calculate proposed quantities and valuation, no database writes. |
| `save-draft` | ذخیره پیش‌نویس | Persist document draft only. |
| `post` | ثبت قطعی | Revalidate snapshot versus current movements; reject stale counts until reviewed; post only counted variances in linked adjustment; untouched uncounted rows remain unchanged. |
| `qty` | تعداد واقعی / انتقال | Enter actual counted quantity, zero valid; blank means uncounted. |
| `load` | بارگذاری کالاها | Load stock snapshot without posting. |
| `uncounted` | شمارش نشده / بازنشانی ردیف | Clear actual count only. |
| `print-count` | چاپ برگه شمارش | Print selected warehouse snapshot and blank/entered counts. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Uncounted is not zero; verify snapshot has not become stale; posting must not duplicate count adjustments.

### 2.21 `stock-transfer` — انتقال انبار
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add` | افزودن کالا | Open physical product picker; add unique product/warehouse line, no movement yet. |
| `remove` | حذف ردیف | Remove selected draft line only. |
| `line-detail` | جزئیات ردیف | Open row editor for quantity/cost or count, never open invoice. |
| `warehouse` | انبار مبدأ | Select active warehouse and load committed quantities. |
| `date` | تاریخ | Validate open period and snapshot date. |
| `reason` | دلیل | Require adjustment/transfer/count explanation. |
| `preview` | پیش‌نمایش | Calculate proposed quantities and valuation, no database writes. |
| `save-draft` | ذخیره پیش‌نویس | Persist document draft only. |
| `post` | ثبت قطعی | Atomically issue source and receive destination at same total value; no revenue, AP or AR; preserve total quantity and value. |
| `qty` | تعداد واقعی / انتقال | Enter positive transfer quantity not above source available. |
| `destination` | انبار مقصد | Select different active warehouse, preserve source; block same warehouse. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Distinct warehouses; paired issue/receipt at carried cost; no change in total quantity/value or person balance.

### 2.22 `payments` — دریافت و پرداخت
Original mockup primary caption: **دریافت / پرداخت جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | دریافت / پرداخت جدید | Open payment-edit with explicit direction picker. |
| `detail` | جزئیات | Open payment detail by selected payment ID. |
| `edit` | ویرایش پیش‌نویس | Open payment-edit for selected draft. |
| `correct` | اصلاح | Reverse and replace selected posted payment, restore/reapply allocations atomically. |
| `void` | ابطال | Reverse selected payment and allocations; do not void invoice. |
| `print` | چاپ رسید | Print selected receipt/payment, not invoice. |
| `invoice` | فاکتور مرتبط | Open selected allocation’s actual invoice. |
| `search` | جست‌وجو در فهرست | Filter payments by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with direction, lifecycle and account; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered payments rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شماره | تاریخ | شخص | نوع | مبلغ | حساب

Additional domain acceptance: Allocation changes invoice settlement, not additional journal posting; no physical stock impact.

### 2.23 `payment-edit` — ثبت دریافت یا پرداخت
Original mockup primary caption: **ثبت سند**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `direction` | نوع سند | Select receive/pay/refund direction; invalidate incompatible allocations after confirmation. |
| `party` | شخص | Select contact ID, load eligible open items. |
| `amount` | مبلغ | Positive exact money, allocation total cannot exceed amount. |
| `account` | حساب | Choose active cash/bank ledger account. |
| `date` | تاریخ | Validate open period. |
| `method` | روش | Cash/card/transfer; check requires cheque workflow, not cash posting. |
| `reference` | شماره پیگیری | Store optional reference; warn possible duplicate. |
| `invoice` | فاکتور مرتبط | Open allocation dialog filtered by party and direction. |
| `allocate` | تخصیص | Set amount for selected eligible invoice, validate outstanding. |
| `auto` | تخصیص خودکار | Preview oldest due first, deterministic tie-break by ID; no posting. |
| `clear` | پاک کردن تخصیص | Remove draft allocations; retain amount as unapplied credit/advance if posted. |
| `save-draft` | ذخیره پیش‌نویس | Save payment draft only. |
| `post` | ثبت سند | Post Dr cash/Cr receivable for receipt or Dr payable/Cr cash for supplier pay; refunds use corresponding credit/advance account; commit allocations and audit. |
| `print` | چاپ رسید | Open payment print snapshot with watermark for draft. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Positive amount, allocation sum <= payment and eligible outstanding; no duplicate receipt when linked to invoice; unapplied advances retained.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.24 `cash` — صندوق و بانک
Original mockup primary caption: **حساب جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | حساب جدید | Open cash/bank master creation modal; NOT cash-transfer. Opening amount via balanced opening wizard. |
| `detail` | جزئیات / نام حساب | Open selected account transaction ledger. |
| `edit` | ویرایش | Edit name/bank metadata only; no balance write. |
| `transfer` | انتقال وجه | Open cash-transfer with selected source account. |
| `receive` | دریافت | Open payment-edit RECEIVE with selected account. |
| `pay` | پرداخت | Open payment-edit PAY with selected account. |
| `reconcile` | مغایرت‌گیری | Compare statement balance and book ledger; mark matched entries, no silent balance overwrite. |
| `archive` | غیرفعال | Block nonzero/open-dependent account; preserve history. |
| `search` | جست‌وجو در فهرست | Filter cash by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with active/archived and account type; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered cash rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: نام حساب | نوع | موجودی | وضعیت

Additional domain acceptance: Opening money balance requires journal; cash/account balances calculated from posted ledger; no editable balance.

### 2.25 `cash-transfer` — انتقال وجه
Original mockup primary caption: **ثبت انتقال**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `source` | مبدأ | Select active cash/bank source. |
| `destination` | مقصد | Select distinct active cash/bank destination. |
| `amount` | مبلغ | Validate positive exact amount, check source funds policy. |
| `date` | تاریخ | Validate open period. |
| `fee` | کارمزد | Set nonnegative fee and expense account, preview additional source outflow. |
| `preview` | پیش‌نمایش | Show source debit/outflow and destination inflow, fee journal; no write. |
| `save-draft` | ذخیره پیش‌نویس | Save transfer draft only. |
| `post` | ثبت انتقال | Dr destination, Cr source, optional Dr fee expense/Cr source; no stock or contact balance impact. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Different accounts; debit destination and credit source, fee separately; no customer debt or revenue.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.26 `expenses` — هزینه و درآمد
Original mockup primary caption: **ثبت هزینه / درآمد**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | ثبت هزینه / درآمد | Open expense-edit with explicit expense/income selector. |
| `detail` | جزئیات | Open selected expense/income detail. |
| `edit` | ویرایش پیش‌نویس | Open exact draft. |
| `correct` | اصلاح | Reverse and replace selected posted expense/income; preserve audit. |
| `void` | ابطال | Reverse selected expense/income only. |
| `print` | چاپ | Print actual expense/income voucher. |
| `search` | جست‌وجو در فهرست | Filter expenses by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with expense/income and lifecycle; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered expenses rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: تاریخ | شرح | نوع | مبلغ | حساب

Additional domain acceptance: Do not count product sales again as miscellaneous income; distinguish paid vs accrued expenses.

### 2.27 `expense-edit` — ثبت هزینه / درآمد
Original mockup primary caption: **ثبت سند**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `type` | نوع | Expense or other income; refresh allowed account categories. |
| `category` | دسته | Select matching expense/income ledger account. |
| `amount` | مبلغ | Validate positive exact amount. |
| `account` | حساب | Select cash/bank for paid or receivable/payable for accrued mode. |
| `party` | طرف حساب | Required for accrued AR/AP, optional descriptive link for paid. |
| `mode` | نقدی / تعهدی | Choose settlement mode; accrued must not move cash. |
| `attach` | پیوست | Select local evidence file; store managed reference on save. |
| `remove-attachment` | حذف پیوست | Remove selected draft attachment reference. |
| `save-draft` | ذخیره پیش‌نویس | Save draft only. |
| `post` | ثبت سند | Expense Dr expense/Cr cash or AP; income Dr cash or AR/Cr other income; no stock effects. |
| `print` | چاپ | Print voucher snapshot, watermark draft. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Select correct expense/revenue and cash or payable/receivable account; no inventory effects.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.28 `cheques` — چک‌ها
Original mockup primary caption: **چک جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | چک جدید | Open cheque-edit create mode. |
| `detail` | جزئیات | Open selected cheque and event history. |
| `deposit` | واگذاری به بانک | Incoming held cheque only; move to collection account via journal, not available cash. |
| `clear` | وصول | Post actual clearance date/account; incoming Dr bank/Cr cheque asset, outgoing Dr cheque liability/Cr bank; require eligible state. |
| `bounce` | برگشت چک | Reverse appropriate outstanding cheque/collection effect and reopen party balance; cleared cheque requires separate correction workflow. |
| `cancel-cheque` | لغو چک | Require eligible un-cleared state, reason, reverse registration effect; no physical deletion. |
| `print` | چاپ | Print selected cheque voucher and status. |
| `search` | جست‌وجو در فهرست | Filter cheques by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with actual cheque lifecycle and direction; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered cheques rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شماره | شخص | نوع | سررسید | مبلغ | وضعیت

Additional domain acceptance: State transitions are auditable and atomic; uncleared cheque not cash; no double recognition.

### 2.29 `cheque-edit` — ثبت چک
Original mockup primary caption: **ذخیره چک**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `direction` | نوع | Incoming/outgoing determines accounts and eligible allocations. |
| `party` | شخص | Select contact. |
| `number` | شماره چک | Validate identifier and duplicate issuer/bank/number policy. |
| `bank` | بانک | Store cheque bank metadata, not automatic bank cash account selection. |
| `amount` | مبلغ | Positive exact amount. |
| `due` | سررسید | Validate date relative to issue date. |
| `status` | وضعیت | Read-only derived from events; remove editable mockup status dropdown for posted cheque. |
| `invoice` | فاکتور مرتبط | Select eligible invoice allocation. |
| `open-invoice` | مشاهده فاکتور | Open linked invoice by ID. |
| `save-draft` | ذخیره پیش‌نویس | Persist draft only. |
| `register` | ذخیره چک | Post registration: incoming Dr cheque receivable/Cr AR, outgoing Dr AP/Cr cheque payable; no bank movement until clearance. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Status read-only after registration; transition via dedicated actions; duplicate bank/number warning; journal policy documented.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.30 `accounts` — کدینگ حساب‌ها
Original mockup primary caption: **حساب جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | حساب جدید | Open account-create modal; no opening balance write. |
| `child` | زیرحساب جدید | Open modal with selected parent ID, validate hierarchy and account type. |
| `edit` | ویرایش | Edit permitted metadata; block changing nature/type of used accounts. |
| `detail` | جزئیات | Open selected account read-only metadata and hierarchy. |
| `ledger` | دفتر حساب | Open report-ledger scoped selected account ID. |
| `expand` | باز کردن درخت | Expand selected tree node locally. |
| `collapse` | بستن درخت | Collapse selected node locally. |
| `archive` | غیرفعال | Block system control accounts or active dependencies; archive unused eligible account. |
| `search` | جست‌وجو در فهرست | Filter accounts by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with active/archived and account type; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered accounts rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کد | نام حساب | گروه | ماهیت

Additional domain acceptance: Unique code, parent cycle prevention; protected system accounts; no posting to non-leaf accounts.

### 2.31 `journal` — اسناد حسابداری
Original mockup primary caption: **سند دستی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | سند دستی | Open journal-edit blank manual draft. |
| `detail` | جزئیات / شماره سند | Open read-only journal detail; never edit generated journal directly. |
| `source` | سند مبدأ | Dispatch exact operational document ID/type. |
| `edit` | ویرایش پیش‌نویس | Open manual draft only. |
| `reverse` | سند معکوس | Reverse posted manual journal with reason/date; generated journals must be corrected through source document. |
| `print` | چاپ | Print selected journal lines and totals. |
| `search` | جست‌وجو در فهرست | Filter journal by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with manual/generated and lifecycle; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered journal rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شماره | تاریخ | شرح | بدهکار | بستانکار | وضعیت

Additional domain acceptance: Automatically generated journals cannot be edited independently; correct the source document.

### 2.32 `journal-edit` — سند حسابداری دستی
Original mockup primary caption: **ثبت قطعی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add` | افزودن ردیف | Append blank journal line with stable line ID. |
| `remove` | حذف ردیف | Remove selected draft line, recalc totals. |
| `line-detail` | جزئیات ردیف | Open selected line editor, not operational invoice. |
| `account` | حساب | Select active posting-level account; block inventory/COGS or other protected control accounts outside authorized workflows. |
| `party` | طرف حساب | Require contact dimension for AR/AP; block unsupported direct allocation edits. |
| `debit` | بدهکار | Set nonnegative exact debit, clear credit on same line only after explicit input. |
| `credit` | بستانکار | Set nonnegative exact credit, clear debit on same line only after explicit input. |
| `calculate` | محاسبه | Recompute debit, credit and difference; no writes. |
| `save-draft` | ذخیره پیش‌نویس | Save manual draft even unbalanced, mark invalid for post. |
| `post` | ثبت قطعی | Require nonzero balanced lines and open period; atomically post manual journal, no inventory movement. |
| `print` | پیش‌نمایش چاپ | Print draft snapshot with watermark. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: At least two valid nonzero lines, exactly one positive side per line, equal sums; restrict control accounts to approved workflows.

### 2.33 `reports` — گزارش‌ها
Original mockup primary caption: **خروجی گزارش**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `export-report` | خروجی گزارش | Open report selector then run/export selected report with explicit scope; no fabricated aggregate file. |
| `search` | جست‌وجوی گزارش | Filter report tiles by localized title; no financial write. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |
| `tile-report-contacts` | بدهکاران و بستانکاران | Open report-contacts with default report scope; no export until explicitly requested. |
| `tile-report-sales` | گزارش خرید و فروش | Open report-sales with default report scope; no export until explicitly requested. |
| `tile-report-stock` | ارزش موجودی | Open report-stock with default report scope; no export until explicitly requested. |
| `tile-report-profit` | سود و زیان | Open report-profit with default report scope; no export until explicitly requested. |
| `tile-report-balance` | ترازنامه | Open report-balance with default report scope; no export until explicitly requested. |
| `tile-report-trial` | تراز آزمایشی | Open report-trial with default report scope; no export until explicitly requested. |
| `tile-report-ledger` | دفتر کل و معین | Open report-ledger with default report scope; no export until explicitly requested. |
| `tile-report-cash` | گردش نقدینگی | Open report-cash with default report scope; no export until explicitly requested. |
| `tile-report-returns` | گزارش مرجوعی | Open report-returns with default report scope; no export until explicitly requested. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Remember last filters per report; report permissions apply to routes and data.

### 2.34 `report-contacts` — بدهکاران و بستانکاران
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | As-of date, contact, receivable/payable and overdue filters; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open contact or invoice underlying selected person/open item; keep as-of scope. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: شخص | بدهکار | بستانکار | سررسید

Additional domain acceptance: Show gross receivables/payables and net position separately; aging by outstanding allocation as of date.

### 2.35 `report-sales` — گزارش خرید و فروش
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | Date range, day/month/person/product grouping, warehouse; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open sales/purchases list with selected period/group/type, or exact source invoice. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: دوره | فروش خالص | خرید خالص | سود ناخالص

Additional domain acceptance: Net of returns; exclude drafts; COGS from recorded cost, not current price.

### 2.36 `report-stock` — ارزش موجودی
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | As-of date, warehouse, product/category and low-stock filter; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open stock-ledger for selected product/warehouse through as-of date. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کالا | تعداد | بهای واحد | ارزش

Additional domain acceptance: Historical quantity/value must reconcile with ledger and inventory GL.

### 2.37 `report-profit` — سود و زیان
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | Date range and account group; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Expand selected account group or open ledger for contributing account and date range. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: عنوان | مبلغ

Additional domain acceptance: Revenue minus returns/discounts and COGS, plus other income minus expenses; exclude recoverable taxes.

### 2.38 `report-balance` — ترازنامه
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | As-of date and account group; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Expand group or open account ledger through as-of date. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: حساب | مبلغ

Additional domain acceptance: Assets = liabilities + equity including current result; report opening balances and retained earnings.

### 2.39 `report-trial` — تراز آزمایشی
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | Date range, hierarchy level, include-zero toggle; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open report-ledger for selected account and range. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: حساب | بدهکار | بستانکار

Additional domain acceptance: Opening, period debit/credit and closing totals; show reconciliation error if unbalanced.

### 2.40 `report-ledger` — دفتر کل و معین
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | Account, contact and date range; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open exact journal entry or typed source document for selected row. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: تاریخ | حساب | بدهکار | بستانکار

Additional domain acceptance: Opening and running balance; deterministic ordering; contact filter applies to subledger.

### 2.41 `report-cash` — گردش نقدینگی
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | Date range, cash account, category; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open underlying receipt/payment/transfer/expense by typed ID; exclude internal transfers from consolidated external flow. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: عنوان | ورود | خروج

Additional domain acceptance: Separate internal transfers from external inflow/outflow; opening and closing totals.

### 2.42 `report-returns` — گزارش مرجوعی
Original mockup primary caption: **چاپ / خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `filters` | فیلترهای گزارش | Date range, direction, product, contact, reason and condition; stage until Run. |
| `run` | نمایش گزارش / اعمال | Validate scope, query posted data and replace report snapshot; exclude drafts. |
| `reset` | بازنشانی | Restore default scope, rerun; no business data changes. |
| `detail` | جزئیات | Open selected return or its original invoice via separate links. |
| `print-export` | چاپ / خروجی | Open chooser with distinct Print, PDF, CSV and XLSX actions; use same computed snapshot. |
| `print` | چاپ | Open print in this report mode and current applied scope. |
| `export` | خروجی | Open export dialog with current report result, all matching rows. |
| `search-results` | جست‌وجو در فهرست | Filter displayed computed report rows by visible values only; label filtered totals separately; export matches visible filter scope. |
| `status-selector` | همه وضعیت‌ها | Remove generic draft/posted selector; report only authoritative posted entries. Use report-specific filters above. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: کالا | تعداد | علت | مبلغ

Additional domain acceptance: Show sales vs purchase returns separately; quantities and net amounts derived from effective documents.

### 2.43 `settings` — تنظیمات
Original mockup primary caption: **ذخیره تنظیمات**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `save` | ذخیره تنظیمات | Validate and persist business/settings changes only; never post ledger. Currency display cannot rescale historical canonical amounts. |
| `appearance` | ظاهر برنامه | Open appearance page with current user preferences. |
| `preview-theme` | تغییر پوسته پیش‌نمایش | Toggle draft visual preview only, not business settings; Cancel restores. |
| `backup` | پشتیبان‌گیری | Open backup page. |
| `fiscal` | دوره مالی | Open fiscal page. |
| `users` | کاربران | Open users page with admin authorization. |
| `logo` | انتخاب لوگو | Choose managed local image; save business branding only. |
| `numbering` | شماره فاکتور بعدی | Validate next sequence strictly above used numbers for selected type/year; no renumbering. |
| `reset` | بازنشانی بخش | Reset current section draft defaults after confirmation. |
| `about` | درباره | Show actual version/build/license, no network required. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Separate per-user UI preferences from business-wide accounting policy; prevent numbering collisions; display currency conversion must not rewrite financial data.

### 2.44 `fiscal` — دوره مالی و افتتاحیه
Original mockup primary caption: **ذخیره**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | سال مالی جدید | Open year/period creation dialog; validate nonoverlap. |
| `save` | ذخیره | Save permissible fiscal metadata only; status must not change through generic Save. |
| `opening` | مانده افتتاحیه | Open balanced opening wizard with accounts, contacts and stock valuation. |
| `validate` | اعتبارسنجی افتتاحیه | Show journal difference, duplicates and stock reconciliation without posting. |
| `post-opening` | ثبت افتتاحیه | Atomically post opening journals and stock movements once; no arbitrary balance overwrite. |
| `close` | بستن دوره | Check reconciliations, drafts/dependencies and permissions; explicit confirmation locks period. |
| `reopen` | بازگشایی دوره | Authorized reason/audit, verify subsequent period dependencies; never silently unlock. |
| `cancel` | انصراف | If dirty, ask Save draft where supported / Discard / Stay; discard only local edits; navigate to origin on confirmation. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: No overlapping periods; closed periods locked; opening journal balanced and inventory opening synchronized.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.45 `backup` — پشتیبان‌گیری و بازیابی
Original mockup primary caption: **پشتیبان جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | پشتیبان جدید | Choose destination and create consistent SQLite backup plus manifest; verify before success. |
| `detail` | جزئیات | Show selected backup path, timestamp, checksum, schema, size and verification result. |
| `folder` | انتخاب پوشه | Select writable backup directory, no restore. |
| `verify` | بررسی سلامت | Read selected backup, checksum and integrity/schema checks; no live DB modification. |
| `restore` | بازیابی | Verify selected backup, preview business/schema, create verified pre-restore backup, close DB and atomic replace/reopen; roll back on failure. |
| `open-folder` | باز کردن پوشه | Open selected backup parent folder using OS file manager. |
| `delete` | حذف پشتیبان | Confirm exact path; protect last verified backup; remove only backup file/manifest, never live DB. |
| `schedule` | زمان‌بندی و نگهداری | Persist cadence/retention; run while app open/startup if due, no claim of background execution when closed. |
| `export-log` | خروجی گزارش پشتیبان | Export operation metadata, no database contents. |
| `search` | جست‌وجو در فهرست | Filter backup by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with verified/failed/unverified; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered backup rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: نام فایل | تاریخ | حجم | وضعیت

Additional domain acceptance: Never copy live WAL database blindly; restore failure must preserve current database; no destructive path traversal.

### 2.46 `audit` — تاریخچه اصلاحات
Original mockup primary caption: **خروجی**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `detail` | جزئیات | Show selected immutable event before/after, actor, reason, timestamps and revision IDs. |
| `source` | مشاهده سند | Open typed source ID and historical revision when applicable, read-only. |
| `refresh` | بازخوانی | Reload events preserving filters. |
| `search` | جست‌وجو در فهرست | Filter audit by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with action type and actor; never draft/posted; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered audit rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: زمان | کاربر | سند | عملیات | دلیل

Additional domain acceptance: Append-only, permission protected; redact credentials; no delete/edit actions.

### 2.47 `users` — کاربران و دسترسی
Original mockup primary caption: **کاربر جدید**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `new` | کاربر جدید | Open create-user dialog with unique username, role and password. |
| `detail` | جزئیات | Show selected user metadata/role, never password/hash. |
| `edit` | ویرایش | Open selected user metadata editor. |
| `role` | نقش و دسترسی | Open permission matrix; protect last owner/admin and enforce in services. |
| `reset-password` | بازنشانی رمز | Authorized reset dialog; hash with vetted algorithm, invalidate sessions as appropriate. |
| `disable` | غیرفعال | Disable selected account; block last owner/self-lockout. |
| `enable` | فعال | Enable selected account. |
| `audit` | فعالیت | Open audit scoped to selected user ID. |
| `search` | جست‌وجو در فهرست | Filter users by its visible fields and indexed identifiers; normalize Persian/Latin digits and Persian letters, preserve selected scope. |
| `filter` | همه وضعیت‌ها | Replace generic mockup options with active/disabled and role; filter only this list. |
| `clear-filters` | پاک کردن فیلترها | Reset local list filters and page position, retain business context. |
| `sort` | مرتب‌سازی ستون | Toggle asc/desc by actual typed column value, stable ID tie-break. |
| `page-prev` | صفحه قبل | Move to preceding result page if available; no mutation. |
| `page-next` | صفحه بعد | Move to next result page if available; no mutation. |
| `export` | خروجی | Export all filtered users rows, not just visible rows; exclude secret fields and respect permissions. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: نام | نقش | وضعیت

Additional domain acceptance: No plaintext passwords; last active owner cannot be disabled; enforce permissions in service layer.

### 2.48 `print` — پیش‌نمایش چاپ فاکتور
Original mockup primary caption: **چاپ**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `source` | انتخاب سند | When standalone choose document/report type and ID; when invoked from source preserve immutable snapshot. |
| `paper` | اندازه کاغذ | A4/A5/thermal width; repaginate without changing financial amounts. |
| `orientation` | جهت صفحه | Portrait/landscape; repaginate. |
| `margins` | حاشیه | Validate printable bounds, repaginate. |
| `printer` | چاپگر | Enumerate available OS printers and choose target. |
| `zoom` | بزرگ‌نمایی | Scale preview only, not printed document. |
| `prev` | صفحه قبل | Decrement preview page if available. |
| `next` | صفحه بعد | Increment preview page if available. |
| `logo` | نمایش لوگو | Toggle logo in print layout snapshot. |
| `notes` | نمایش توضیحات | Toggle optional notes, never hide mandatory amounts. |
| `signature` | محل امضا | Toggle signature area. |
| `print` | چاپ / چاپ پیش‌نمایش | Submit current rendered snapshot to OS print system; show accepted/error, not false physical completion. |
| `pdf` | ذخیره PDF | Write valid PDF with correct RTL and actual amounts; confirm overwrite; no posting. |
| `line-detail` | جزئیات ردیف | Remove from printed paper; preview is read-only and no table action column. |
| `overview` | نمای کلی | Navigate to dashboard after dirty guard; do not save/post implicitly. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Use correct source, effective version, RTL shaping and pagination; drafts watermarked; no webview or browser print in final app.

### 2.49 `setup` — راه‌اندازی کسب‌وکار
Original mockup primary caption: **شروع کار**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `browse` | انتخاب مسیر | Choose writable local data directory; validate no overwrite. |
| `next` | بعدی | Validate current wizard step and advance, no partial live business. |
| `back-step` | قبلی | Return one wizard step preserving inputs. |
| `create` | شروع کار | Atomically initialize database/migrations, chart, owner credentials, default warehouse and settings; open login or authenticated dashboard after success. |
| `restore` | بازیابی نسخه قبلی | Open recovery flow, never initialize over existing data. |
| `cancel` | انصراف | Discard uncommitted setup or remove temporary initialization after confirmation. |
| `overview-hidden` | نمای کلی | Remove mockup navigation; unauthenticated users cannot enter dashboard. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Create schema, accounts, defaults and owner once; no demo data unless explicitly requested.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.50 `login` — ورود به برنامه
Original mockup primary caption: **ورود**.
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `business` | کسب‌وکار | Select existing local business database safely; no automatic login. |
| `username` | نام کاربری | Set login identifier. |
| `password` | رمز عبور | Masked input; never log or persist plaintext. |
| `show` | نمایش / مخفی کردن رمز | Toggle masking only. |
| `login` | ورود | Verify credentials and active user, establish scoped session, open dashboard; failure stays on login. |
| `create` | ایجاد کسب‌وکار | Open setup wizard. |
| `restore` | بازیابی | Open authorized recovery, do not bypass existing business authentication. |
| `exit` | خروج | Close application without login. |
| `language` | زبان | Change pre-login locale only. |
| `overview-hidden` | نمای کلی | Remove mockup navigation; unauthenticated users cannot enter dashboard. |

Original layout columns: Form, cards or detail layout as described below.

Additional domain acceptance: Rate limit failed attempts; never log passwords; lock session; no online dependency.

All editable form fields from the mockup must be bound to the typed draft model, validate on input and save, and never silently mutate a posted record. Required fields and optional notes must persist on successful save; a rejected save preserves input.

### 2.51 `appearance` — appearance
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `theme` | پوسته | Light/Dark/System; update draft rendering immediately; System follows OS only; default System or Light fallback. |
| `accent` | رنگ اصلی | Preset or custom HEX; validate contrast, update all semantic accent tokens; default #087F70. |
| `font` | فونت رابط | Select installed/approved local family and Persian fallback; rebuild atlas safely, warn unavailable. |
| `table-font` | فونت جدول | Select independent numeric/table family; do not change general font. |
| `font-size` | اندازه فونت | Numeric input and distinct minus/plus: 10–24 logical px, default 14, step 1; clamp and reflow. |
| `table-size` | اندازه فونت جدول | 10–24 px default 13; adjust table text only. |
| `icon-size` | اندازه آیکون | Numeric input and minus/plus: 12–32 px, default 18; update all icons, preserve hit targets. |
| `scale` | مقیاس رابط | 80–150%, default 100%, step 5; combine once with OS DPI, reflow. |
| `density` | تراکم | Compact/Comfortable/Spacious; adjust paddings, gaps and rows. |
| `radius` | گردی گوشه‌ها | 0–16 px default 8; update compatible components. |
| `sidebar-mode` | نوار کناری | Expanded/icons-only; reflow, preserve active route and tooltips. |
| `sidebar-width` | عرض نوار کناری | 180–320 px default 240, expanded only. |
| `zebra` | رنگ متناوب ردیف‌ها | Toggle alternating table background. |
| `grid` | خطوط جدول | Toggle row/column grid lines independently of zebra. |
| `header-contrast` | کنتراست سربرگ | Toggle stronger table header separation. |
| `row-height` | ارتفاع ردیف | 24–56 px; clamp for text size and hit area. |
| `motion` | انیمیشن | Toggle optional motion; no impact on financial actions. |
| `reduced-motion` | کاهش حرکت | Disable decorative motion even when animation enabled. |
| `speed` | سرعت انیمیشن | 0–200%, default 100%; zero disables optional animation. |
| `contrast` | کنتراست بالا | Standard/high; recompute readable foreground and focus outlines. |
| `language` | زبان | Persian/English; update strings and preview; no data translation. |
| `direction` | جهت رابط | Auto/RTL/LTR; mirror layout and verify actual bidi editing. |
| `digits` | اعداد | Persian/Latin display only; canonical values unchanged. |
| `grouping` | جداکننده اعداد | Toggle grouping presentation only. |
| `preview` | پیش‌نمایش زنده | Render draft tokens across buttons, chart, sidebar, table, text, focus and disabled states; sample data only. |
| `apply` | اعمال | Validate and atomically persist preferences for current user; update all screens; remain on page and set new rollback baseline. |
| `save-close` | ذخیره و بستن | Apply successfully then return to settings; on failure remain. |
| `cancel` | انصراف | Restore last applied baseline, discard only unsaved appearance draft. |
| `reset` | بازنشانی پیش‌فرض | Confirm then reset draft tokens only; do not persist until Apply. |
| `export` | خروجی تم | Export versioned visual-token JSON of current draft, no financial data or credentials. |
| `import` | ورود تم | Read local JSON, validate version/types/ranges/contrast; stage only; on failure preserve existing draft. |
| `font-size-minus` | − | Decrease only font-size by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `font-size-plus` | + | Increase only font-size by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `table-size-minus` | − | Decrease only table-size by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `table-size-plus` | + | Increase only table-size by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `icon-size-minus` | − | Decrease only icon-size by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `icon-size-plus` | + | Increase only icon-size by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `scale-minus` | − | Decrease only scale by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `scale-plus` | + | Increase only scale by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `radius-minus` | − | Decrease only radius by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `radius-plus` | + | Increase only radius by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `sidebar-width-minus` | − | Decrease only sidebar-width by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `sidebar-width-plus` | + | Increase only sidebar-width by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `row-height-minus` | − | Decrease only row-height by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `row-height-plus` | + | Increase only row-height by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `speed-minus` | − | Decrease only speed by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |
| `speed-plus` | + | Increase only speed by its configured step (scale 5 percentage points, others 1 unit); clamp at bound, update input and preview, no persistence until Apply. |

### 2.52 `picker-product` — picker-product
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `search` | جست‌وجو / بارکد | Search normalized SKU/name/barcode; filter eligible product IDs. |
| `select` | انتخاب | Return selected product ID and unit/price snapshot to originating draft only. |
| `new` | کالای جدید | Open product-edit modal and return new saved ID; preserve caller draft. |
| `cancel` | انصراف | Close picker without modifying caller. |

### 2.53 `picker-contact` — picker-contact
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `search` | جست‌وجو | Search normalized contact identifiers and show actual balance. |
| `select` | انتخاب | Return selected contact ID to caller; no balance change. |
| `new` | شخص جدید | Create contact in modal and return ID on successful save. |
| `cancel` | انصراف | Close without selection. |

### 2.54 `master-dialog` — master-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `save` | ذخیره | Validate typed entity (warehouse/unit/category/cash account/GL account/user), unique identifiers and dependencies; create/update exactly that entity; no stock or cash balance write. |
| `archive` | غیرفعال | Check dependencies and archive selected typed entity only. |
| `cancel` | انصراف | Discard modal draft. |

### 2.55 `correction-dialog` — correction-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `reason` | دلیل اصلاح | Require nonempty audit reason. |
| `preview` | پیش‌نمایش آثار | Compute old reversal and replacement, dependent allocation/return/valuation impact without writes. |
| `confirm` | تأیید اصلاح | Revalidate version and dependencies inside write transaction; reverse and replace, audit and refresh; block unsafe historical replay. |
| `cancel` | انصراف | Close and leave original unchanged. |

### 2.56 `void-dialog` — void-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `reason` | دلیل ابطال | Require nonempty audit reason. |
| `preview` | پیش‌نمایش ابطال | Show exact reversal effects and dependent blockers. |
| `confirm` | تأیید ابطال | Atomically post reversal, update lifecycle and audit; never delete posted document. |
| `cancel` | انصراف | Close with no changes. |

### 2.57 `allocation-dialog` — allocation-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `amount` | مبلغ تخصیص | Edit exact amount for selected eligible invoice; validate remaining. |
| `auto` | تخصیص خودکار | Stage oldest-due-first allocation plan. |
| `clear` | پاک کردن | Clear staged allocations only. |
| `confirm` | تأیید تخصیص | Return allocation plan to payment draft; no cash posting. |
| `cancel` | انصراف | Restore caller allocation draft unchanged. |

### 2.58 `export-dialog` — export-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `format` | فرمت | Select CSV/XLSX/PDF; use genuine format writer, not renamed file. |
| `path` | مسیر | Select writable local destination. |
| `scope` | محدوده | Default all filtered rows; optional explicit selected rows only. |
| `export` | خروجی | Write actual authorized snapshot atomically; confirm overwrite, show actual path/error. |
| `cancel` | انصراف | No output file or business mutation. |

### 2.59 `cheque-transition` — cheque-transition
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `date` | تاریخ عملیات | Validate event date and open period. |
| `account` | حساب | Select event-specific clearing/bank account if required. |
| `reason` | دلیل | Require reason for bounce/cancel. |
| `preview` | پیش‌نمایش | Show event-specific journal and resulting state. |
| `confirm` | تأیید | Post requested transition once for selected cheque and expected state; never generic save. |
| `cancel` | انصراف | Leave cheque unchanged. |

### 2.60 `role-dialog` — role-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `permission` | مجوز | Toggle selected permission in role draft only. |
| `save` | ذخیره | Authorize and persist permission set; preserve last owner access, audit changes. |
| `cancel` | انصراف | Discard draft. |

### 2.61 `password-dialog` — password-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `password` | رمز جدید | Masked input, validate policy and confirmation; never log. |
| `save` | تغییر رمز | Authorize, hash and update selected user credentials; invalidate sessions as required. |
| `cancel` | انصراف | Discard and clear plaintext buffers. |

### 2.62 `opening-dialog` — opening-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `add` | افزودن ردیف | Add typed opening account/contact/stock line. |
| `remove` | حذف ردیف | Remove draft opening line. |
| `validate` | اعتبارسنجی | Check balanced totals, contact dimensions, quantities/costs and duplicate opening. |
| `post` | ثبت افتتاحیه | Atomically post balanced opening and corresponding stock; no repeated opening. |
| `cancel` | انصراف | Discard draft only. |

### 2.63 `journal-detail` — journal-detail
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `source` | سند مبدأ | Open exact operational source by typed ID. |
| `print` | چاپ | Print selected journal snapshot. |
| `export` | خروجی | Export selected journal lines. |
| `reverse` | سند معکوس | Only manual posted journal, open reversal dialog; generated journal routes to source correction. |
| `back` | بازگشت | Return to origin without changes. |

### 2.64 `payment-detail` — payment-detail
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `invoice` | فاکتور مرتبط | Open exact allocated invoice. |
| `print` | چاپ رسید | Print this payment voucher. |
| `correct` | اصلاح | Open payment-specific revision flow. |
| `void` | ابطال | Open payment-specific reversal flow. |
| `back` | بازگشت | Return to origin. |

### 2.65 `cash-detail` — cash-detail
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `detail` | جزئیات گردش | Open selected typed payment/transfer/journal source. |
| `export` | خروجی | Export account-scoped transactions. |
| `print` | چاپ | Print account ledger. |
| `back` | بازگشت | Return to cash list. |

### 2.66 `confirm-dialog` — confirm-dialog
| Action ID (local) | Visible label / control | Required handler behavior and acceptance oracle |
|---|---|---|
| `confirm` | تأیید | Execute only typed pending command shown in dialog with selected ID and expected version; no default destructive Enter. |
| `cancel` | انصراف | Clear pending command and return focus. |
| `retry` | تلاش مجدد | Retry same failed command and idempotency key after revalidation, never a different action. |

## 3. Supplemental field and feature inventory (previous requirements)

The following original specification is included to preserve field-level details and features that are not separate buttons. Any ambiguous route or conflicting behavior is overridden by sections 0–2. Do not create a second button for a synonym of an existing action; map it to the same semantic ID when intent is identical. For a genuinely different control, register a new unique ID and add tests. In particular split generic `Print/Export`, `Edit/Correct`, `Receive/Pay`, `New/Transfer`, and `Save/Post` into distinct commands or a chooser with explicit child commands.
## 1. Global shell and shared interaction contract

- Sidebar: every module opens the corresponding screen; active route highlighted; collapse/expand; persist width and collapsed state. Hide gallery navigation in production. Breadcrumbs navigate to real parents. Back returns to origin with filters/selection retained.
- Global search: searchable contacts, products, invoices and commands; results show type and ID; Enter opens selected result; Escape dismisses. Normalize Persian/Arabic digits, ی/ي and ک/ك for lookup without mutating original values.
- Top bar: theme shortcut toggles effective light/dark mode and persists user choice; shield/lock opens security or locks session (choose explicit label); notification button if present opens real low-stock and due-date alerts; user menu opens profile, switch business, lock and logout.
- Native title bar: minimize, maximize/restore, close; confirm unsaved work before closing. No background busy loop.
- Lists: Search, status/date/type filters, Apply/Reset, column sorting, resizable columns, pagination/virtualized rows, row Details and context menu, Export CSV/XLSX where implemented. Export current filtered result (all matching rows, not just visible page); show progress/error and destination. Context menus expose only valid actions.
- Forms: Save draft (where relevant), Post, Cancel, Back; required indicators, inline validation, keyboard navigation, disabled/loading state during writes; preserve input after failure. Confirm destructive actions with reason. Show success only after commit.
- Keyboard defaults: Ctrl+K search, Ctrl+N contextual new, Ctrl+S save draft or master data, Ctrl+P print, Escape dismiss, Tab/Shift+Tab traversal. Posting requires deliberate action; no accidental Enter posting.
- Common document actions: Details opens correct type and ID; Duplicate copies editable fields into a new draft without payment/return links; Correct posted creates revision and compensating entries; Void reverses effects after dependency checks; Delete only unposted draft; Print current effective version or explicitly selected historical version.
- States: loading, empty, no results, permission denied, validation error, database busy, failure with retry, success. Never use a placeholder toast or hard-coded sample values as implementation.

## 2. Screen-by-screen requirements

### 2.1 `dashboard` — نمای کلی

**Purpose:** Live business overview.

**Mockup primary action:** فاکتور فروش جدید.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- New sales invoice → sale-edit.
- Quick purchase → purchase-edit.
- Receive money → payment-edit preselected Receipt.
- Return → return-edit.
- Recent document Details → actual source document.
- Low stock → inventory filtered below threshold.
- Overdue / View debtors → report-contacts filtered overdue.
- Period selector → recompute flow metrics.
- Refresh → reload committed data.

**Rules / acceptance:** Sales and purchase charts are net of returns; distinguish period flows from balances as of period end; click KPI to drill down.



### 2.2 `contacts` — اشخاص

**Purpose:** Find and manage customers and suppliers.

**Mockup primary action:** شخص جدید.

**Visible table columns:** کد | نام شخص | شماره تماس | نوع | مانده حساب | وضعیت

**Controls and behavior:**
- New contact → contact-edit.
- Details / double-click → contact.
- Edit → contact-edit with selected ID.
- Archive / Reactivate → confirm and change status.
- Export → filtered contacts.
- Search → name, normalized phone, national ID, company, code.
- Type/status/balance filters → narrow list.
- Clear filters → reset.

**Rules / acceptance:** One contact can be both customer and supplier; never delete a referenced contact; show debit/credit clearly.



### 2.3 `contact` — پرونده علی رضایی

**Purpose:** Complete account dossier.

**Mockup primary action:** فاکتور جدید.

**Visible table columns:** تاریخ | سند | شرح | بدهکار | بستانکار | مانده

**Controls and behavior:**
- New invoice → sale-edit with contact.
- New purchase → purchase-edit with contact.
- Edit person → contact-edit.
- Receive / Pay → payment-edit with direction.
- Return → select eligible source invoice.
- Print statement → print in statement mode.
- Tabs Ledger / Invoices / Payments / Returns / Info → contact-scoped data.
- Date filter → opening and running balance.
- Details → correct source type.
- Export statement → selected date range.

**Rules / acceptance:** Never navigate to unfiltered global lists from profile tabs; net balance = receivable minus payable with advances included; distinguish outstanding invoice balances from contact net balance.



### 2.4 `contact-edit` — شخص جدید / ویرایش

**Purpose:** Create or edit person.

**Mockup primary action:** ذخیره شخص.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Save person → validate and persist.
- Cancel / Back → discard with dirty confirmation.
- Set opening balance → opening journal wizard.
- Clear optional fields → local draft only. Fields: code, name, company, type, mobile, phone, national/tax ID, address, postal code, credit limit, opening amount/direction, notes, status.

**Rules / acceptance:** Opening balance is a posted opening document, not a mutable field; duplicate phone/name warning, unique contact code; preserve historical identity snapshots.



### 2.5 `sales` — فروش

**Purpose:** Manage sales invoices and quotations.

**Mockup primary action:** سند جدید.

**Visible table columns:** شماره سند | تاریخ | طرف حساب | مبلغ (تومان) | مانده | وضعیت

**Controls and behavior:**
- New document → sale-edit.
- New quotation → quotation.
- Details → invoice-view.
- Edit draft → sale-edit.
- Correct posted → revision flow.
- Duplicate → new draft.
- Return → return-edit.
- Receive → payment-edit.
- Print → print.
- Void → confirmation and reversal.
- Delete draft → confirm.
- Export → filtered rows.
- filter by date, contact, document status, settlement.

**Rules / acceptance:** Settlement status is derived separately from lifecycle; quotations have no stock or accounting effects.



### 2.6 `purchases` — خرید

**Purpose:** Manage supplier invoices.

**Mockup primary action:** سند جدید.

**Visible table columns:** شماره سند | تاریخ | طرف حساب | مبلغ (تومان) | مانده | وضعیت

**Controls and behavior:**
- New document → purchase-edit.
- Details → invoice-view purchase mode.
- Edit / Correct / Duplicate / Void / Delete draft → common document flow.
- Return purchase → return-edit purchase mode.
- Pay supplier → payment-edit.
- Print / Export → actual selected data.
- Filter by supplier, date and status.

**Rules / acceptance:** Posted purchases increase stock and payable, not revenue.



### 2.7 `returns` — مرجوعی

**Purpose:** List return documents.

**Mockup primary action:** سند جدید.

**Visible table columns:** شماره سند | تاریخ | طرف حساب | مبلغ (تومان) | مانده | وضعیت

**Controls and behavior:**
- New document → choose sales/purchase return then return-edit.
- Details → invoice-view return mode.
- Open source → original invoice.
- Edit / Correct / Void / Delete draft → common document flow.
- Refund / Receive refund → payment-edit.
- Print / Export.
- filter by direction, person, reason, date and status.

**Rules / acceptance:** Cumulative quantity cannot exceed eligible original line quantity; preserve source links.



### 2.8 `sale-edit` — فاکتور فروش

**Purpose:** Create or revise sales invoice.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Add row → searchable product picker.
- Remove row → remove draft line.
- Edit quantity/price/discount/tax → recalculate.
- Select customer / New customer → lookup or contact-edit modal.
- Select warehouse → available quantities.
- Save draft → no posting.
- Post → validate, preview and atomically post.
- Cancel → dirty confirmation.
- Print preview → draft watermark if unposted.
- Payment method/account/amount and due date → optional linked receipt.
- Notes → persist.

**Rules / acceptance:** Show available stock, line totals, subtotal, allocated discount, tax, total, received and outstanding. Block negative stock and invalid amounts; anonymous sales must settle fully.



### 2.9 `purchase-edit` — فاکتور خرید

**Purpose:** Create or revise purchase invoice.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Add / Remove row.
- Supplier picker / New supplier.
- Warehouse picker.
- Quantity, unit cost, discount, tax, freight and landed cost inputs → recalculation.
- Save draft.
- Post → purchase movements and journal.
- Payment account / amount → optional linked payment.
- Due date.
- Print preview.
- Cancel.

**Rules / acceptance:** Allocate eligible landed costs deterministically; distinguish recoverable tax from inventory cost; purchase increases inventory.



### 2.10 `return-edit` — سند مرجوعی

**Purpose:** Independent partial or full return.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Return type selector → sales or purchase.
- Source invoice picker → load contact and eligible original lines.
- Add eligible line / Remove line.
- Return all → set remaining eligible quantities.
- Quantity → recalculate prorated original net price/tax.
- Reason / Condition / Destination warehouse → required as appropriate.
- Refund amount/account → optional payment.
- Save draft.
- Post.
- Cancel.
- Open source.
- Print preview.

**Rules / acceptance:** Do not allow arbitrary new products or unapproved price changes; damaged goods not sellable; sales return restores original cost; purchase return cannot create negative stock.



### 2.11 `quotation` — پیش‌فاکتور

**Purpose:** Non-posting sales offer.

**Mockup primary action:** ذخیره پیش‌فاکتور.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Add / Remove line.
- Customer and warehouse selectors.
- quantity/price/discount/tax.
- Valid until.
- Save quotation.
- Convert to sale → new linked draft with current stock validation.
- Duplicate.
- Print.
- Cancel / mark expired.

**Rules / acceptance:** No stock reservation or ledger impact by default; do not treat as invoice until separate sale is posted.



### 2.12 `invoice-view` — جزئیات سند فروش

**Purpose:** Read-only effective document and revision history.

**Mockup primary action:** اصلاح سند.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Correct document → appropriate editor revision mode.
- Return → return-edit.
- Receive/Pay/Refund → payment-edit.
- Print → print.
- History → audit scoped to document.
- Void → reason, dependency check, confirmation.
- Open source / related documents → correct route.
- Duplicate → new draft.
- Edit draft / Delete draft only when draft.
- Back → originating list.

**Rules / acceptance:** Render type-specific fields, original and revised versions, settlement allocations, journal links and stock effects; no generic sales-only hardcoded view.



### 2.13 `products` — کالا و خدمات

**Purpose:** Product/service catalog.

**Mockup primary action:** کالای جدید.

**Visible table columns:** کد کالا | نام کالا | واحد | موجودی | قیمت فروش | وضعیت

**Controls and behavior:**
- New product → product-edit.
- Details / Edit → product-edit or read-only details.
- Kardex → stock-ledger selected product.
- Purchase / Sale → corresponding draft prefilled.
- Archive / Reactivate.
- Export.
- Search SKU/barcode/name.
- Filter category/type/stock status.

**Rules / acceptance:** Service has no stock; stock quantity read-only; unique SKU and nonempty name.



### 2.14 `product-edit` — شناسنامه کالا

**Purpose:** Product or service master data.

**Mockup primary action:** ذخیره کالا.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Save product.
- Cancel.
- Category / Unit manager → create/select.
- Barcode add/remove.
- Image select/remove.
- Opening stock → stock-adjust opening mode.
- View Kardex → stock-ledger. Fields: SKU, name, barcode, type, category, unit, default selling price, last purchase price (read-only after transactions), min stock, tax, notes, status.

**Rules / acceptance:** Do not change unit/type after movements unless safe migration; no direct edit of inventory cost or quantity.



### 2.15 `inventory` — موجودی انبار

**Purpose:** Current stock and valuation.

**Mockup primary action:** تعدیل موجودی.

**Visible table columns:** کالا | انبار | موجودی | حداقل | بهای واحد | ارزش موجودی

**Controls and behavior:**
- Adjust stock → stock-adjust.
- Purchase → purchase-edit.
- Count → stock-count.
- Transfer → stock-transfer.
- Details / Kardex → stock-ledger scoped product/warehouse.
- Export.
- Warehouse/category/status filters.
- Refresh.

**Rules / acceptance:** Show on-hand and sellable separately; valuation from ledger; no direct editing quantity.



### 2.16 `warehouses` — انبارها

**Purpose:** Manage storage locations.

**Mockup primary action:** انبار جدید.

**Visible table columns:** کد | نام انبار | نوع | تعداد اقلام | وضعیت

**Controls and behavior:**
- New warehouse → modal.
- Edit → modal.
- View inventory → inventory filtered.
- Transfer → stock-transfer.
- Archive / Reactivate.
- Export. Fields: unique code, name, type, address, notes, active.

**Rules / acceptance:** Block archive with nonzero stock or active dependencies; damaged warehouse not available for normal sales.



### 2.17 `stock-ledger` — کاردکس کالا

**Purpose:** Trace product movements.

**Mockup primary action:** خروجی.

**Visible table columns:** تاریخ | سند | ورود | خروج | مانده | بهای واحد

**Controls and behavior:**
- Product / warehouse / date / movement type filters.
- Apply / Reset.
- Details → source document.
- Export.
- Print.
- Back to inventory.

**Rules / acceptance:** Show opening quantity/value, inbound/outbound, running balance and cost; deterministic ordering; do not hide reversal rows.



### 2.18 `stock-adjust` — تعدیل / رسید و حواله

**Purpose:** Manual receipt, issue, opening or adjustment.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Operation selector → receipt/issue/opening/scrap/adjust.
- Warehouse picker.
- Date and reason.
- Add product / Remove row.
- Quantity and inbound unit cost.
- Preview difference and value.
- Save draft.
- Post.
- Cancel.

**Rules / acceptance:** Require reason and balancing account; adjustment uses explicit delta; no fictitious supplier purchase; outgoing cost from ledger.



### 2.19 `stock-count` — انبارگردانی

**Purpose:** Physical stock count.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Select warehouse and snapshot date.
- Load products.
- Add product.
- Enter counted quantity.
- Mark uncounted / Reset row.
- Recalculate variances.
- Save draft.
- Review adjustments.
- Post → linked stock adjustment.
- Cancel.
- Print count sheet.

**Rules / acceptance:** Uncounted is not zero; verify snapshot has not become stale; posting must not duplicate count adjustments.



### 2.20 `stock-transfer` — انتقال انبار

**Purpose:** Move stock between warehouses.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Source / destination pickers.
- Date/reason.
- Add / Remove product.
- Quantity input.
- Preview availability and cost.
- Save draft.
- Post.
- Cancel.

**Rules / acceptance:** Distinct warehouses; paired issue/receipt at carried cost; no change in total quantity/value or person balance.



### 2.21 `payments` — دریافت و پرداخت

**Purpose:** Receipts, payments and refunds.

**Mockup primary action:** دریافت / پرداخت جدید.

**Visible table columns:** شماره | تاریخ | شخص | نوع | مبلغ | حساب

**Controls and behavior:**
- New receipt/payment → payment-edit.
- Details → payment detail.
- Edit draft / Correct / Void.
- Print receipt.
- Export.
- Search reference/person.
- filter direction/account/date/status.
- Open invoice.

**Rules / acceptance:** Allocation changes invoice settlement, not additional journal posting; no physical stock impact.



### 2.22 `payment-edit` — ثبت دریافت یا پرداخت

**Purpose:** Record money movement against contact.

**Mockup primary action:** ثبت سند.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Direction selector (receive/pay/refund).
- Person picker.
- Amount.
- Cash/bank account.
- Date.
- Method.
- Reference.
- Allocate to invoices → editable allocation rows.
- Auto allocate oldest due → preview.
- Clear allocations → leave unapplied credit.
- Save draft.
- Post/Record.
- Cancel.
- Print receipt.

**Rules / acceptance:** Positive amount, allocation sum <= payment and eligible outstanding; no duplicate receipt when linked to invoice; unapplied advances retained.



### 2.23 `cash` — صندوق و بانک

**Purpose:** Cash and bank accounts.

**Mockup primary action:** حساب جدید.

**Visible table columns:** نام حساب | نوع | موجودی | وضعیت

**Controls and behavior:**
- New account → modal.
- Edit metadata.
- Details / Transactions → account ledger.
- Transfer → cash-transfer.
- Receive / Pay → payment-edit.
- Reconcile → balance comparison.
- Archive.
- Export. Fields: name, account type, optional bank details, linked ledger account.

**Rules / acceptance:** Opening money balance requires journal; cash/account balances calculated from posted ledger; no editable balance.



### 2.24 `cash-transfer` — انتقال وجه

**Purpose:** Transfer between own accounts.

**Mockup primary action:** ثبت انتقال.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Source/destination select.
- Amount/date/reference/notes.
- Fee and fee expense account.
- Preview.
- Save draft.
- Post transfer.
- Cancel.

**Rules / acceptance:** Different accounts; debit destination and credit source, fee separately; no customer debt or revenue.



### 2.25 `expenses` — هزینه و درآمد

**Purpose:** Other income and operating expenses.

**Mockup primary action:** ثبت هزینه / درآمد.

**Visible table columns:** تاریخ | شرح | نوع | مبلغ | حساب

**Controls and behavior:**
- New expense/income → expense-edit.
- Details.
- Edit draft / Correct / Void.
- Print.
- Export.
- category/date/type/account filters.

**Rules / acceptance:** Do not count product sales again as miscellaneous income; distinguish paid vs accrued expenses.



### 2.26 `expense-edit` — ثبت هزینه / درآمد

**Purpose:** Record non-sales income or expense.

**Mockup primary action:** ثبت سند.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Type/category/account/date/amount/person/notes.
- Paid or accrued selector.
- Attach evidence.
- Save draft.
- Post.
- Cancel.
- Print.

**Rules / acceptance:** Select correct expense/revenue and cash or payable/receivable account; no inventory effects.



### 2.27 `cheques` — چک‌ها

**Purpose:** Manage received and issued cheques.

**Mockup primary action:** چک جدید.

**Visible table columns:** شماره | شخص | نوع | سررسید | مبلغ | وضعیت

**Controls and behavior:**
- New cheque → cheque-edit.
- Details.
- Deposit / Clear / Bounce / Cancel → explicit state transition with date and journal preview.
- Print.
- Export.
- filter by direction/status/due date/person.

**Rules / acceptance:** State transitions are auditable and atomic; uncleared cheque not cash; no double recognition.



### 2.28 `cheque-edit` — ثبت چک

**Purpose:** Enter cheque details.

**Mockup primary action:** ذخیره چک.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Direction, person, cheque number, bank, amount, issue date, due date, linked invoice, notes.
- Save draft.
- Register cheque.
- Cancel.
- Open linked invoice.

**Rules / acceptance:** Status read-only after registration; transition via dedicated actions; duplicate bank/number warning; journal policy documented.



### 2.29 `accounts` — کدینگ حساب‌ها

**Purpose:** Chart of accounts.

**Mockup primary action:** حساب جدید.

**Visible table columns:** کد | نام حساب | گروه | ماهیت

**Controls and behavior:**
- New account → modal.
- Add child.
- Edit name/code where permitted.
- Expand / Collapse tree.
- View ledger → report-ledger.
- Archive.
- Export.

**Rules / acceptance:** Unique code, parent cycle prevention; protected system accounts; no posting to non-leaf accounts.



### 2.30 `journal` — اسناد حسابداری

**Purpose:** Accounting journal list.

**Mockup primary action:** سند دستی.

**Visible table columns:** شماره | تاریخ | شرح | بدهکار | بستانکار | وضعیت

**Controls and behavior:**
- New manual journal → journal-edit.
- Details → read-only journal.
- Open source.
- Edit draft.
- Reverse manual posted entry.
- Print / Export.
- filter source/account/date/status.

**Rules / acceptance:** Automatically generated journals cannot be edited independently; correct the source document.



### 2.31 `journal-edit` — سند حسابداری دستی

**Purpose:** Manual double-entry journal.

**Mockup primary action:** ثبت قطعی.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Date/description.
- Add line / Remove line.
- Account and required contact selector.
- Debit/credit inputs.
- Calculate totals/difference.
- Save draft.
- Post.
- Cancel.
- Print preview.

**Rules / acceptance:** At least two valid nonzero lines, exactly one positive side per line, equal sums; restrict control accounts to approved workflows.



### 2.32 `reports` — گزارش‌ها

**Purpose:** Report navigation hub.

**Mockup primary action:** خروجی گزارش.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Report tiles → report-contacts, report-sales, report-stock, report-profit, report-balance, report-trial, report-ledger, report-cash, report-returns.
- Search report names.
- Export report → select report and options, not fake combined report.

**Rules / acceptance:** Remember last filters per report; report permissions apply to routes and data.



### 2.33 `report-contacts` — بدهکاران و بستانکاران

**Purpose:** Receivables, payables and aging.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** شخص | بدهکار | بستانکار | سررسید

**Controls and behavior:**
- As-of date / person / type / overdue filter.
- Run.
- Reset.
- Open contact.
- Open invoice.
- Print / Export.

**Rules / acceptance:** Show gross receivables/payables and net position separately; aging by outstanding allocation as of date.



### 2.34 `report-sales` — گزارش خرید و فروش

**Purpose:** Sales, purchases and gross profit summary.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** دوره | فروش خالص | خرید خالص | سود ناخالص

**Controls and behavior:**
- Date range, grouping day/month/person/product, warehouse.
- Run.
- Reset.
- Drill to invoices.
- Print / Export.

**Rules / acceptance:** Net of returns; exclude drafts; COGS from recorded cost, not current price.



### 2.35 `report-stock` — ارزش موجودی

**Purpose:** Inventory value and low stock.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** کالا | تعداد | بهای واحد | ارزش

**Controls and behavior:**
- As-of date, warehouse, product/category, low stock filter.
- Run.
- Reset.
- Open Kardex.
- Print / Export.

**Rules / acceptance:** Historical quantity/value must reconcile with ledger and inventory GL.



### 2.36 `report-profit` — سود و زیان

**Purpose:** Profit and loss.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** عنوان | مبلغ

**Controls and behavior:**
- Date range.
- Run.
- Reset.
- Expand account groups.
- Drill ledger.
- Print / Export.

**Rules / acceptance:** Revenue minus returns/discounts and COGS, plus other income minus expenses; exclude recoverable taxes.



### 2.37 `report-balance` — ترازنامه

**Purpose:** Balance sheet.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** حساب | مبلغ

**Controls and behavior:**
- As-of date.
- Run.
- Reset.
- Expand groups.
- Drill ledger.
- Print / Export.

**Rules / acceptance:** Assets = liabilities + equity including current result; report opening balances and retained earnings.



### 2.38 `report-trial` — تراز آزمایشی

**Purpose:** Trial balance.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** حساب | بدهکار | بستانکار

**Controls and behavior:**
- Date range, level, include zero accounts.
- Run.
- Reset.
- Open ledger.
- Print / Export.

**Rules / acceptance:** Opening, period debit/credit and closing totals; show reconciliation error if unbalanced.



### 2.39 `report-ledger` — دفتر کل و معین

**Purpose:** General and subsidiary ledger.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** تاریخ | حساب | بدهکار | بستانکار

**Controls and behavior:**
- Account/contact/date selectors.
- Run.
- Reset.
- Open journal/source.
- Print / Export.

**Rules / acceptance:** Opening and running balance; deterministic ordering; contact filter applies to subledger.



### 2.40 `report-cash` — گردش نقدینگی

**Purpose:** Cash and bank movement report.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** عنوان | ورود | خروج

**Controls and behavior:**
- Date range/account/category.
- Run.
- Reset.
- Open payment/transfer.
- Print / Export.

**Rules / acceptance:** Separate internal transfers from external inflow/outflow; opening and closing totals.



### 2.41 `report-returns` — گزارش مرجوعی

**Purpose:** Return analysis.

**Mockup primary action:** چاپ / خروجی.

**Visible table columns:** کالا | تعداد | علت | مبلغ

**Controls and behavior:**
- Date/type/product/person/reason/condition filters.
- Run.
- Reset.
- Open return/source.
- Print / Export.

**Rules / acceptance:** Show sales vs purchase returns separately; quantities and net amounts derived from effective documents.



### 2.42 `settings` — تنظیمات

**Purpose:** Settings hub and business preferences.

**Mockup primary action:** ذخیره تنظیمات.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Save settings → validate.
- Appearance → dedicated appearance page.
- Business info → edit legal name/address/logo.
- Currency/date preferences.
- Default warehouse/account.
- Document numbering.
- Backup / Fiscal / Users → routes.
- About → version/build/licenses.
- Reset section → confirmation.

**Rules / acceptance:** Separate per-user UI preferences from business-wide accounting policy; prevent numbering collisions; display currency conversion must not rewrite financial data.



### 2.43 `fiscal` — دوره مالی و افتتاحیه

**Purpose:** Fiscal periods and opening balances.

**Mockup primary action:** ذخیره.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- New fiscal year/period.
- Edit open dates.
- Opening balances wizard → accounts, contacts, inventory.
- Validate opening.
- Post opening.
- Close period → reconciliation and confirmation.
- Reopen → authorized reason and audit.
- Save.
- Cancel.

**Rules / acceptance:** No overlapping periods; closed periods locked; opening journal balanced and inventory opening synchronized.



### 2.44 `backup` — پشتیبان‌گیری و بازیابی

**Purpose:** Protect and recover data.

**Mockup primary action:** پشتیبان جدید.

**Visible table columns:** نام فایل | تاریخ | حجم | وضعیت

**Controls and behavior:**
- New backup → consistent SQLite backup.
- Choose folder.
- Schedule / retention settings.
- Verify → integrity and manifest check.
- Restore → inspect, pre-restore backup, confirm, restart/reopen.
- Open folder.
- Delete backup → confirmation and retention guard.
- Details.
- Export log.

**Rules / acceptance:** Never copy live WAL database blindly; restore failure must preserve current database; no destructive path traversal.



### 2.45 `audit` — تاریخچه اصلاحات

**Purpose:** Trace activity and document revisions.

**Mockup primary action:** خروجی.

**Visible table columns:** زمان | کاربر | سند | عملیات | دلیل

**Controls and behavior:**
- Search actor/document/reason.
- Date/action filters.
- Details → before/after diff.
- Open document.
- Export.
- Refresh.

**Rules / acceptance:** Append-only, permission protected; redact credentials; no delete/edit actions.



### 2.46 `users` — کاربران و دسترسی

**Purpose:** Local user and role management.

**Mockup primary action:** کاربر جدید.

**Visible table columns:** نام | نقش | وضعیت

**Controls and behavior:**
- New user → modal.
- Edit profile.
- Assign role → permissions matrix.
- Reset password.
- Disable / Enable.
- View activity → audit.
- Save / Cancel.

**Rules / acceptance:** No plaintext passwords; last active owner cannot be disabled; enforce permissions in service layer.



### 2.47 `print` — پیش‌نمایش چاپ فاکتور

**Purpose:** Native print and export preview.

**Mockup primary action:** چاپ.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Document type/source selector when opened standalone.
- Paper A4/A5/thermal.
- Orientation/margins.
- Printer selector.
- Zoom.
- Previous/Next page.
- Print → OS print pipeline.
- Save PDF.
- Back.
- Toggle optional notes/signature/logo.

**Rules / acceptance:** Use correct source, effective version, RTL shaping and pagination; drafts watermarked; no webview or browser print in final app.



### 2.48 `setup` — راه‌اندازی کسب‌وکار

**Purpose:** First-run business creation.

**Mockup primary action:** شروع کار.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Business name, location, currency, language, fiscal dates, default warehouse, owner credentials, storage path.
- Browse path.
- Next/Back.
- Create/Start → atomic initialization.
- Cancel.
- Restore existing backup → backup flow.

**Rules / acceptance:** Create schema, accounts, defaults and owner once; no demo data unless explicitly requested.



### 2.49 `login` — ورود به برنامه

**Purpose:** Local authentication.

**Mockup primary action:** ورود.

**Visible table columns:** Form, cards or detail layout as described below.

**Controls and behavior:**
- Business selector.
- Username/password.
- Show/hide password.
- Login.
- Create business → setup.
- Restore backup → authorized recovery flow.
- Exit.
- Language selector.

**Rules / acceptance:** Rate limit failed attempts; never log passwords; lock session; no online dependency.



### 2.50 `appearance` — Appearance / ظاهر برنامه (NEW)
**Purpose:** Dedicated, per-user customization page reachable via Settings > Appearance and the user menu. Do not mix visual preferences with financial rules. Implement actual CUI rendering changes, not merely stored values.

| Control | Behavior / default / range |
|---|---|
| Theme | Light / Dark / System; default System when supported, otherwise Light; react to OS changes only in System mode. |
| Accent color | Presets teal, blue, violet, green, amber, rose; custom HEX picker with contrast validation; default Helium teal #087F70. |
| Font family | Bundled or installed fonts with Persian fallback; select UI and numeric/table font independently; show unavailable-font warning. |
| Base font size | Numeric input and +/- stepper, 10–24 logical px, default 14, step 1. |
| Table font size | 10–24 px, default 13; independent of general text. |
| Icon size | Numeric input and +/- stepper, 12–32 px, default 18; affects sidebar, toolbar and controls with appropriate hit targets. |
| UI scale | 80–150%, step 5%, default 100%; multiply OS DPI scale carefully; avoid double scaling. |
| Density | Compact / Comfortable / Spacious; default Comfortable; adjust rows, gaps and control padding. |
| Corner radius | 0–16 logical px, default 8. |
| Sidebar | Expanded / icons-only; width 180–320 px when expanded, default 240; show labels/tooltips. |
| Table appearance | Zebra rows, grid lines, header contrast, row height 24–56 px; keep minimum usable hit area. |
| Motion | Enable animations, reduced motion; animation speed 0–200%, default 100%; zero disables optional animations. |
| Contrast | Standard / High contrast; ensure readable foreground/background and focus outlines. |
| Language & direction | Persian / English; Auto / RTL / LTR; auto follows locale. Persist language and preview mixed Persian/Latin text. |
| Number display | Persian/Latin digits, grouping separator; affects presentation only. |
| Live preview | Sample sidebar, buttons, input, data grid, status tags, chart, Persian text and numeric amounts. Reflect draft settings immediately. |
| Apply | Validate and persist preferences atomically, update all open screens without restart where possible. |
| Save & Close | Apply then return to settings. |
| Cancel | Restore pre-edit visual state; leave persisted values untouched. |
| Reset to defaults | Reset draft only; confirm before applying. |
| Export theme | Save versioned JSON containing visual tokens only, no business data. |
| Import theme | Parse and validate schema, preview before applying; reject invalid or unsupported values. |

**Implementation:** central `UiPreferences` and `ThemeTokens`; CUI theme adapter maps tokens to supported APIs; extend custom widgets when required. Rebuild font atlas safely on font/scale change; clamp layout, invalidate caches, maintain focus and avoid stale pointers. Persist per local user (or global pre-login defaults) using a versioned preferences table/file. Store settings separately from ledger. No network resources. Verify every control on Windows and Linux, at 1024×768 and high DPI; test switching themes repeatedly, rollback, persistence across restart and correct Persian shaping. If CUI lacks an API, implement it or report a concrete blocker; never silently ignore a setting.

## 3. Additional dialogs / supporting screens (required, not separate original mockups)
- Product picker: search, barcode, available quantity and price, Select/Cancel, New product; preserve draft invoice.
- Contact picker: search normalized identifiers, show current balance, Select/Cancel, New contact.
- Warehouse, unit, category and cash-account editors: New/Edit/Archive, Save/Cancel, dependency checks.
- Document correction dialog: reason, affected stock/ledger/allocations/returns, preview, confirm/cancel; reject unsafe dependent edits. No destructive rewrite.
- Payment allocation dialog: open invoices, available amount, allocate, auto-allocate, clear, confirm/cancel.
- Journal detail and account transaction detail: read-only lines, source link, print/export, contextual reversal only when permitted.
- Cheque transition dialog: event date, account, reason, preview entries, confirm/cancel.
- Role editor: permission matrix, save/cancel, protect owner; password reset dialog; session lock.
- Export dialog: format, filtered scope, path, overwrite confirmation, export/cancel. PDF/printing must preserve text and layout; XLSX is a real workbook, never renamed CSV.
- Error/confirmation dialogs: meaningful action, consequence, cancel default for destructive actions; no raw database errors to users.

## 4. Core financial and inventory behavior
- Use integer minor currency units (e.g. rials) and checked fixed-point quantities/costs; no binary floating point for money. Define rounding and overflow policy, deterministic remainder allocation, currency display conversion. Use exact arithmetic in database aggregates too.
- Posting uses one SQLite transaction with foreign keys, prepared statements, unique idempotency key and sequence allocation. On any failure roll back document, movements, journals, payment allocation and audit together. Use write-lock strategy appropriate to SQLite.
- Double-entry: sale Dr receivable / Cr sales (and tax if applicable), Dr COGS / Cr inventory; purchase Dr inventory (and eligible input tax) / Cr payable; receipt Dr cash / Cr receivable; payment Dr payable / Cr cash. Returns reverse appropriate revenue/tax/cost or payable/inventory; refunds are separate cash events. Transfers preserve total stock; stock adjustments use authorized offset accounts.
- Contacts may have simultaneous receivables and payables; show both and net balance, without silently offsetting open invoices. Settlement status derived from allocations and returns. Opening balances use balanced journals.
- Inventory ledger authoritative: store source document and line, warehouse, signed quantity, signed value, cost snapshot, effective date and ordering. Moving weighted average per product/warehouse; use original recorded cost for sales returns. Purchase returns use documented valuation policy and post any required variance. Damaged goods route separately and impairment is explicit.
- Documents: draft → posted; posted → corrected/voided via immutable reversal and replacement, with audit. Validate returns and allocations; block unsafe revisions. For backdated changes, deterministic recosting and compensating journals in open periods or reject with clear explanation; never rewrite closed period history. No negative stock in chronological replay. Prevent double posting and excess returns.
- Source links must be typed and ID-based, never inferred from visible labels. All reports derive from posted effective entries, including necessary reversals, excluding drafts.
- SQLite backup API, integrity checks, versioned migrations, safe restore, local authentication with vetted password hashing, permission checks in services, and no credentials in logs. Single-instance policy and clean shutdown.

## 5. Agent implementation instructions
- Inspect existing repository and exact CUI version/API first. Use native CUI components and custom draw APIs, no HTML/WebView. CMake + C11 + SQLite C API. Separate `ui/`, `application/`, `domain/`, `db/`, `platform/`, `tests/`, `assets/`.
- Use stable IDs for controls and rows, not translated labels; maintain UI state outside frame loop. No per-frame SQL queries, unbounded allocations or redundant font rebuilding. Use background work only when needed and marshal results to UI thread. Virtualize tables and cache reports with explicit invalidation.
- Before full UI implementation, validate Persian shaping, bidirectional editing, caret selection, IME, fallback fonts, printing/PDF. CUI support may require extensions with HarfBuzz/FriBidi or equivalent. Do not claim RTL support from mirroring alone.
- Preserve original mockup layout and tokens where practical; replace branding with Helium. Appearance is a new functional screen; design it using existing component patterns. Do not add a web runtime. Pin dependencies and document licenses. Do not ship unlicensed fonts.
- Implement phases: shell/preferences and localization; contacts/products; accounting and inventory core; invoices/returns; treasury; reports; admin/backup/print; packaging. Add migrations, tests and documentation at every phase.
- Track each screen/control in `FEATURE_MATRIX.md` with status (not started / implemented / tested / blocked), handler, service, test and actual evidence. Never mark a button complete solely because it renders. Explicitly document any unsupported feature.

## 6. End-to-end acceptance tests
1. Start clean offline, create business, owner, warehouse and contact; search using name and normalized phone.
2. Purchase 100 units at 60,000 toman each on credit: stock 100, supplier payable 6,000,000 toman. Sell 5 at 100,000 on credit: stock 95, customer receivable 500,000, COGS 300,000. Receive 100,000: receivable 400,000. Return 2 healthy units: stock 97, receivable 200,000, net sales 300,000, net COGS 180,000, gross profit 120,000 (no taxes/discounts). All journals balance.
3. Reject return beyond remaining 3 units; reject sale beyond available stock; verify rollback and no duplicated posting after double click.
4. Correct a posted invoice with dependent returns/allocations: block unsafe change or safely reconcile within transaction; retain previous version; verify ledger and stock.
5. Transfer stock across warehouses; total quantity/value unchanged. Count and adjust stock once; uncounted rows untouched.
6. Close fiscal period; reject direct edits/backdated postings affecting it. Verify trial balance and balance sheet reconciliation.
7. Verify every list action and every page filter against real data, correct source routing, empty/error states, and export/print contents.
8. Apply each Appearance control independently; test preview, cancel, reset, invalid theme import, restart persistence, DPI and RTL/LTR; ensure accounting values unchanged.
9. Test backup/restore with WAL, migration failure, disk full and database busy conditions; verify data preserved.
10. Run C sanitizers (ASan/UBSan), unit/integration/UI smoke tests, native release builds on both target platforms. Measure total memory and idle CPU on low-end hardware; aim for <50 MB working memory as an engineering target, not a guaranteed result. Record method and observed results.

## 7. Definition of done
A screen is done only when all visible controls have real handlers, correct permissions, persistent data where applicable, keyboard and mouse operation, validation, error handling, tests and verified source links. No mock data in production dashboards, no dead buttons, no silent failures. Deliver source, migrations, tests, build instructions, user documentation, feature matrix and known limitations. Formal tax-system integration, payroll, manufacturing and network/cloud deployments are out of scope unless separately approved.

## 4. Mandatory implementation audit and release gate

This revision enumerates **821 named action contracts** across **50 primary screens**, the shell, and supporting contexts. This count includes inputs, navigational actions, and explicit removals; it is not a claim about the number of physical buttons in the running app.

1. Inspect the real repository, enumerate every CUI widget registration, event handler, context menu, toolbar, keyboard shortcut, popup, row action, and dynamically generated control. Include icon-only controls and every appearance stepper. Compare against this document and the original mockups. Do not silently drop working controls.
2. Produce `UI_ACTION_MATRIX.md` and machine-readable `ui_actions.json`: exact screen, control ID, widget/source location, caption, enabled predicate, permission, payload type, handler symbol, service, intended UI destination, expected DB/stock/ledger changes, negative assertion, test ID, status and evidence. Any actual extra control must have an explicit contract before implementation; no unmatched or duplicate/conflicting IDs. Generate a runtime debug inventory and compare with registry in CI.
3. Start with wrong-route regression tests: cash.New vs Transfer; sales.New vs purchases.New; contact.Receive vs Pay; return vs Correct; draft Save vs Post; backup.Create vs Restore; journal.Detail vs Edit; appearance.Apply vs Cancel; print vs export. Use two distinct contacts/invoices/products so incorrect selection cannot pass. Verify real destination AND record ID AND database effects.
4. For every action in section 2, test actual UI event or dispatcher integration. Capture before/after database snapshots for read-only actions (no business changes) and expected journal/stock/cash deltas for writes. Test keyboard and mouse parity, no double fire, modal cancellation, repeated frame rendering, disabled and unauthorized actions. Run ASan/UBSan, migration and restore tests. Confirm correct Persian labels/RTL text editing and actual native print/export. No claim of completion from screenshot alone.
5. E2E fixture: opening stock 100 units at 60,000 toman each; sale five at 100,000 each to contact A on credit → stock 95, AR 500,000, COGS 300,000. Receipt 100,000 → stock 95, AR 400,000, cash +100,000. Return two healthy units → stock 97, AR 200,000, net COGS 180,000, net sales 300,000, gross profit 120,000. Purchase ten at 60,000 from supplier B on credit → stock 107, AP 600,000; A balance unchanged. Verify duplicate post has no effect. Attempt excess return and unsafe correction; assert rollback. Repeat with cash refund, damaged goods, mixed payments, and different warehouses. Reconcile journal and inventory values after every step.
6. Run appearance tests for each control separately, both themes, restart persistence, per-user isolation, numeric min/max, plus/minus independence, live preview, Cancel rollback after Apply, JSON invalid input, 1024×768 and HiDPI. Theme preview must not edit financial data. Unsupported CUI APIs require real adapter/custom implementation or explicit blocker, not a stored-but-unused option.
7. Report remaining failures with exact screen/control ID, actual observed behavior, intended behavior, source file/line and reproducible test. Never mark an untested feature as complete. Preserve the user’s existing database; test on disposable copies and take verified backups before migration.

### Agent delivery

Deliver corrected C source, migrations only as needed, action registry, tests, matrix, reproducible build commands and changelog. Keep a before/after action mapping. No WebView or decorative inactive buttons. This document is a specification, not evidence that the current application has been inspected or fixed.
