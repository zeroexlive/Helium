/* Camera capture: Linux V4L2 worker thread, stub elsewhere.
 * See camera.h. No frames leave the machine; decoding is local. */
#include "camera.h"
#include "helium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__)
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <unistd.h>
#include <linux/videodev2.h>

#define HL_CAM_BUFS 4

struct HlCamera {
    int fd;
    pthread_t thread;
    atomic_int stop;
    pthread_mutex_t lock;
    unsigned char *rgba, *gray;
    size_t rgba_cap, gray_cap;
    int width, height;
    uint64_t seq;
    char status[256];
    struct { void *start; size_t length; } bufs[HL_CAM_BUFS];
    int nbufs;
    unsigned int format;
    int stride; /* bytesperline for raw formats */
};

int hl_camera_supported(void) { return 1; }

static int cam_caps_ok(unsigned int caps) {
    return (caps & V4L2_CAP_VIDEO_CAPTURE) &&
           (caps & V4L2_CAP_STREAMING);
}
int hl_camera_list(char out[][64], int cap) {
    int n = 0;
    for (int i = 0; i < 16 && n < cap; i++) {
        char path[64];
        snprintf(path, sizeof path, "/dev/video%d", i);
        int fd = open(path, O_RDWR | O_NONBLOCK);
        if (fd < 0) continue;
        struct v4l2_capability c;
        memset(&c, 0, sizeof c);
        unsigned int caps = 0;
        if (ioctl(fd, VIDIOC_QUERYCAP, &c) == 0)
            caps = (c.capabilities & V4L2_CAP_DEVICE_CAPS)
                       ? c.device_caps : c.capabilities;
        close(fd);
        if (cam_caps_ok(caps))
            snprintf(out[n++], 64, "%s", path);
    }
    return n;
}

static void cam_set_status(HlCamera *cam, const char *msg) {
    pthread_mutex_lock(&cam->lock);
    snprintf(cam->status, sizeof cam->status, "%s", msg);
    pthread_mutex_unlock(&cam->lock);
}

static int xioctl(int fd, unsigned long req, void *arg) {
    int r;
    do { r = ioctl(fd, req, arg); } while (r == -1 && errno == EINTR);
    return r;
}

static unsigned char clamp8(int v) {
    return (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* Convert one frame to RGBA + gray into freshly grown buffers. */
static void cam_convert(HlCamera *cam, const unsigned char *data,
                        size_t size) {
    int w = cam->width, h = cam->height;
    if (w <= 0 || h <= 0) return;
    unsigned char *rgba = NULL, *gray = NULL;
    if (cam->format == V4L2_PIX_FMT_MJPEG ||
        cam->format == V4L2_PIX_FMT_JPEG) {
        int iw = 0, ih = 0;
        if (hl_image_decode_memory_rgba(data, size, &rgba, &iw, &ih) != HL_OK)
            return;
        w = iw; h = ih;
        gray = malloc((size_t)w * h);
        if (!gray) { hl_barcode_image_free(rgba); return; }
        for (int i = 0; i < w * h; i++)
            gray[i] = (unsigned char)((rgba[i * 4] * 299 +
                                       rgba[i * 4 + 1] * 587 +
                                       rgba[i * 4 + 2] * 114) / 1000);
    } else {
        rgba = malloc((size_t)w * h * 4);
        gray = malloc((size_t)w * h);
        if (!rgba || !gray) { free(rgba); free(gray); return; }
        int stride = cam->stride > 0 ? cam->stride : 0;
        if (cam->format == V4L2_PIX_FMT_YUYV) {
            if (!stride) stride = w * 2;
            if (size < (size_t)stride * (h - 1) + (size_t)w * 2) {
                free(rgba); free(gray); return;
            }
            for (int y = 0; y < h; y++)
            for (int x = 0; x + 1 < w; x += 2) {
                int i = y * w + x;
                const unsigned char *p = data + (size_t)y * stride +
                                         (size_t)x * 2;
                int y0 = p[0], u = p[1] - 128, y1 = p[2], v = p[3] - 128;
                int ys[2] = {y0, y1};
                for (int k = 0; k < 2; k++) {
                    int yy = ys[k];
                    unsigned char *px = rgba + (size_t)(i + k) * 4;
                    px[0] = clamp8(yy + (int)(1.402f * v));
                    px[1] = clamp8(yy - (int)(0.344f * u) - (int)(0.714f * v));
                    px[2] = clamp8(yy + (int)(1.772f * u));
                    px[3] = 255;
                    gray[i + k] = (unsigned char)yy;
                }
            }
        } else if (cam->format == V4L2_PIX_FMT_GREY) {
            if (!stride) stride = w;
            if (size < (size_t)stride * (h - 1) + (size_t)w) {
                free(rgba); free(gray); return;
            }
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    int i = y * w + x;
                    unsigned char v = data[(size_t)y * stride + x];
                    rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = v;
                    rgba[i * 4 + 3] = 255;
                    gray[i] = v;
                }
        } else if (cam->format == V4L2_PIX_FMT_RGB24 ||
                   cam->format == V4L2_PIX_FMT_BGR24) {
            if (!stride) stride = w * 3;
            if (size < (size_t)stride * (h - 1) + (size_t)w * 3) {
                free(rgba); free(gray); return;
            }
            int bgr = cam->format == V4L2_PIX_FMT_BGR24;
            for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                const unsigned char *p = data + (size_t)y * stride +
                                         (size_t)x * 3;
                unsigned char *px = rgba + (size_t)i * 4;
                px[0] = p[bgr ? 2 : 0];
                px[1] = p[1];
                px[2] = p[bgr ? 0 : 2];
                px[3] = 255;
                gray[i] = (unsigned char)((px[0] * 299 + px[1] * 587 +
                                           px[2] * 114) / 1000);
            }
        } else {
            free(rgba); free(gray);
            return;
        }
    }
    pthread_mutex_lock(&cam->lock);
    free(cam->rgba);
    free(cam->gray);
    cam->rgba = rgba;
    cam->gray = gray;
    cam->rgba_cap = (size_t)w * h * 4;
    cam->gray_cap = (size_t)w * h;
    cam->width = w;
    cam->height = h;
    cam->seq++;
    pthread_mutex_unlock(&cam->lock);
}

static void *cam_thread(void *arg) {
    HlCamera *cam = arg;
    while (!cam->stop) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(cam->fd, &fds);
        struct timeval tv = {0, 200000};
        int r = select(cam->fd + 1, &fds, NULL, NULL, &tv);
        if (r < 0) {
            if (errno == EINTR) continue;
            cam_set_status(cam, "خطا در دریافت تصویر دوربین.");
            break;
        }
        if (r == 0) continue;
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof buf);
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (xioctl(cam->fd, VIDIOC_DQBUF, &buf) == -1) {
            if (errno == EAGAIN) continue;
            cam_set_status(cam, "خطا در دریافت تصویر دوربین.");
            break;
        }
        if (buf.index < (unsigned)cam->nbufs)
            cam_convert(cam, cam->bufs[buf.index].start, buf.bytesused);
        xioctl(cam->fd, VIDIOC_QBUF, &buf);
    }
    return NULL;
}

HlCamera *hl_camera_start(const char *device, char *err, size_t err_cap) {
    char devs[8][64];
    char path[64];
    if (device && *device) {
        snprintf(path, sizeof path, "%s", device);
    } else {
        int n = hl_camera_list(devs, 8);
        if (!n) {
            if (access("/dev/video0", F_OK) != 0) {
                if (err) snprintf(err, err_cap,
                    "دوربینی یافت نشد؛ اتصال و دسترسی دوربین را بررسی کنید.");
                return NULL;
            }
            /* Exists but unusable/inaccessible: open below reports
             * the precise Persian error (e.g. permission). */
            snprintf(path, sizeof path, "/dev/video0");
        } else {
            snprintf(path, sizeof path, "%s", devs[0]);
        }
    }
    HlCamera *cam = calloc(1, sizeof *cam);
    if (!cam) return NULL;
    pthread_mutex_init(&cam->lock, NULL);
    cam->fd = open(path, O_RDWR | O_NONBLOCK);
    if (cam->fd < 0) {
        if (err) snprintf(err, err_cap,
            errno == EACCES
                ? "دسترسی به دوربین مجاز نیست؛ مجوز دوربین را بررسی کنید."
                : "باز کردن دوربین ممکن نشد؛ دستگاه دیگری را انتخاب کنید.");
        pthread_mutex_destroy(&cam->lock);
        free(cam);
        return NULL;
    }
    struct v4l2_capability cap;
    memset(&cap, 0, sizeof cap);
    if (xioctl(cam->fd, VIDIOC_QUERYCAP, &cap) == -1 ||
        !cam_caps_ok((cap.capabilities & V4L2_CAP_DEVICE_CAPS)
                         ? cap.device_caps : cap.capabilities)) {
        if (err) snprintf(err, err_cap, "این دستگاه دوربین قابل استفاده نیست.");
        close(cam->fd);
        pthread_mutex_destroy(&cam->lock);
        free(cam);
        return NULL;
    }
    /* Prefer YUYV 640x480 (cheap decode), then MJPEG, then others. */
    static const unsigned int prefs[] = {
        V4L2_PIX_FMT_YUYV, V4L2_PIX_FMT_MJPEG, V4L2_PIX_FMT_GREY,
        V4L2_PIX_FMT_RGB24, V4L2_PIX_FMT_BGR24, V4L2_PIX_FMT_JPEG};
    int ok = 0;
    for (size_t i = 0; i < sizeof prefs / sizeof prefs[0] && !ok; i++) {
        struct v4l2_format fmt;
        memset(&fmt, 0, sizeof fmt);
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        fmt.fmt.pix.width = 640;
        fmt.fmt.pix.height = 480;
        fmt.fmt.pix.pixelformat = prefs[i];
        fmt.fmt.pix.field = V4L2_FIELD_NONE;
        if (xioctl(cam->fd, VIDIOC_S_FMT, &fmt) == 0 &&
            fmt.fmt.pix.pixelformat == prefs[i] &&
            fmt.fmt.pix.width >= 160 && fmt.fmt.pix.width <= 1920 &&
            fmt.fmt.pix.height >= 120 && fmt.fmt.pix.height <= 1080) {
            cam->format = prefs[i];
            cam->width = (int)fmt.fmt.pix.width;
            cam->height = (int)fmt.fmt.pix.height;
            cam->stride = (int)fmt.fmt.pix.bytesperline;
            ok = 1;
        }
    }
    if (!ok) {
        if (err) snprintf(err, err_cap,
            "قالب تصویر این دوربین پشتیبانی نمی‌شود.");
        close(cam->fd);
        pthread_mutex_destroy(&cam->lock);
        free(cam);
        return NULL;
    }
    struct v4l2_requestbuffers req;
    memset(&req, 0, sizeof req);
    req.count = HL_CAM_BUFS;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(cam->fd, VIDIOC_REQBUFS, &req) == -1 || req.count < 2) {
        if (err) snprintf(err, err_cap, "راه‌اندازی دوربین ممکن نشد.");
        close(cam->fd);
        pthread_mutex_destroy(&cam->lock);
        free(cam);
        return NULL;
    }
    cam->nbufs = req.count > HL_CAM_BUFS ? HL_CAM_BUFS : (int)req.count;
    for (int i = 0; i < cam->nbufs; i++) {
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof buf);
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = (unsigned)i;
        if (xioctl(cam->fd, VIDIOC_QUERYBUF, &buf) == -1) { cam->nbufs = i; break; }
        cam->bufs[i].length = buf.length;
        cam->bufs[i].start = mmap(NULL, buf.length, PROT_READ | PROT_WRITE,
                                  MAP_SHARED, cam->fd, buf.m.offset);
        if (cam->bufs[i].start == MAP_FAILED) { cam->nbufs = i; break; }
        xioctl(cam->fd, VIDIOC_QBUF, &buf);
    }
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (cam->nbufs < 2 || xioctl(cam->fd, VIDIOC_STREAMON, &type) == -1) {
        if (err) snprintf(err, err_cap, "شروع تصویر دوربین ممکن نشد.");
        for (int i = 0; i < cam->nbufs; i++)
            if (cam->bufs[i].start) munmap(cam->bufs[i].start, cam->bufs[i].length);
        close(cam->fd);
        pthread_mutex_destroy(&cam->lock);
        free(cam);
        return NULL;
    }
    if (pthread_create(&cam->thread, NULL, cam_thread, cam) != 0) {
        if (err) snprintf(err, err_cap, "شروع تصویر دوربین ممکن نشد.");
        xioctl(cam->fd, VIDIOC_STREAMOFF, &type);
        for (int i = 0; i < cam->nbufs; i++)
            munmap(cam->bufs[i].start, cam->bufs[i].length);
        close(cam->fd);
        pthread_mutex_destroy(&cam->lock);
        free(cam);
        return NULL;
    }
    return cam;
}

void hl_camera_stop(HlCamera *cam) {
    if (!cam) return;
    cam->stop = 1;
    pthread_join(cam->thread, NULL);
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    xioctl(cam->fd, VIDIOC_STREAMOFF, &type);
    for (int i = 0; i < cam->nbufs; i++)
        if (cam->bufs[i].start && cam->bufs[i].start != MAP_FAILED)
            munmap(cam->bufs[i].start, cam->bufs[i].length);
    close(cam->fd);
    free(cam->rgba);
    free(cam->gray);
    pthread_mutex_destroy(&cam->lock);
    free(cam);
}

int hl_camera_latest(HlCamera *cam, uint64_t *seq_io,
                     unsigned char **rgba, size_t *rgba_cap,
                     unsigned char **gray, size_t *gray_cap,
                     int *width, int *height) {
    if (!cam || !seq_io) return 0;
    int copied = 0;
    pthread_mutex_lock(&cam->lock);
    if (cam->seq != *seq_io && cam->rgba && cam->gray) {
        if (*rgba_cap < cam->rgba_cap) {
            unsigned char *n = realloc(*rgba, cam->rgba_cap);
            if (n) { *rgba = n; *rgba_cap = cam->rgba_cap; }
        }
        if (*gray_cap < cam->gray_cap) {
            unsigned char *n = realloc(*gray, cam->gray_cap);
            if (n) { *gray = n; *gray_cap = cam->gray_cap; }
        }
        if (*rgba_cap >= cam->rgba_cap && *gray_cap >= cam->gray_cap) {
            memcpy(*rgba, cam->rgba, cam->rgba_cap);
            memcpy(*gray, cam->gray, cam->gray_cap);
            *width = cam->width;
            *height = cam->height;
            *seq_io = cam->seq;
            copied = 1;
        }
    }
    pthread_mutex_unlock(&cam->lock);
    return copied;
}

void hl_camera_status(HlCamera *cam, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!cam) return;
    pthread_mutex_lock(&cam->lock);
    snprintf(out, cap, "%s", cam->status);
    cam->status[0] = 0; /* consumed: do not overwrite newer UI status */
    pthread_mutex_unlock(&cam->lock);
}

#else /* not Linux */

struct HlCamera { int unused; };
int hl_camera_supported(void) { return 0; }
int hl_camera_list(char out[][64], int cap) { (void)out; (void)cap; return 0; }
HlCamera *hl_camera_start(const char *device, char *err, size_t err_cap) {
    (void)device;
    if (err) snprintf(err, err_cap,
        "دوربین در این سیستم‌عامل پشتیبانی نمی‌شود؛ از تصویر یا ورود دستی استفاده کنید.");
    return NULL;
}
void hl_camera_stop(HlCamera *cam) { (void)cam; }
int hl_camera_latest(HlCamera *cam, uint64_t *seq_io,
                     unsigned char **rgba, size_t *rgba_cap,
                     unsigned char **gray, size_t *gray_cap,
                     int *width, int *height) {
    (void)cam; (void)seq_io; (void)rgba; (void)rgba_cap;
    (void)gray; (void)gray_cap; (void)width; (void)height;
    return 0;
}
void hl_camera_status(HlCamera *cam, char *out, size_t cap) {
    (void)cam;
    if (out && cap) out[0] = 0;
}
#endif
