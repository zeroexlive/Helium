/* Minimal platform layer: the only place POSIX/Win32 differences live.
 * Everything else in core/UI/tests uses these helpers so the same C11
 * sources build with GCC/Clang on Linux and MSVC on Windows. */
#ifndef HL_PLATFORM_H
#define HL_PLATFORM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#endif

static inline int hl_plat_mkdir(const char *path) {
#if defined(_WIN32)
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static inline int hl_plat_remove(const char *path) { return remove(path); }

/* Create every parent directory of path (both '/' and '\\' separators,
 * so Windows paths from dialogs and POSIX paths both work). */
static inline void hl_plat_ensure_parents(const char *path) {
    char buf[1024];
    if (!path || strlen(path) >= sizeof buf) return;
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char sep = *p;
            *p = 0;
            /* Skip a bare drive ("C:") or empty UNC prefix. */
            if (buf[0] && !(buf[1] == ':' && buf[2] == 0))
                hl_plat_mkdir(buf);
            *p = sep;
        }
    }
}

static inline int hl_plat_file_size(const char *path, long long *size) {
#if defined(_WIN32)
    struct _stat64 sb;
    if (_stat64(path, &sb) != 0) return -1;
    if (size) *size = (long long)sb.st_size;
#else
    struct stat sb;
    if (stat(path, &sb) != 0) return -1;
    if (size) *size = (long long)sb.st_size;
#endif
    return 0;
}

static inline int hl_plat_is_dir(const char *path) {
#if defined(_WIN32)
    struct _stat64 sb;
    return _stat64(path, &sb) == 0 && (sb.st_mode & _S_IFMT) == _S_IFDIR;
#else
    struct stat sb;
    return stat(path, &sb) == 0 && S_ISDIR(sb.st_mode);
#endif
}

/* Rename over an existing (empty/unconfigured) destination. POSIX
 * rename() replaces; MSVC rename() does not, so use MoveFileEx. */
static inline int hl_plat_rename_replace(const char *from, const char *to) {
#if defined(_WIN32)
    return MoveFileExA(from, to,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
               ? 0
               : -1;
#else
    return rename(from, to);
#endif
}

/* Publish from -> to refusing to overwrite an existing destination.
 * POSIX link() is atomic and fails if `to` exists (caller unlinks the
 * temp name afterwards); Windows MoveFileEx without REPLACE_EXISTING
 * has the same refuse-overwrite semantics and moves the file. */
static inline int hl_plat_publish_no_replace(const char *from,
                                             const char *to) {
#if defined(_WIN32)
    return MoveFileExA(from, to, MOVEFILE_WRITE_THROUGH) ? 0 : -1;
#else
    return link(from, to);
#endif
}

static inline void hl_plat_localtime(const time_t *t, struct tm *out) {
#if defined(_WIN32)
    localtime_s(out, t);
#else
    localtime_r(t, out);
#endif
}

static inline void hl_plat_gmtime(const time_t *t, struct tm *out) {
#if defined(_WIN32)
    gmtime_s(out, t);
#else
    gmtime_r(t, out);
#endif
}

static inline int hl_plat_chmod_private(const char *path) {
#if defined(_WIN32)
    (void)path; /* NTFS ACLs inherit from the user profile directory. */
    return 0;
#else
    return chmod(path, 0600);
#endif
}

/* Directory containing the running executable, for relocatable
 * installs (bin/helium + share/helium/...). Returns 0 on success. */
static inline int hl_plat_exe_dir(char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    out[0] = 0;
#if defined(_WIN32)
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    if (n == 0 || n >= cap) return -1;
#elif defined(__linux__)
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    if (n <= 0) return -1;
    out[n] = 0;
#else
    return -1;
#endif
    char *slash = strrchr(out, '/');
    char *bslash = strrchr(out, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    if (!slash) return -1;
    if (slash == out) slash[1] = 0; /* root */
    else *slash = 0;
    return 0;
}

/* Per-user data directory: %APPDATA%\Helium on Windows,
 * $XDG_DATA_HOME/helium or ~/.local/share/helium on POSIX. */
static inline int hl_plat_user_data_dir(char *out, size_t cap) {
#if defined(_WIN32)
    const char *base = getenv("APPDATA");
    if (base && *base) {
        snprintf(out, cap, "%s/Helium", base);
        return 0;
    }
    base = getenv("USERPROFILE");
    if (base && *base) {
        snprintf(out, cap, "%s/AppData/Roaming/Helium", base);
        return 0;
    }
    snprintf(out, cap, "Helium");
    return 0;
#else
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg && *xdg) {
        snprintf(out, cap, "%s/helium", xdg);
        return 0;
    }
    const char *home = getenv("HOME");
    snprintf(out, cap, "%s/.local/share/helium", home && *home ? home : ".");
    return 0;
#endif
}

static inline const char *hl_plat_temp_dir(void) {
#if defined(_WIN32)
    const char *d = getenv("TEMP");
    if (!d || !*d) d = getenv("TMP");
    return d && *d ? d : ".";
#else
    const char *d = getenv("TMPDIR");
    return d && *d ? d : "/tmp";
#endif
}

/* Create a uniquely named temp file; path is written to out and the
 * open stream returned (caller closes and removes the file). */
static inline FILE *hl_plat_temp_file(const char *prefix, char *out,
                                      size_t cap) {
#if defined(_WIN32)
    char dir[MAX_PATH];
    DWORD n = GetTempPathA(sizeof dir, dir);
    if (n == 0 || n >= sizeof dir)
        snprintf(dir, sizeof dir, "%s", hl_plat_temp_dir());
    char path[MAX_PATH];
    if (!GetTempFileNameA(dir, prefix ? prefix : "hlm", 0, path))
        return NULL;
    snprintf(out, cap, "%s", path);
    return fopen(out, "wb");
#else
    snprintf(out, cap, "%s/%s-XXXXXX", hl_plat_temp_dir(),
             prefix ? prefix : "helium");
    int fd = mkstemp(out);
    if (fd < 0) return NULL;
    FILE *f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        remove(out);
    }
    return f;
#endif
}

#endif /* HL_PLATFORM_H */
