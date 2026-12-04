# Limitations (honest list)

- Alpha software. Not production-ready, not audited, no regulatory or
  Iranian tax compliance claim. Tax integration and payroll are out of scope.
- Persian text: CUI `CUI_TEXT_SHAPING` shapes static RTL lines
  experimentally. RTL text *editing* (cursor movement, selection, mixed
  Latin/Persian caret mapping) is not supported by CUI today; inputs accept
  text but caret behavior in Persian fields is unverified. A system
  Persian-capable font is required (Noto Sans/Kufi Arabic detected at
  runtime); no font is bundled.
- Printing: no native print pipeline yet. The print route previews the
  invoice and exports CSV/text; A4/A5/thermal templates and PDF export are
  not implemented.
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
- Sample data is seeded on first run (marked sample) to match the design
  references; delete the database file for an empty start.
