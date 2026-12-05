/* Zoom (بزرگ‌نمایی): one explicit UI zoom percentage.
 *
 * Storage stays backward compatible: the value lives in the existing
 * "ui.scale" setting (older builds wrote 80-150 there) and is mirrored
 * to "ui.zoom" so theme JSON carries an explicit zoom key. There is a
 * single zoom factor: CUI font_scale plus scaled control/row/field
 * dimensions all derive from it, so text is never scaled twice. */
#ifndef HELIUM_ZOOM_H
#define HELIUM_ZOOM_H

#define HL_ZOOM_MIN 50
#define HL_ZOOM_MAX 200
#define HL_ZOOM_DEFAULT 100
#define HL_ZOOM_STEP 10

static const int HL_ZOOM_PRESETS[] = {75, 100, 125, 150, 175, 200};
#define HL_ZOOM_PRESET_COUNT \
    ((int)(sizeof HL_ZOOM_PRESETS / sizeof HL_ZOOM_PRESETS[0]))

static inline int hl_zoom_clamp(int zoom) {
    if (zoom < HL_ZOOM_MIN) return HL_ZOOM_MIN;
    if (zoom > HL_ZOOM_MAX) return HL_ZOOM_MAX;
    return zoom;
}
/* Step by whole HL_ZOOM_STEP increments (dir = +1 / -1), clamped. */
static inline int hl_zoom_step(int zoom, int dir) {
    return hl_zoom_clamp(hl_zoom_clamp(zoom) + dir * HL_ZOOM_STEP);
}
static inline int hl_zoom_is_preset(int zoom) {
    for (int i = 0; i < HL_ZOOM_PRESET_COUNT; i++)
        if (HL_ZOOM_PRESETS[i] == zoom) return 1;
    return 0;
}
static inline float hl_zoom_factor(int zoom) {
    return hl_zoom_clamp(zoom) / 100.0f;
}

#endif
