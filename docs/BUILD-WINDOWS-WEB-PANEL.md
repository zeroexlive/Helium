# Helium — Build instructions: Windows app + web panel

Two separate pieces. The desktop app is C11 + CUI (Windows build below).
The web panel is the Go license server in `server/license/` — admin dashboard
(`/admin`) and affiliate dashboard (`/affiliate`). The desktop app talks to
it at `http://127.0.0.1:8090` by default, so running the panel locally is
also what unblocks the app from its read-only trial-expired state.

Windows CI is green since Build run #32 (main `34fd21c`, 9 Dec 2026): if you
just want to run it, download `helium-windows-x64.zip` (11.8 MB) from the
Actions run instead of building.

## 1. Windows desktop app

### Prerequisites

- Windows 10/11, 64-bit
- Visual Studio 2022 with the "Desktop development with C++" workload (MSVC)
- CMake 3.21 or newer (`cmake --version`)
- Git
- vcpkg (clone it once, e.g. `C:\vcpkg`, and run `bootstrap-vcpkg.bat`)

### Build

```powershell
git clone https://github.com/zeroexlive/Helium.git
cd Helium

# Install the dependencies from the manifest (vcpkg.json):
# openssl, libsodium, sqlite3, pango, cairo, fontconfig, pkgconf,
# nu-book-zxing-cpp. First run takes a long time (30-45 min on CI).
& "C:\vcpkg\vcpkg.exe" install --triplet x64-windows

# Configure (from a Visual Studio Developer PowerShell, or any shell
# with the MSVC tools on PATH). The REQUIRE flags make configure fail
# instead of silently building without PDF/Argon2id/OpenSSL support.
cmake -S . -B build -A x64 `
  "-DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows `
  -DHELIUM_REQUIRE_PDF=ON -DHELIUM_REQUIRE_SODIUM=ON -DHELIUM_REQUIRE_OPENSSL=ON

cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

CUI (v1.5.0, pinned commit) and the Vazirmatn fonts are fetched
automatically at configure time. SQLite comes from vcpkg; if it were
missing, the build falls back to a pinned, hash-verified SQLite 3.46.1
amalgamation. Barcode scanning needs the ZXing wrapper (C++ compiler);
without it the scan dialog shows an honest "unavailable" state and
manual entry still works.

### Run

```powershell
.\build\Release\helium.exe
```

- First run opens onboarding: create a local business, restore a backup,
  or connect to a LAN host as an accountant.
- Data (database, settings) lives in `%APPDATA%\Helium`.
- For the camera barcode scan, allow desktop apps camera access in
  Windows Settings → Privacy & security → Camera.
- Useful flags: `helium.exe --route sale-edit --dark`,
  `helium.exe --db C:\path\helium.db --export-pdf latest C:\invoice.pdf --page a4`.

### Package (what CI does)

```powershell
cmake --install build --config Release --prefix staging
Compress-Archive -Path staging\* -DestinationPath helium-windows-x64.zip
```

The zip contains the exe plus the Windows DLLs it needs.

## 2. Web panel (license server)

The panel is a standalone Go program using only the standard library.
It serves the admin dashboard, the affiliate dashboard, and the
licensing API the desktop app calls. One instance per data directory.

### Prerequisites

- Go 1.23 or newer (`go version`)

### Run

```sh
cd server/license

# 1. Create an admin password hash (password is read from stdin):
go run . hash-password
# -> pbkdf2-sha256$210000$<salt>$<hash>

# 2. Start the server:
HELIUM_LICENSE_ADMIN_PASSWORD_HASH='pbkdf2-sha256$210000$...' \
HELIUM_LICENSE_DATA_DIR=./data \
go run .
# listening on :8090
```

Or build it once and run the binary:

```sh
go build -o helium-license .
HELIUM_LICENSE_ADMIN_PASSWORD_HASH='pbkdf2-sha256$210000$...' \
HELIUM_LICENSE_DATA_DIR=./data ./helium-license
```

Or with Docker (from `server/license/`):

```sh
export HELIUM_LICENSE_ADMIN_PASSWORD_HASH='pbkdf2-sha256$...'
docker compose up -d --build
```

### Open it

- Admin dashboard: http://localhost:8090/admin — log in with the
  password you hashed. Overview stats, businesses, licenses (create —
  the code is shown once), activations, trial claims, notifications,
  affiliates and commissions, security settings (TOTP 2FA), audit log.
- Affiliate dashboard: http://localhost:8090/affiliate — affiliates
  sign in with the username/password the admin gave them (shown once at
  creation). They see only their own referral code, rate, referred
  businesses, commissions, and the licenses they created.
- Health check: http://localhost:8090/api/v1/health — returns the
  server's Ed25519 public key; pin that key in the client.

### Development only

`HELIUM_LICENSE_DEV=1` with no password hash set enables the password
`admin` and prints a loud warning. Never use it in production, and never
expose the dev server to a network.

### Data and backups

The data directory (`./data` by default) holds `store.json` (all state),
`store.json.bak`, `signing_key` (Ed25519 private key — back it up and keep
it secret; losing it invalidates every issued license) and
`session_secret`. Back up the whole directory.

### Useful environment variables

| Variable | Default | Meaning |
| --- | --- | --- |
| `HELIUM_LICENSE_ADDR` | `:8090` | Listen address |
| `HELIUM_LICENSE_DATA_DIR` | `./data` | State, signing key, session secret |
| `HELIUM_LICENSE_ADMIN_PASSWORD_HASH` | — | `sha256:<hex>` or `pbkdf2-sha256$iter$saltb64$hashb64` |
| `HELIUM_LICENSE_ADMIN_TOKEN` | — | Alternative: long random token as admin password |
| `HELIUM_LICENSE_REQUIRE_2FA` | — | `1` forces admin 2FA enrollment |
| `HELIUM_LICENSE_TRUST_PROXY` | — | `1` trusts `X-Forwarded-For` (only behind your own proxy) |

For production, put the server behind HTTPS (reverse proxy): license
codes, business details and the admin password travel over this
connection. Full protocol and API reference: `server/license/README.md`.
