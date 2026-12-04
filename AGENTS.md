# AGENTS.md
- Native C11/CMake/SQLite/CUI only; no webview/Electron/Python runtime.
- Money is int64 minor units, quantities int64 milli-units; never float.
- UI must call core services; no ad-hoc financial mutations in UI code.
- Inspect actual CUI headers before using functions; CUI is pinned.
- Run core tests (and ASan build) before claiming completion.
- Do not claim production readiness or tax compliance.
