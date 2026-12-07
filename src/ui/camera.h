/* Camera capture for barcode scanning.
 *
 * Linux: V4L2 (mmap streaming, YUYV/GREY/RGB24/BGR24/MJPEG) on a
 * worker thread. Windows: Media Foundation (IMFSourceReader,
 * RGB32/NV12/YUY2) on a worker thread. Frames are converted to
 * RGBA + grayscale and the latest frame is handed to the UI thread.
 * Other platforms: honest unavailable stub (image-file and manual
 * entry still work). */
#ifndef HELIUM_CAMERA_H
#define HELIUM_CAMERA_H
#include <stddef.h>
#include <stdint.h>

typedef struct HlCamera HlCamera;

/* 1 when this build/platform has camera capture at all. */
int hl_camera_supported(void);
/* List devices: out[] receives opaque selector tokens to pass to
 * hl_camera_start, labels[] (may be NULL) human-readable names
 * (device path on Linux, friendly name on Windows). Returns count. */
int hl_camera_list(char out[][64], char labels[][64], int cap);
/* Start capture on device token (NULL/empty = first). On failure
 * returns NULL and err holds a Persian message. */
HlCamera *hl_camera_start(const char *device, char *err, size_t err_cap);
void hl_camera_stop(HlCamera *cam);
/* Copy the latest frame if newer than *seq_io (updated on copy).
 * rgba/gray buffers are caller-owned and grown via realloc when
 * needed (caps in bytes). Returns 1 when copied. */
int hl_camera_latest(HlCamera *cam, uint64_t *seq_io,
                     unsigned char **rgba, size_t *rgba_cap,
                     unsigned char **gray, size_t *gray_cap,
                     int *width, int *height);
/* Persian status/error text ("" while running normally). */
void hl_camera_status(HlCamera *cam, char *out, size_t cap);

#endif
