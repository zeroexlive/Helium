# Helium — Functional UI Specification & Agent Handoff

**Target:** Native desktop, C11 + CUI + SQLite | Windows and Linux | offline-first | Persian/English, RTL/LTR.

This specification is normative. The existing Ledger-CUI-Design-Kit is the visual reference only; rename all user-facing Ledger branding to Helium and use the approved Helium logo. Existing HTML is not production code. All actions below must be real. The original 49 routes are covered, plus a new Appearance route. Additional dialogs and controls are functional requirements proposed to complete the product, not claims that the old mockups contain them.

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
