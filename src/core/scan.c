/* Barcode/QR decoding for invoice item scanning.
 *
 * Decoding is done by ZXing-C++ when it was found at build time
 * (HELIUM_HAVE_ZXING, wrapper in scan_zxing.cpp): QR, DataMatrix,
 * Aztec, PDF417, EAN-13/8, UPC-A/E, Code128/39/93, ITF, Codabar.
 * Without it hl_barcode_decoder_available() is 0, decode calls fail
 * cleanly, and the UI shows an honest unavailable state while manual
 * and USB-scanner (keyboard wedge) entry keep working.
 *
 * Image files (PNG/JPEG) are loaded with stb_image (public domain,
 * pinned single header fetched at build time like the font). */
#include "helium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HELIUM_HAVE_STB_IMAGE
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#endif

#ifdef HELIUM_HAVE_ZXING
int hl_zxing_decode_gray(const unsigned char *gray, int width, int height,
                         int stride, char *out_text, size_t text_cap,
                         char *out_format, size_t format_cap);
#endif

int hl_barcode_decoder_available(void) {
#ifdef HELIUM_HAVE_ZXING
    return 1;
#else
    return 0;
#endif
}

int hl_barcode_decode_gray(const unsigned char *gray, int width, int height,
                           int stride, char *out_text, size_t text_cap,
                           char *out_format, size_t format_cap) {
    if (!gray || width <= 0 || height <= 0 || width > 16384 ||
        height > 16384 || (stride > 0 && stride < width))
        return HL_ERR_VALIDATION;
    if (out_text && text_cap) out_text[0] = 0;
    if (out_format && format_cap) out_format[0] = 0;
#ifdef HELIUM_HAVE_ZXING
    return hl_zxing_decode_gray(gray, width, height,
                                stride > 0 ? stride : width,
                                out_text, text_cap, out_format, format_cap);
#else
    (void)stride;
    return HL_ERR;
#endif
}

static unsigned char *read_whole(const char *path, size_t *out_size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 64L * 1024 * 1024) { fclose(f); return NULL; }
    unsigned char *buf = malloc((size_t)n);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    *out_size = (size_t)n;
    return buf;
}

int hl_barcode_load_image_gray(const char *path, unsigned char **out_gray,
                               int *out_width, int *out_height) {
    if (!path || !out_gray) return HL_ERR_VALIDATION;
    *out_gray = NULL;
#ifndef HELIUM_HAVE_STB_IMAGE
    return HL_ERR;
#else
    size_t size = 0;
    unsigned char *bytes = read_whole(path, &size);
    if (!bytes) return HL_ERR_NOT_FOUND;
    int w = 0, h = 0, comp = 0;
    unsigned char *gray = stbi_load_from_memory(bytes, (int)size, &w, &h,
                                                &comp, 1);
    free(bytes);
    if (!gray || w <= 0 || h <= 0) {
        if (gray) stbi_image_free(gray);
        return HL_ERR_VALIDATION;
    }
    if (w > 8192 || h > 8192 || (long long)w * h > 64LL * 1024 * 1024) {
        stbi_image_free(gray);
        return HL_ERR_VALIDATION;
    }
    *out_gray = gray;
    if (out_width) *out_width = w;
    if (out_height) *out_height = h;
    return HL_OK;
#endif
}

int hl_image_decode_memory_rgba(const unsigned char *data, size_t size,
                                unsigned char **out_rgba, int *out_width,
                                int *out_height) {
    if (!data || !size || !out_rgba || size > 64u * 1024 * 1024)
        return HL_ERR_VALIDATION;
    *out_rgba = NULL;
#ifndef HELIUM_HAVE_STB_IMAGE
    return HL_ERR;
#else
    int w = 0, h = 0, comp = 0;
    unsigned char *rgba = stbi_load_from_memory(data, (int)size, &w, &h,
                                                &comp, 4);
    if (!rgba || w <= 0 || h <= 0) {
        if (rgba) stbi_image_free(rgba);
        return HL_ERR_VALIDATION;
    }
    if (w > 8192 || h > 8192 || (long long)w * h > 64LL * 1024 * 1024) {
        stbi_image_free(rgba);
        return HL_ERR_VALIDATION;
    }
    *out_rgba = rgba;
    if (out_width) *out_width = w;
    if (out_height) *out_height = h;
    return HL_OK;
#endif
}

void hl_barcode_image_free(void *pixels) {
#ifdef HELIUM_HAVE_STB_IMAGE
    stbi_image_free(pixels);
#else
    free(pixels);
#endif
}

int hl_barcode_decode_image_file(const char *path, char *out_text,
                                 size_t text_cap, char *out_format,
                                 size_t format_cap) {
    unsigned char *gray = NULL;
    int w = 0, h = 0;
    int rc = hl_barcode_load_image_gray(path, &gray, &w, &h);
    if (rc != HL_OK) return rc;
    rc = hl_barcode_decode_gray(gray, w, h, w, out_text, text_cap,
                                out_format, format_cap);
    hl_barcode_image_free(gray);
    return rc;
}
