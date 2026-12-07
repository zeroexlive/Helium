/* Camera capture: Linux V4L2 / Windows Media Foundation worker
 * threads, stub elsewhere. See camera.h. No frames leave the
 * machine; decoding is local. */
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
int hl_camera_list(char out[][64], char labels[][64], int cap) {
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
        if (cam_caps_ok(caps)) {
            snprintf(out[n], 64, "%s", path);
            if (labels) snprintf(labels[n], 64, "%s", path);
            n++;
        }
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
        int n = hl_camera_list(devs, NULL, 8);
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

#elif defined(_WIN32)
/* Windows: Media Foundation IMFSourceReader on a worker thread.
 * The reader is used synchronously; hl_camera_stop sets the stop
 * flag and Flush()es the reader so a blocked ReadSample returns,
 * then joins with a timeout. COM is initialized MTA on the worker
 * thread (and balanced on any thread that enumerates devices). */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include "camera_convert.h"

#define HL_CAM_MAX_DEV 16

struct HlCamera {
    HANDLE thread;
    HANDLE init_event;
    volatile LONG stop;
    CRITICAL_SECTION lock;
    unsigned char *rgba, *gray;
    size_t rgba_cap, gray_cap;
    int width, height;
    uint64_t seq;
    char status[256];
    wchar_t *link;              /* symbolic link, NULL = first device */
    IMFSourceReader *reader;    /* published (AddRef'd) for Flush */
    int init_ok;
    char init_err[256];
};

int hl_camera_supported(void) { return 1; }

static void mf_err_text(HRESULT hr, char *out, size_t cap) {
    const char *msg = NULL;
    if (hr == E_ACCESSDENIED) {
        msg = "دسترسی دوربین رد شده است؛ در تنظیمات ویندوز "
              "(حریم خصوصی و امنیت ← دوربین) اجازه استفاده برنامه‌های "
              "دسکتاپ از دوربین را فعال کنید.";
    } else if (hr == HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION) ||
               hr == HRESULT_FROM_WIN32(ERROR_BUSY)) {
        msg = "دوربین توسط برنامه دیگری در حال استفاده است؛ "
              "آن برنامه را ببندید و دوباره تلاش کنید.";
#ifdef MF_E_NO_CAPTURE_DEVICES_AVAILABLE
    } else if (hr == MF_E_NO_CAPTURE_DEVICES_AVAILABLE) {
        msg = "دوربینی یافت نشد؛ اتصال و دسترسی دوربین را بررسی کنید.";
#endif
#ifdef MF_E_VIDEO_RECORDING_DEVICE_PREEMPTED
    } else if (hr == MF_E_VIDEO_RECORDING_DEVICE_PREEMPTED) {
        msg = "دوربین توسط برنامه دیگری در حال استفاده است؛ "
              "آن برنامه را ببندید و دوباره تلاش کنید.";
#endif
#ifdef MF_E_VIDEO_RECORDING_DEVICE_INVALIDATED
    } else if (hr == MF_E_VIDEO_RECORDING_DEVICE_INVALIDATED) {
        msg = "دوربین قطع شد؛ اتصال آن را بررسی و دوباره تلاش کنید.";
#endif
#ifdef MF_E_INVALIDMEDIATYPE
    } else if (hr == MF_E_INVALIDMEDIATYPE) {
        msg = "قالب تصویر این دوربین پشتیبانی نمی‌شود.";
#endif
    }
    if (msg) {
        snprintf(out, cap, "%s", msg);
    } else {
        snprintf(out, cap,
                 "باز کردن دوربین ممکن نشد؛ دستگاه دیگری را انتخاب "
                 "کنید. (0x%08lx)", (unsigned long)hr);
    }
}

/* Wide string to UTF-8 in a 64-byte label, never splitting a
 * multi-byte sequence. */
static void mf_label_utf8(const wchar_t *wide, char out[64]) {
    char buf[256];
    int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, buf,
                                (int)sizeof buf, NULL, NULL);
    if (n <= 0) { snprintf(out, 64, "%s", "دوربین"); return; }
    size_t len = strlen(buf);
    if (len > 63) {
        len = 63;
        while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80)
            len--;
    }
    memcpy(out, buf, len);
    out[len] = 0;
    if (!out[0]) snprintf(out, 64, "%s", "دوربین");
}

typedef struct {
    wchar_t *link;
    char label[64];
} MfDevice;

/* Enumerate video capture devices. Caller frees each link.
 * Balances its own COM/MF initialization. */
static int mf_enumerate(MfDevice *devs, int cap, HRESULT *hr_out) {
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    int co_init = SUCCEEDED(hr);
    if (hr == RPC_E_CHANGED_MODE) hr = S_OK; /* already in an apartment */
    int mf_init = 0;
    IMFAttributes *attr = NULL;
    IMFActivate **acts = NULL;
    UINT32 count = 0;
    int n = 0;
    if (SUCCEEDED(hr)) {
        hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
        mf_init = SUCCEEDED(hr);
    }
    if (SUCCEEDED(hr))
        hr = MFCreateAttributes(&attr, 1);
    if (SUCCEEDED(hr))
        hr = attr->lpVtbl->SetGUID(
            attr, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
            &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    if (SUCCEEDED(hr))
        hr = MFEnumDeviceSources(attr, &acts, &count);
    if (SUCCEEDED(hr)) {
        for (UINT32 i = 0; i < count && n < cap; i++) {
            wchar_t *name = NULL, *link = NULL;
            UINT32 len = 0;
            if (SUCCEEDED(acts[i]->lpVtbl->GetAllocatedString(
                    acts[i], &MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME,
                    &name, &len)) && name) {
                mf_label_utf8(name, devs[n].label);
                CoTaskMemFree(name);
            } else {
                snprintf(devs[n].label, 64, "%s", "دوربین");
            }
            devs[n].link = NULL;
            if (SUCCEEDED(acts[i]->lpVtbl->GetAllocatedString(
                    acts[i],
                    &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                    &link, &len)) && link) {
                size_t bytes = (wcslen(link) + 1) * sizeof(wchar_t);
                devs[n].link = (wchar_t *)malloc(bytes);
                if (devs[n].link) memcpy(devs[n].link, link, bytes);
                CoTaskMemFree(link);
            }
            n++;
        }
    }
    if (acts) {
        for (UINT32 i = 0; i < count; i++)
            acts[i]->lpVtbl->Release(acts[i]);
        CoTaskMemFree(acts);
    }
    if (attr) attr->lpVtbl->Release(attr);
    if (mf_init) MFShutdown();
    if (co_init) CoUninitialize();
    if (hr_out) *hr_out = hr;
    return n;
}

/* Token -> symbolic link cache filled by hl_camera_list, so the
 * 64-byte selector token survives until hl_camera_start. */
static SRWLOCK g_dev_lock = SRWLOCK_INIT;
static struct { char token[64]; wchar_t *link; } g_devs[HL_CAM_MAX_DEV];
static int g_ndevs = 0;

static unsigned long mf_link_hash(const wchar_t *link) {
    unsigned long h = 2166136261ul;
    if (link)
        for (const wchar_t *p = link; *p; p++) {
            h ^= (unsigned long)(*p & 0xff);
            h *= 16777619ul;
            h ^= (unsigned long)(*p >> 8);
            h *= 16777619ul;
        }
    return h;
}

int hl_camera_list(char out[][64], char labels[][64], int cap) {
    if (cap > HL_CAM_MAX_DEV) cap = HL_CAM_MAX_DEV;
    MfDevice devs[HL_CAM_MAX_DEV];
    memset(devs, 0, sizeof devs);
    int n = mf_enumerate(devs, cap, NULL);
    AcquireSRWLockExclusive(&g_dev_lock);
    for (int i = 0; i < g_ndevs; i++) free(g_devs[i].link);
    g_ndevs = n;
    for (int i = 0; i < n; i++) {
        snprintf(g_devs[i].token, 64, "mf-%d-%08lx", i,
                 mf_link_hash(devs[i].link));
        g_devs[i].link = devs[i].link; /* cache takes ownership */
        snprintf(out[i], 64, "%s", g_devs[i].token);
        if (labels) snprintf(labels[i], 64, "%s", devs[i].label);
    }
    ReleaseSRWLockExclusive(&g_dev_lock);
    return n;
}

/* Resolve a selector token to a duplicated symbolic link (or NULL
 * for "first device"). */
static wchar_t *mf_resolve_link(const char *device) {
    if (!device || !*device) return NULL;
    wchar_t *link = NULL;
    AcquireSRWLockShared(&g_dev_lock);
    for (int i = 0; i < g_ndevs && !link; i++) {
        if (!strcmp(g_devs[i].token, device) && g_devs[i].link) {
            size_t bytes = (wcslen(g_devs[i].link) + 1) * sizeof(wchar_t);
            link = (wchar_t *)malloc(bytes);
            if (link) memcpy(link, g_devs[i].link, bytes);
        }
    }
    ReleaseSRWLockShared(&g_dev_lock);
    return link;
}

static void cam_set_status(HlCamera *cam, const char *msg) {
    EnterCriticalSection(&cam->lock);
    snprintf(cam->status, sizeof cam->status, "%s", msg);
    LeaveCriticalSection(&cam->lock);
}

static void cam_publish_frame(HlCamera *cam, unsigned char *rgba,
                              unsigned char *gray, int w, int h) {
    EnterCriticalSection(&cam->lock);
    free(cam->rgba);
    free(cam->gray);
    cam->rgba = rgba;
    cam->gray = gray;
    cam->rgba_cap = (size_t)w * (size_t)h * 4;
    cam->gray_cap = (size_t)w * (size_t)h;
    cam->width = w;
    cam->height = h;
    cam->seq++;
    LeaveCriticalSection(&cam->lock);
}

/* Pick a capture size: closest to 640x480 (cheap decode like the
 * Linux path), preferring at least that large, capped 1920x1080. */
static int mf_size_score(int w, int h) {
    if (w < 160 || h < 120 || w > 1920 || h > 1080) return -1;
    int score = abs(w - 640) + abs(h - 480);
    if (w < 640) score += 2000;
    return score;
}

/* Read the negotiated type back from the reader. */
static HRESULT mf_read_current_type(IMFSourceReader *reader,
                                    HlCamFormat *fmt_out, int *w_out,
                                    int *h_out, int *stride_out) {
    IMFMediaType *cur = NULL;
    HRESULT hr = reader->lpVtbl->GetCurrentMediaType(
        reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &cur);
    if (FAILED(hr)) return hr;
    GUID subtype;
    UINT64 packed = 0;
    UINT32 stride = 0;
    HRESULT hr_sub = cur->lpVtbl->GetGUID(cur, &MF_MT_SUBTYPE, &subtype);
    HRESULT hr_size = cur->lpVtbl->GetUINT64(cur, &MF_MT_FRAME_SIZE,
                                             &packed);
    cur->lpVtbl->GetUINT32(cur, &MF_MT_DEFAULT_STRIDE, &stride);
    cur->lpVtbl->Release(cur);
    if (FAILED(hr_sub)) return hr_sub;
    if (FAILED(hr_size)) return hr_size;
    int w = (int)(packed >> 32), h = (int)(packed & 0xffffffffu);
    HlCamFormat fmt;
    if (IsEqualGUID(&subtype, &MFVideoFormat_RGB32))
        fmt = HL_CAM_FMT_RGB32;
    else if (IsEqualGUID(&subtype, &MFVideoFormat_NV12))
        fmt = HL_CAM_FMT_NV12;
    else if (IsEqualGUID(&subtype, &MFVideoFormat_YUY2))
        fmt = HL_CAM_FMT_YUY2;
    else
        return MF_E_INVALIDMEDIATYPE;
    if (mf_size_score(w, h) < 0) return MF_E_INVALIDMEDIATYPE;
    *fmt_out = fmt;
    *w_out = w;
    *h_out = h;
    *stride_out = (int)(LONG)stride; /* may be negative/0 */
    return S_OK;
}

static HRESULT mf_choose_type(IMFSourceReader *reader,
                              HlCamFormat *fmt_out, int *w_out,
                              int *h_out, int *stride_out) {
    /* Collect unique native sizes, best first (insertion sort). */
    int sizes[32][2], scores[32], nsizes = 0;
    for (DWORD i = 0;; i++) {
        IMFMediaType *native = NULL;
        HRESULT hr = reader->lpVtbl->GetNativeMediaType(
            reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, i, &native);
        if (FAILED(hr)) break;
        UINT64 packed = 0;
        if (SUCCEEDED(native->lpVtbl->GetUINT64(
                native, &MF_MT_FRAME_SIZE, &packed))) {
            int w = (int)(packed >> 32), h = (int)(packed & 0xffffffffu);
            int score = mf_size_score(w, h);
            int dup = 0;
            for (int k = 0; k < nsizes; k++)
                if (sizes[k][0] == w && sizes[k][1] == h) dup = 1;
            if (score >= 0 && !dup && nsizes < 32) {
                int pos = nsizes++;
                while (pos > 0 && scores[pos - 1] > score) {
                    sizes[pos][0] = sizes[pos - 1][0];
                    sizes[pos][1] = sizes[pos - 1][1];
                    scores[pos] = scores[pos - 1];
                    pos--;
                }
                sizes[pos][0] = w; sizes[pos][1] = h; scores[pos] = score;
            }
        }
        native->lpVtbl->Release(native);
    }
    if (!nsizes) { /* no usable native size reported: try VGA */
        sizes[0][0] = 640; sizes[0][1] = 480; nsizes = 1;
    }
    static const struct { const GUID *subtype; HlCamFormat fmt; } prefs[] = {
        { &MFVideoFormat_RGB32, HL_CAM_FMT_RGB32 },
        { &MFVideoFormat_NV12, HL_CAM_FMT_NV12 },
        { &MFVideoFormat_YUY2, HL_CAM_FMT_YUY2 },
    };
    HRESULT last = MF_E_INVALIDMEDIATYPE;
    for (size_t f = 0; f < sizeof prefs / sizeof prefs[0]; f++) {
        for (int s = 0; s < nsizes; s++) {
            IMFMediaType *type = NULL;
            HRESULT hr = MFCreateMediaType(&type);
            if (FAILED(hr)) { last = hr; continue; }
            int w = sizes[s][0], h = sizes[s][1];
            type->lpVtbl->SetGUID(type, &MF_MT_MAJOR_TYPE,
                                  &MFMediaType_Video);
            type->lpVtbl->SetGUID(type, &MF_MT_SUBTYPE, prefs[f].subtype);
            type->lpVtbl->SetUINT64(type, &MF_MT_FRAME_SIZE,
                                    ((UINT64)(UINT32)w << 32) | (UINT32)h);
            type->lpVtbl->SetUINT32(type, &MF_MT_INTERLACE_MODE,
                                    MFVideoInterlace_Progressive);
            if (prefs[f].fmt == HL_CAM_FMT_RGB32)
                /* Positive stride requests top-down rows. */
                type->lpVtbl->SetUINT32(type, &MF_MT_DEFAULT_STRIDE,
                                        (UINT32)(w * 4));
            hr = reader->lpVtbl->SetCurrentMediaType(
                reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, type);
            if (FAILED(hr) && prefs[f].fmt == HL_CAM_FMT_RGB32) {
                /* Some readers reject an explicit stride: retry
                 * without it (conversion handles negative stride). */
                type->lpVtbl->DeleteItem(type, &MF_MT_DEFAULT_STRIDE);
                hr = reader->lpVtbl->SetCurrentMediaType(
                    reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL,
                    type);
            }
            type->lpVtbl->Release(type);
            if (FAILED(hr)) { last = hr; continue; }
            /* Read back what the reader actually negotiated. */
            hr = mf_read_current_type(reader, fmt_out, w_out, h_out,
                                      stride_out);
            if (FAILED(hr)) { last = hr; continue; }
            return S_OK;
        }
    }
    return last;
}

static DWORD WINAPI cam_thread_win(LPVOID arg) {
    HlCamera *cam = (HlCamera *)arg;
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    int co_init = SUCCEEDED(hr);
    if (hr == RPC_E_CHANGED_MODE) hr = S_OK;
    int mf_init = 0;
    IMFMediaSource *source = NULL;
    IMFSourceReader *reader = NULL;
    HlCamFormat fmt = HL_CAM_FMT_RGB32;
    int width = 0, height = 0, stride = 0;

    if (SUCCEEDED(hr)) {
        hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
        mf_init = SUCCEEDED(hr);
    }
    if (SUCCEEDED(hr) && cam->link) {
        IMFAttributes *attr = NULL;
        hr = MFCreateAttributes(&attr, 2);
        if (SUCCEEDED(hr))
            hr = attr->lpVtbl->SetGUID(
                attr, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        if (SUCCEEDED(hr))
            hr = attr->lpVtbl->SetString(
                attr,
                &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                cam->link);
        if (SUCCEEDED(hr))
            hr = MFCreateDeviceSource(attr, &source);
        if (attr) attr->lpVtbl->Release(attr);
    } else if (SUCCEEDED(hr)) {
        MfDevice devs[1];
        memset(devs, 0, sizeof devs);
        HRESULT enum_hr = S_OK;
        int n = mf_enumerate(devs, 1, &enum_hr);
        if (!n) {
            hr = FAILED(enum_hr) ? enum_hr : MF_E_NO_CAPTURE_DEVICES_AVAILABLE;
        } else if (devs[0].link) {
            cam->link = devs[0].link; /* retry through symbolic link */
            IMFAttributes *attr = NULL;
            hr = MFCreateAttributes(&attr, 2);
            if (SUCCEEDED(hr))
                hr = attr->lpVtbl->SetGUID(
                    attr, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                    &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
            if (SUCCEEDED(hr))
                hr = attr->lpVtbl->SetString(
                    attr,
                    &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                    cam->link);
            if (SUCCEEDED(hr))
                hr = MFCreateDeviceSource(attr, &source);
            if (attr) attr->lpVtbl->Release(attr);
        } else {
            hr = MF_E_NO_CAPTURE_DEVICES_AVAILABLE;
        }
    }
    if (SUCCEEDED(hr)) {
        IMFAttributes *attr = NULL;
        hr = MFCreateAttributes(&attr, 1);
        if (SUCCEEDED(hr))
            /* Lets MF convert native formats (MJPEG/NV12/...) to the
             * RGB32/NV12/YUY2 types requested below. */
            hr = attr->lpVtbl->SetUINT32(
                attr, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        if (SUCCEEDED(hr))
            hr = MFCreateSourceReaderFromMediaSource(source, attr,
                                                     &reader);
        if (attr) attr->lpVtbl->Release(attr);
    }
    if (SUCCEEDED(hr)) {
        reader->lpVtbl->SetStreamSelection(
            reader, MF_SOURCE_READER_ALL_STREAMS, FALSE);
        hr = reader->lpVtbl->SetStreamSelection(
            reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    }
    if (SUCCEEDED(hr))
        hr = mf_choose_type(reader, &fmt, &width, &height, &stride);

    EnterCriticalSection(&cam->lock);
    if (SUCCEEDED(hr)) {
        cam->init_ok = 1;
        cam->reader = reader;
        reader->lpVtbl->AddRef(reader); /* published for Flush */
    } else {
        mf_err_text(hr, cam->init_err, sizeof cam->init_err);
    }
    LeaveCriticalSection(&cam->lock);
    SetEvent(cam->init_event);

    if (SUCCEEDED(hr)) {
        ULONGLONG last_convert = 0;
        while (!InterlockedCompareExchange(&cam->stop, 0, 0)) {
            DWORD stream = 0, flags = 0;
            LONGLONG timestamp = 0;
            IMFSample *sample = NULL;
            hr = reader->lpVtbl->ReadSample(
                reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
                &stream, &flags, &timestamp, &sample);
            if (FAILED(hr)) {
                if (!InterlockedCompareExchange(&cam->stop, 0, 0)) {
                    char msg[256];
                    mf_err_text(hr, msg, sizeof msg);
                    cam_set_status(cam, msg);
                }
                break;
            }
            if (flags & MF_SOURCE_READERF_ERROR) {
                if (!InterlockedCompareExchange(&cam->stop, 0, 0))
                    cam_set_status(cam, "خطا در دریافت تصویر دوربین.");
                if (sample) sample->lpVtbl->Release(sample);
                break;
            }
            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)
                mf_read_current_type(reader, &fmt, &width, &height,
                                     &stride);
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                if (!InterlockedCompareExchange(&cam->stop, 0, 0))
                    cam_set_status(cam, "تصویر دوربین پایان یافت.");
                if (sample) sample->lpVtbl->Release(sample);
                break;
            }
            if (sample) {
                ULONGLONG now = GetTickCount64();
                /* Convert at most ~30 fps; extra frames are dropped
                 * (the UI decode throttle is slower still). */
                if (now - last_convert >= 33) {
                    last_convert = now;
                    IMFMediaBuffer *buffer = NULL;
                    if (SUCCEEDED(sample->lpVtbl->ConvertToContiguousBuffer(
                            sample, &buffer))) {
                        BYTE *data = NULL;
                        DWORD length = 0;
                        if (SUCCEEDED(buffer->lpVtbl->Lock(
                                buffer, &data, NULL, &length))) {
                            int use_stride = stride;
                            if (!use_stride && height > 0) {
                                /* Derive pitch from buffer length. */
                                if (fmt == HL_CAM_FMT_NV12)
                                    use_stride = (int)(length * 2 /
                                                       (DWORD)(3 * height));
                                else
                                    use_stride = (int)(length /
                                                       (DWORD)height);
                            }
                            unsigned char *rgba = NULL, *gray = NULL;
                            if (hl_cam_convert(fmt, data, length, width,
                                               height, use_stride,
                                               &rgba, &gray))
                                cam_publish_frame(cam, rgba, gray,
                                                  width, height);
                            buffer->lpVtbl->Unlock(buffer);
                        }
                        buffer->lpVtbl->Release(buffer);
                    }
                }
                sample->lpVtbl->Release(sample);
            }
        }
    }

    EnterCriticalSection(&cam->lock);
    if (cam->reader) {
        cam->reader->lpVtbl->Release(cam->reader);
        cam->reader = NULL;
    }
    LeaveCriticalSection(&cam->lock);
    if (reader) reader->lpVtbl->Release(reader);
    if (source) {
        source->lpVtbl->Shutdown(source);
        source->lpVtbl->Release(source);
    }
    if (mf_init) MFShutdown();
    if (co_init) CoUninitialize();
    return 0;
}

HlCamera *hl_camera_start(const char *device, char *err, size_t err_cap) {
    HlCamera *cam = (HlCamera *)calloc(1, sizeof *cam);
    if (!cam) return NULL;
    InitializeCriticalSection(&cam->lock);
    cam->init_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    cam->link = mf_resolve_link(device);
    if (!cam->init_event) {
        if (err) snprintf(err, err_cap, "شروع تصویر دوربین ممکن نشد.");
        DeleteCriticalSection(&cam->lock);
        free(cam->link);
        free(cam);
        return NULL;
    }
    cam->thread = CreateThread(NULL, 0, cam_thread_win, cam, 0, NULL);
    if (!cam->thread) {
        if (err) snprintf(err, err_cap, "شروع تصویر دوربین ممکن نشد.");
        CloseHandle(cam->init_event);
        DeleteCriticalSection(&cam->lock);
        free(cam->link);
        free(cam);
        return NULL;
    }
    DWORD wait = WaitForSingleObject(cam->init_event, 20000);
    if (wait != WAIT_OBJECT_0) {
        /* Camera open hung: ask it to stop and give it a bounded
         * chance to exit. If it still has not, leak the camera
         * object rather than freeing memory the thread is using. */
        InterlockedExchange(&cam->stop, 1);
        EnterCriticalSection(&cam->lock);
        IMFSourceReader *reader = cam->reader;
        if (reader) reader->lpVtbl->AddRef(reader);
        LeaveCriticalSection(&cam->lock);
        if (reader) {
            reader->lpVtbl->Flush(
                reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM);
            reader->lpVtbl->Release(reader);
        }
        if (WaitForSingleObject(cam->thread, 5000) != WAIT_OBJECT_0) {
            if (err) snprintf(err, err_cap,
                              "شروع تصویر دوربین ممکن نشد.");
            return NULL; /* intentional leak, see above */
        }
        if (err) snprintf(err, err_cap, "شروع تصویر دوربین ممکن نشد.");
        CloseHandle(cam->thread);
        CloseHandle(cam->init_event);
        DeleteCriticalSection(&cam->lock);
        free(cam->link);
        free(cam->rgba);
        free(cam->gray);
        free(cam);
        return NULL;
    }
    EnterCriticalSection(&cam->lock);
    int ok = cam->init_ok;
    char init_err[256];
    snprintf(init_err, sizeof init_err, "%s", cam->init_err);
    LeaveCriticalSection(&cam->lock);
    if (!ok) {
        WaitForSingleObject(cam->thread, INFINITE);
        if (err) snprintf(err, err_cap, "%s",
                          init_err[0] ? init_err
                                      : "شروع تصویر دوربین ممکن نشد.");
        CloseHandle(cam->thread);
        CloseHandle(cam->init_event);
        DeleteCriticalSection(&cam->lock);
        free(cam->link);
        free(cam->rgba);
        free(cam->gray);
        free(cam);
        return NULL;
    }
    return cam;
}

void hl_camera_stop(HlCamera *cam) {
    if (!cam) return;
    InterlockedExchange(&cam->stop, 1);
    EnterCriticalSection(&cam->lock);
    IMFSourceReader *reader = cam->reader;
    if (reader) reader->lpVtbl->AddRef(reader);
    LeaveCriticalSection(&cam->lock);
    if (reader) {
        /* Unblocks a pending synchronous ReadSample. */
        reader->lpVtbl->Flush(reader,
                              MF_SOURCE_READER_FIRST_VIDEO_STREAM);
        reader->lpVtbl->Release(reader);
    }
    if (WaitForSingleObject(cam->thread, 3000) != WAIT_OBJECT_0)
        return; /* intentional leak: thread may still use cam */
    CloseHandle(cam->thread);
    CloseHandle(cam->init_event);
    free(cam->rgba);
    free(cam->gray);
    free(cam->link);
    DeleteCriticalSection(&cam->lock);
    free(cam);
}

int hl_camera_latest(HlCamera *cam, uint64_t *seq_io,
                     unsigned char **rgba, size_t *rgba_cap,
                     unsigned char **gray, size_t *gray_cap,
                     int *width, int *height) {
    if (!cam || !seq_io) return 0;
    int copied = 0;
    EnterCriticalSection(&cam->lock);
    if (cam->seq != *seq_io && cam->rgba && cam->gray) {
        if (*rgba_cap < cam->rgba_cap) {
            unsigned char *n = (unsigned char *)realloc(*rgba,
                                                       cam->rgba_cap);
            if (n) { *rgba = n; *rgba_cap = cam->rgba_cap; }
        }
        if (*gray_cap < cam->gray_cap) {
            unsigned char *n = (unsigned char *)realloc(*gray,
                                                       cam->gray_cap);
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
    LeaveCriticalSection(&cam->lock);
    return copied;
}

void hl_camera_status(HlCamera *cam, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (!cam) return;
    EnterCriticalSection(&cam->lock);
    snprintf(out, cap, "%s", cam->status);
    cam->status[0] = 0; /* consumed: do not overwrite newer UI status */
    LeaveCriticalSection(&cam->lock);
}

#else /* not Linux, not Windows */

struct HlCamera { int unused; };
int hl_camera_supported(void) { return 0; }
int hl_camera_list(char out[][64], char labels[][64], int cap) {
    (void)out; (void)labels; (void)cap; return 0;
}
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
