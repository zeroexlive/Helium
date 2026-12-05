/* Zoom (بزرگ‌نمایی): clamp/step/presets, theme JSON back-compat
 * (legacy ui.scale-only files, ui.zoom-only files, invalid values),
 * and persistence across reopen. */
#include "helium.h"
#include "../src/ui/zoom.h"
#include "../src/ui/action_dispatch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}
static int setting_int(hl_db *db, const char *key) {
    char v[64] = "";
    if (hl_get_setting(db, key, v, sizeof v) != HL_OK) return -1;
    return atoi(v);
}

int main(void) {
    /* Clamp / step / presets / factor. */
    CHECK(hl_zoom_clamp(10) == HL_ZOOM_MIN);
    CHECK(hl_zoom_clamp(50) == 50);
    CHECK(hl_zoom_clamp(100) == 100);
    CHECK(hl_zoom_clamp(200) == 200);
    CHECK(hl_zoom_clamp(999) == HL_ZOOM_MAX);
    CHECK(hl_zoom_step(100, +1) == 110);
    CHECK(hl_zoom_step(100, -1) == 90);
    CHECK(hl_zoom_step(200, +1) == 200);
    CHECK(hl_zoom_step(50, -1) == 50);
    CHECK(hl_zoom_step(75, +1) == 85);
    for (int i = 0; i < HL_ZOOM_PRESET_COUNT; i++) {
        CHECK(hl_zoom_is_preset(HL_ZOOM_PRESETS[i]));
        CHECK(HL_ZOOM_PRESETS[i] >= HL_ZOOM_MIN &&
              HL_ZOOM_PRESETS[i] <= HL_ZOOM_MAX);
    }
    CHECK(hl_zoom_is_preset(75) && hl_zoom_is_preset(200));
    CHECK(!hl_zoom_is_preset(110));
    CHECK(hl_zoom_factor(100) == 1.0f);
    CHECK(hl_zoom_factor(150) == 1.5f);
    CHECK(hl_zoom_factor(999) == 2.0f);
    /* Dispatch registry knows the zoom actions. */
    int h = 0;
    CHECK(hl_action_resolve("shell.zoom-in", &h) && h == HL_ACT_APPEARANCE);
    CHECK(hl_action_resolve("shell.zoom-out", &h));
    CHECK(hl_action_resolve("shell.zoom-reset", &h));
    CHECK(hl_action_resolve("appearance.zoom", &h));
    CHECK(hl_action_resolve("appearance.zoom-plus", &h));
    CHECK(hl_action_resolve("appearance.zoom-minus", &h));
    CHECK(hl_action_resolve("appearance.zoom-preset", &h));

    const char *db_path = "/tmp/helium-zoom-test.db";
    const char *theme_path = "/tmp/helium-zoom-theme.json";
    unlink(db_path);
    char err[256] = "";
    hl_db *db = hl_open(db_path, err, sizeof err);
    CHECK(db != NULL);
    if (!db) return 1;
    /* Legacy theme file: only ui.scale (old 80-150 range). */
    write_file(theme_path,
               "{\"helium_theme\":1,\"preferences\":{\"ui.scale\":\"125\"}}\n");
    CHECK(hl_theme_import(db, theme_path) == HL_OK);
    CHECK(setting_int(db, "ui.scale") == 125);
    CHECK(setting_int(db, "ui.zoom") == 125); /* mirror synced */
    /* New theme file: only ui.zoom, full 50-200 range. */
    write_file(theme_path,
               "{\"helium_theme\":1,\"preferences\":{\"ui.zoom\":\"175\"}}\n");
    CHECK(hl_theme_import(db, theme_path) == HL_OK);
    CHECK(setting_int(db, "ui.zoom") == 175);
    CHECK(setting_int(db, "ui.scale") == 175);
    /* Both present and differing: ui.zoom wins, pair synced. */
    write_file(theme_path,
               "{\"helium_theme\":1,\"preferences\":"
               "{\"ui.scale\":\"80\",\"ui.zoom\":\"150\"}}\n");
    CHECK(hl_theme_import(db, theme_path) == HL_OK);
    CHECK(setting_int(db, "ui.zoom") == 150);
    CHECK(setting_int(db, "ui.scale") == 150);
    /* Out-of-range zoom rejected, stored value unchanged. */
    write_file(theme_path,
               "{\"helium_theme\":1,\"preferences\":{\"ui.zoom\":\"250\"}}\n");
    CHECK(hl_theme_import(db, theme_path) != HL_OK);
    CHECK(setting_int(db, "ui.zoom") == 150);
    write_file(theme_path,
               "{\"helium_theme\":1,\"preferences\":{\"ui.scale\":\"30\"}}\n");
    CHECK(hl_theme_import(db, theme_path) != HL_OK);
    CHECK(setting_int(db, "ui.scale") == 150);
    /* Export carries explicit ui.zoom (and legacy ui.scale). */
    CHECK(hl_theme_export(db, theme_path) == HL_OK);
    {
        char buf[4096] = "";
        FILE *f = fopen(theme_path, "rb");
        CHECK(f != NULL);
        if (f) { size_t n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; fclose(f); }
        CHECK(strstr(buf, "\"ui.zoom\": \"150\"") != NULL);
        CHECK(strstr(buf, "\"ui.scale\": \"150\"") != NULL);
    }
    hl_close(db);
    /* Persistence across reopen (restart). */
    db = hl_open(db_path, err, sizeof err);
    CHECK(db != NULL);
    if (db) {
        CHECK(setting_int(db, "ui.zoom") == 150);
        CHECK(setting_int(db, "ui.scale") == 150);
        hl_close(db);
    }
    unlink(db_path);
    unlink(theme_path);
    printf(failures ? "zoom: %d failures\n" : "zoom: all passed\n", failures);
    return failures ? 1 : 0;
}
