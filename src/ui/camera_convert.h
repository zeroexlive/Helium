/* Camera frame conversion shared by the Windows Media Foundation
 * backend and its unit tests (tests/test_scan.cpp). Converts one
 * uncompressed frame to freshly allocated RGBA + grayscale buffers.
 *
 * `data` points at the first byte of the frame in memory and
 * `stride` is the signed row pitch: negative means bottom-up rows
 * (the first row in memory is the bottom of the image, as with
 * bottom-up RGB32 DIB-style buffers). stride 0 means tightly packed.
 * YUV formats are BT.601 limited range, as delivered by cameras.
 * Returns 1 on success (outputs malloc'd, caller frees),
 * 0 on invalid input or allocation failure (outputs untouched). */
#ifndef HELIUM_CAMERA_CONVERT_H
#define HELIUM_CAMERA_CONVERT_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    HL_CAM_FMT_RGB32 = 0, /* B,G,R,X byte order (MFVideoFormat_RGB32) */
    HL_CAM_FMT_NV12,      /* Y plane, then interleaved U/V plane */
    HL_CAM_FMT_YUY2       /* packed Y0 U Y1 V */
} HlCamFormat;

static inline int hl_cam_clamp8(int v) {
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

/* BT.601 limited-range YUV to RGB; gray is the expanded luma. */
static inline void hl_cam_yuv_pixel(int y, int u, int v,
                                    unsigned char *px,
                                    unsigned char *gray) {
    int yy = (y - 16) * 1164 / 1000;
    int uu = u - 128, vv = v - 128;
    px[0] = (unsigned char)hl_cam_clamp8(yy + vv * 1596 / 1000);
    px[1] = (unsigned char)hl_cam_clamp8(yy - uu * 391 / 1000 -
                                         vv * 813 / 1000);
    px[2] = (unsigned char)hl_cam_clamp8(yy + uu * 2018 / 1000);
    px[3] = 255;
    *gray = (unsigned char)hl_cam_clamp8(yy);
}

static inline int hl_cam_convert(HlCamFormat fmt,
                                 const unsigned char *data, size_t size,
                                 int width, int height, int stride,
                                 unsigned char **rgba_out,
                                 unsigned char **gray_out) {
    if (!data || !rgba_out || !gray_out) return 0;
    if (width < 2 || height < 2 || width > 4096 || height > 4096)
        return 0;
    if ((size_t)width * (size_t)height > (size_t)16 * 1024 * 1024)
        return 0;
    int min_row = fmt == HL_CAM_FMT_RGB32 ? width * 4
                  : fmt == HL_CAM_FMT_YUY2 ? width * 2
                                           : width;
    if (stride == 0) stride = min_row;
    size_t pitch = stride < 0 ? (size_t)(-(int64_t)stride)
                              : (size_t)stride;
    if (pitch < (size_t)min_row || pitch > (size_t)1 << 20) return 0;
    size_t need;
    if (fmt == HL_CAM_FMT_NV12) {
        int chroma_rows = (height + 1) / 2;
        int uv_row = 2 * ((width + 1) / 2);
        need = pitch * (size_t)height +
               pitch * (size_t)(chroma_rows - 1) + (size_t)uv_row;
    } else {
        need = pitch * (size_t)(height - 1) + (size_t)min_row;
    }
    if (size < need) return 0;

    unsigned char *rgba = (unsigned char *)malloc(
        (size_t)width * (size_t)height * 4);
    unsigned char *gray = (unsigned char *)malloc(
        (size_t)width * (size_t)height);
    if (!rgba || !gray) { free(rgba); free(gray); return 0; }

    for (int y = 0; y < height; y++) {
        int mem_row = stride < 0 ? height - 1 - y : y;
        const unsigned char *row = data + (size_t)mem_row * pitch;
        unsigned char *dst = rgba + (size_t)y * (size_t)width * 4;
        unsigned char *gdst = gray + (size_t)y * (size_t)width;
        if (fmt == HL_CAM_FMT_RGB32) {
            for (int x = 0; x < width; x++) {
                const unsigned char *p = row + (size_t)x * 4;
                unsigned char *px = dst + (size_t)x * 4;
                px[0] = p[2]; px[1] = p[1]; px[2] = p[0]; px[3] = 255;
                gdst[x] = (unsigned char)((px[0] * 299 + px[1] * 587 +
                                           px[2] * 114) / 1000);
            }
        } else if (fmt == HL_CAM_FMT_YUY2) {
            for (int x = 0; x < width; x++) {
                const unsigned char *p = row + (size_t)(x / 2) * 4;
                hl_cam_yuv_pixel(p[(x % 2) * 2], p[1], p[3],
                                 dst + (size_t)x * 4, &gdst[x]);
            }
        } else { /* NV12 */
            int chroma_rows = (height + 1) / 2;
            int cy = y / 2;
            int mem_cy = stride < 0 ? chroma_rows - 1 - cy : cy;
            const unsigned char *uv = data + pitch * (size_t)height +
                                      (size_t)mem_cy * pitch;
            for (int x = 0; x < width; x++) {
                const unsigned char *p = uv + (size_t)(x / 2) * 2;
                hl_cam_yuv_pixel(row[x], p[0], p[1],
                                 dst + (size_t)x * 4, &gdst[x]);
            }
        }
    }
    *rgba_out = rgba;
    *gray_out = gray;
    return 1;
}

#endif
