# Limitations (honest list)

- Alpha software. Not production-ready, not audited, no regulatory or
  Iranian tax compliance claim. Tax integration and payroll are out of scope.
- Persian text: static text and all text fields render shaped/joined via
  CUI `CUI_TEXT_SHAPING` plus a custom RTL text field (logical-order UTF-8
  buffers, cluster backspace/delete, cursor movement, selection,
  copy/cut/paste, Tab order) in Vazirmatn (see README). Remaining limits:
  no IME composition handling of our own (committed text only), caret
  placement in heavily mixed-direction strings is approximate, and
  multi-line note fields edit as a single logical line.
- Printing: invoice PDF export is implemented (A4/A5/80mm thermal,
  multi-page with repeated table header, embedded subset Vazirmatn) via
  Cairo/Pango when those libraries are found at build time
  (`HELIUM_PDF`, default on; without them the export returns a clear
  error). There is still no direct-to-printer pipeline; print the PDF
  with the OS viewer. Windows PDF build is untested.
- Login: owner password is PBKDF2-HMAC-SHA256 hashed (OpenSSL; clear
  error when not built) and verified when set; lock forces the login
  route. No rate limiting, business selector, or full role matrix yet
  (viewer role is blocked from posting in the UI only). Single business
  file; business switching is not implemented.
- Backdated stock-affecting edits are not replayed; posted-document
  revision (reverse-and-replace with dependent returns/payments) is not
  implemented — void-by-reversal is available instead.
- Invoice/payment/stock forms have searchable pickers; return source is
  chosen by document number (no source picker/eligible-lines UI yet).
  Appearance Latin-digit display and full English LTR localization are
  partial (preference stored; brand/direction only). XLSX export, report
  date controls, posted-document revision, and direct printing are not
  implemented. See FEATURE_MATRIX.md for the full per-route audit.
- Reports are correct derivations from posted ledgers but have no
  date-range controls yet. Balance sheet groups by account group only.
- Responsive layout is verified on Linux/Xvfb screenshots from
  720x520 (minimum window) to 1920x1080 and at 200% zoom; below
  720x520 the window cannot shrink further, and narrow tables hide
  low-priority columns (noted in UI; details/CSV carry all data)
  instead of horizontal scrolling.
- Windows/MSVC build is untested; verified on Linux with GCC in this VM.
- First opening shows business setup; sample data is never auto-loaded.
  It exists only in `data/sample.sql` and loads on explicit `--seed`.

## UI Action Contract v2 status
821 named actions inventoried in `UI_ACTION_MATRIX.md` / `ui_actions.json`:
103 implemented (registered route.action dispatch or explicit removal),
718 partial (real handler exists; full per-action oracle — disabled/stale/
permission/rollback/actual UI event — not yet run per action). Posted
document correction/revision and backdated recosting remain blocked;
Windows/MSVC untested; XLSX and direct-to-printer pipeline not implemented
(CSV + PDF only); full English LTR/Latin digits partial.
