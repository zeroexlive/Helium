# Helium icon pack

44 custom icons, recreated as production SVGs from the approved
Helium icon-pack board (`helium-icon-pack-board-fa.png`, 36 claimed on
the board — the board actually holds 44 cards, and all 44 are built
here). The board is a PNG reference, not vector source, so these are
faithful hand-drawn recreations, not the original artwork.

## Style

- 24×24 grid (`viewBox="0 0 24 24"`), transparent background
- Stroke `#0E4E3B`, width 1.7, round caps and joins
- Solid accent `#22C55E`, soft fill `#DCFCE7`
- No raster content, no text — except the `PDF` badge in
  `pdf-export.svg`, whose badge is white with a red (`#E03E34`)
  border and red letters, as on the board

## Icons

accounting, add, analytics, backup, bank, barcode-scan, calendar,
cashbox, cheque, contacts, customers, dashboard, delete, edit,
expenses, filter, help, income, inventory, make-payment,
notifications, pdf-export, print, product, profit-loss,
purchase-invoice, qr-code, receive-payment, reports, restore,
returns, sales-invoice, search, security, settings, share,
stock-count, stock-transfer, suppliers, support, user-profile,
wallet, warehouse, workspace

## Status

Installed with the app (`share/helium/assets/icons/`). Not wired
into the UI yet — the sidebar, buttons and tiles still use the Lucide
icon font embedded in CUI. Swapping the UI over to these SVGs needs a
loader + mapping change (`icon_for()` in `src/ui/main.c`).

The approved logo (`helium-approved-logo.png`) is already the
embedded logo in `src/helium_mark_asset.h`; `assets/logo.svg` is the
matching mark-only SVG (gradient bars + curved swoosh).
