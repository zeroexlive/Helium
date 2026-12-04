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
- Login is a local route only: no password hashing/roles enforcement yet
  (users table exists; do not rely on it for access control). Single
  business file; business switching is not implemented.
- Backdated stock-affecting edits are not replayed; posted-document
  revision (reverse-and-replace with dependent returns/payments) is not
  implemented — void-by-reversal is available instead.
- Invoice editor selects the first contact/warehouse/cash account and
  products by row order; autocomplete pickers are not implemented yet.
  Return posting uses the latest posted sale recorded in settings.
- Reports are correct derivations from posted ledgers but have no
  date-range controls yet. Balance sheet groups by account group only.
- Windows/MSVC build is untested; verified on Linux with GCC in this VM.
- First opening shows business setup; sample data is never auto-loaded.
  It exists only in `data/sample.sql` and loads on explicit `--seed`.
