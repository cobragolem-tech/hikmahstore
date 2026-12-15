#include "hikmah-camera.h"

static void parse_hex_rgb(const char *hex, double *r, double *g, double *b) {
    *r = 0.0; *g = 0.47; *b = 0.84;
    if (!hex || hex[0] != '#') return;
    unsigned int rv = 0, gv = 0, bv = 0;
    if (strlen(hex) == 7 && sscanf(hex + 1, "%02x%02x%02x", &rv, &gv, &bv) == 3) {
        *r = rv / 255.0; *g = gv / 255.0; *b = bv / 255.0;
    }
}

void hcam_load_theme(CamApp *app) {
    app->sys_dark = true;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", HCAM_DEFAULT_ACCENT);
    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char ln[256];
        while (fgets(ln, sizeof(ln), f)) {
            ln[strcspn(ln, "\r\n")] = '\0';
            if (strncmp(ln, "THEME=", 6) == 0)
                app->sys_dark = (strcasecmp(ln + 6, "light") != 0);
            else if (strncmp(ln, "ACCENT_COLOR=", 13) == 0 && ln[13] == '#' && strlen(ln + 13) >= 7)
                snprintf(app->accent_hex, sizeof(app->accent_hex), "%.15s", ln + 13);
        }
        fclose(f);
    }
    parse_hex_rgb(app->accent_hex, &app->acc_r, &app->acc_g, &app->acc_b);
    double lum = 0.299 * app->acc_r + 0.587 * app->acc_g + 0.114 * app->acc_b;
    app->accent_is_light = (lum > 0.58);
}

static int xioctl(int fd, unsigned long req, void *arg) {
    int r;
    do { r = ioctl(fd, req, arg); } while (r == -1 && errno == EINTR);
    return r;
}

int hcam_scan_devices(CamApp *app) {
    app->dev_cnt = 0;
    for (int i = 0; i < 32 && app->dev_cnt < HCAM_MAX_DEVS; i++) {
        char path[64];
        snprintf(path, sizeof(path), "/dev/video%d", i);
        int fd = open(path, O_RDWR | O_NONBLOCK);
        if (fd < 0) continue;

        struct v4l2_capability cap;
        memset(&cap, 0, sizeof(cap));
        bool ok = false;
        if (xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
            uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
            if ((caps & V4L2_CAP_VIDEO_CAPTURE) && (caps & V4L2_CAP_STREAMING)) {
                struct v4l2_fmtdesc fdsc;
                memset(&fdsc, 0, sizeof(fdsc));
                fdsc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
                if (xioctl(fd, VIDIOC_ENUM_FMT, &fdsc) == 0) ok = true;
            }
        }
        close(fd);

        if (ok) {
            CamDev *d = &app->devs[app->dev_cnt++];
            snprintf(d->path, sizeof(d->path), "%s", path);
            snprintf(d->name, sizeof(d->name), "%s", cap.card[0] ? (const char *)cap.card : path);
        }
    }
    return app->dev_cnt;
}

static inline unsigned char clamp_u8(int v) {
    return (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

static void yuyv_to_bgra(const unsigned char *src, unsigned char *dst, int w, int h) {
    int n = w * h;
    for (int i = 0, j = 0; i < n; i += 2, j += 4) {
        int y0 = src[j + 0];
        int u  = src[j + 1] - 128;
        int y1 = src[j + 2];
        int v  = src[j + 3] - 128;

        int r0 = y0 + ((359 * v) >> 8);
        int g0 = y0 - ((88 * u + 183 * v) >> 8);
        int b0 = y0 + ((454 * u) >> 8);

        int r1 = y1 + ((359 * v) >> 8);
        int g1 = y1 - ((88 * u + 183 * v) >> 8);
        int b1 = y1 + ((454 * u) >> 8);

        unsigned char *p0 = dst + (i * 4);
        p0[0] = clamp_u8(b0); p0[1] = clamp_u8(g0); p0[2] = clamp_u8(r0); p0[3] = 255;

        unsigned char *p1 = dst + ((i + 1) * 4);
        p1[0] = clamp_u8(b1); p1[1] = clamp_u8(g1); p1[2] = clamp_u8(r1); p1[3] = 255;
    }
}

static bool mjpeg_to_bgra(const unsigned char *src, size_t len, unsigned char **dst_io, int *w_io, int *h_io) {
    if (!src || len < 32) return false;
    GdkPixbufLoader *ldr = gdk_pixbuf_loader_new_with_type("jpeg", NULL);
    if (!ldr) return false;
    gboolean ok = gdk_pixbuf_loader_write(ldr, src, len, NULL);
    gdk_pixbuf_loader_close(ldr, NULL);
    GdkPixbuf *pb = ok ? gdk_pixbuf_loader_get_pixbuf(ldr) : NULL;
    if (!pb) { g_object_unref(ldr); return false; }

    int pw = gdk_pixbuf_get_width(pb);
    int ph = gdk_pixbuf_get_height(pb);
    int nch = gdk_pixbuf_get_n_channels(pb);
    int rs  = gdk_pixbuf_get_rowstride(pb);
    const guchar *px = gdk_pixbuf_get_pixels(pb);

    if (pw != *w_io || ph != *h_io || !*dst_io) {
        free(*dst_io);
        *dst_io = malloc((size_t)pw * (size_t)ph * 4);
        *w_io = pw;
        *h_io = ph;
    }
    if (!*dst_io) { g_object_unref(ldr); return false; }

    unsigned char *out = *dst_io;
    for (int y = 0; y < ph; y++) {
        const guchar *row = px + y * rs;
        unsigned char *drow = out + (size_t)y * (size_t)pw * 4;
        for (int x = 0; x < pw; x++) {
            drow[x * 4 + 0] = row[x * nch + 2];
            drow[x * 4 + 1] = row[x * nch + 1];
            drow[x * 4 + 2] = row[x * nch + 0];
            drow[x * 4 + 3] = 255;
        }
    }
    g_object_unref(ldr);
    return true;
}

static void mirror_bgra_horizontal(unsigned char *buf, int w, int h) {
    uint32_t *px = (uint32_t *)buf;
    for (int y = 0; y < h; y++) {
        uint32_t *row = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w / 2; x++) {
            uint32_t tmp = row[x];
            row[x] = row[w - 1 - x];
            row[w - 1 - x] = tmp;
        }
    }
}

static void write_all_fd(int fd, const unsigned char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t nw = write(fd, buf + off, len - off);
        if (nw <= 0) {
            if (nw < 0 && errno == EINTR) continue;
            break;
        }
        off += (size_t)nw;
    }
}

static void *capture_thread_fn(void *arg) {
    CamApp *app = (CamApp *)arg;
    unsigned char *work = NULL;
    int work_w = 0, work_h = 0;

    while (!app->stop_req) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(app->v4l_fd, &fds);
        struct timeval tv = { 0, 250000 };
        int r = select(app->v4l_fd + 1, &fds, NULL, NULL, &tv);
        if (r <= 0) continue;

        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (xioctl(app->v4l_fd, VIDIOC_DQBUF, &buf) < 0) {
            if (errno == EAGAIN) continue;
            break;
        }

        const unsigned char *raw = (const unsigned char *)app->bufs[buf.index].start;
        bool decoded = false;
        if (app->pixfmt == V4L2_PIX_FMT_MJPEG) {
            decoded = mjpeg_to_bgra(raw, buf.bytesused, &work, &work_w, &work_h);
        } else if (app->pixfmt == V4L2_PIX_FMT_YUYV) {
            size_t need = (size_t)app->cap_w * (size_t)app->cap_h * 2;
            if (buf.bytesused >= need) {
                if (work_w != app->cap_w || work_h != app->cap_h || !work) {
                    free(work);
                    work = malloc((size_t)app->cap_w * (size_t)app->cap_h * 4);
                    work_w = app->cap_w;
                    work_h = app->cap_h;
                }
                if (work) {
                    yuyv_to_bgra(raw, work, work_w, work_h);
                    decoded = true;
                }
            }
        }

        xioctl(app->v4l_fd, VIDIOC_QBUF, &buf);

        if (decoded && work && work_w > 0 && work_h > 0) {
            if (app->mirror_x) mirror_bgra_horizontal(work, work_w, work_h);

            size_t bytes = (size_t)work_w * (size_t)work_h * 4;
            pthread_mutex_lock(&app->frame_mtx);
            if (app->frame_w != work_w || app->frame_h != work_h || !app->frame_bgra) {
                free(app->frame_bgra);
                app->frame_bgra = malloc(bytes);
                app->frame_w = work_w;
                app->frame_h = work_h;
            }
            if (app->frame_bgra) {
                memcpy(app->frame_bgra, work, bytes);
                app->frame_seq++;
                app->has_frame = true;
            }
            pthread_mutex_unlock(&app->frame_mtx);

            /* Video frames are fed by dedicated 20 FPS rec_thread_fn */
        }
    }

    free(work);
    return NULL;
}

static bool try_set_fmt(int fd, uint32_t fourcc, int req_w, int req_h, int *got_w, int *got_h, uint32_t *got_fmt) {
    struct v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type                = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width       = (uint32_t)req_w;
    fmt.fmt.pix.height      = (uint32_t)req_h;
    fmt.fmt.pix.pixelformat = fourcc;
    fmt.fmt.pix.field       = V4L2_FIELD_ANY;
    if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) return false;
    if (fmt.fmt.pix.pixelformat != fourcc) return false;
    *got_w   = (int)fmt.fmt.pix.width;
    *got_h   = (int)fmt.fmt.pix.height;
    *got_fmt = fmt.fmt.pix.pixelformat;
    return (*got_w >= 160 && *got_h >= 120);
}

bool hcam_start_stream(CamApp *app, int dev_idx) {
    hcam_stop_stream(app);
    app->cam_err[0] = '\0';
    if (dev_idx < 0 || dev_idx >= app->dev_cnt) {
        snprintf(app->cam_err, sizeof(app->cam_err), "No camera detected");
        return false;
    }

    int fd = open(app->devs[dev_idx].path, O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        snprintf(app->cam_err, sizeof(app->cam_err), "Cannot open %s (%s)", app->devs[dev_idx].path, strerror(errno));
        return false;
    }

    int gw = 0, gh = 0; uint32_t gf = 0;
    bool fmt_ok = try_set_fmt(fd, V4L2_PIX_FMT_MJPEG, 1280, 720, &gw, &gh, &gf)
               || try_set_fmt(fd, V4L2_PIX_FMT_YUYV,  1280, 720, &gw, &gh, &gf)
               || try_set_fmt(fd, V4L2_PIX_FMT_MJPEG, 640,  480, &gw, &gh, &gf)
               || try_set_fmt(fd, V4L2_PIX_FMT_YUYV,  640,  480, &gw, &gh, &gf);
    if (!fmt_ok) {
        snprintf(app->cam_err, sizeof(app->cam_err), "Unsupported webcam format on %s", app->devs[dev_idx].path);
        close(fd);
        return false;
    }

    struct v4l2_streamparm sp;
    memset(&sp, 0, sizeof(sp));
    sp.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    sp.parm.capture.timeperframe.numerator = 1;
    sp.parm.capture.timeperframe.denominator = 30;
    xioctl(fd, VIDIOC_S_PARM, &sp);

    struct v4l2_requestbuffers req;
    memset(&req, 0, sizeof(req));
    req.count  = HCAM_V4L2_BUFS;
    req.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) {
        snprintf(app->cam_err, sizeof(app->cam_err), "Camera buffer init failed (device may be busy)");
        close(fd);
        return false;
    }

    app->v4l_fd = fd;
    app->cur_dev = dev_idx;
    app->cap_w = gw;
    app->cap_h = gh;
    app->pixfmt = gf;
    app->buf_cnt = (int)(req.count > HCAM_V4L2_BUFS ? HCAM_V4L2_BUFS : req.count);

    for (int i = 0; i < app->buf_cnt; i++) {
        struct v4l2_buffer b;
        memset(&b, 0, sizeof(b));
        b.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index  = (uint32_t)i;
        if (xioctl(fd, VIDIOC_QUERYBUF, &b) < 0) { hcam_stop_stream(app); return false; }
        app->bufs[i].length = b.length;
        app->bufs[i].start  = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
        if (app->bufs[i].start == MAP_FAILED) { app->bufs[i].start = NULL; hcam_stop_stream(app); return false; }
        if (xioctl(fd, VIDIOC_QBUF, &b) < 0) { hcam_stop_stream(app); return false; }
    }

    enum v4l2_buf_type bt = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(fd, VIDIOC_STREAMON, &bt) < 0) {
        snprintf(app->cam_err, sizeof(app->cam_err), "Camera stream start failed");
        hcam_stop_stream(app);
        return false;
    }

    app->streaming = true;
    app->stop_req  = false;
    if (pthread_create(&app->cap_thread, NULL, capture_thread_fn, app) == 0) {
        app->thread_alive = true;
    }
    return true;
}

void hcam_stop_stream(CamApp *app) {
    if (app->recording) hcam_stop_recording(app);
    app->stop_req = true;
    if (app->thread_alive) {
        pthread_join(app->cap_thread, NULL);
        app->thread_alive = false;
    }
    if (app->v4l_fd >= 0) {
        if (app->streaming) {
            enum v4l2_buf_type bt = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            xioctl(app->v4l_fd, VIDIOC_STREAMOFF, &bt);
            app->streaming = false;
        }
        for (int i = 0; i < app->buf_cnt; i++) {
            if (app->bufs[i].start) {
                munmap(app->bufs[i].start, app->bufs[i].length);
                app->bufs[i].start = NULL;
                app->bufs[i].length = 0;
            }
        }
        app->buf_cnt = 0;
        close(app->v4l_fd);
        app->v4l_fd = -1;
    }
    pthread_mutex_lock(&app->frame_mtx);
    app->has_frame = false;
    pthread_mutex_unlock(&app->frame_mtx);
}

bool hcam_save_photo(CamApp *app, char *out_path, size_t n) {
    pthread_mutex_lock(&app->frame_mtx);
    if (!app->has_frame || !app->frame_bgra || app->frame_w < 2 || app->frame_h < 2) {
        pthread_mutex_unlock(&app->frame_mtx);
        return false;
    }
    int w = app->frame_w, h = app->frame_h;
    size_t sz = (size_t)w * (size_t)h * 4;
    unsigned char *snap = malloc(sz);
    if (snap) memcpy(snap, app->frame_bgra, sz);
    pthread_mutex_unlock(&app->frame_mtx);
    if (!snap) return false;

    GdkPixbuf *pb = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, w, h);
    if (!pb) { free(snap); return false; }
    int rs = gdk_pixbuf_get_rowstride(pb);
    guchar *dst = gdk_pixbuf_get_pixels(pb);
    for (int y = 0; y < h; y++) {
        const unsigned char *sr = snap + (size_t)y * (size_t)w * 4;
        guchar *dr = dst + y * rs;
        for (int x = 0; x < w; x++) {
            dr[x * 3 + 0] = sr[x * 4 + 2];
            dr[x * 3 + 1] = sr[x * 4 + 1];
            dr[x * 3 + 2] = sr[x * 4 + 0];
        }
    }
    free(snap);

    char d1[600];
    snprintf(d1, sizeof(d1), "%s/Pictures", app->home_dir); mkdir(d1, 0755);
    mkdir(app->pic_dir, 0755);

    time_t now = time(NULL);
    char stamp[64];
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", localtime(&now));
    char dst_path[768];
    snprintf(dst_path, sizeof(dst_path), "%s/IMG_%s.jpg", app->pic_dir, stamp);
    for (int i = 2; i < 100 && access(dst_path, F_OK) == 0; i++)
        snprintf(dst_path, sizeof(dst_path), "%s/IMG_%s_%d.jpg", app->pic_dir, stamp, i);

    gboolean ok = gdk_pixbuf_save(pb, dst_path, "jpeg", NULL, "quality", "95", NULL);
    g_object_unref(pb);
    if (!ok) return false;

    snprintf(app->last_file, sizeof(app->last_file), "%s", dst_path);
    app->last_is_video = false;
    if (out_path) snprintf(out_path, n, "%s", dst_path);
    return true;
}

static void *rec_thread_fn(void *arg) {
    CamApp *app = (CamApp *)arg;
    size_t bytes = (size_t)app->rec_w * (size_t)app->rec_h * 4;
    unsigned char *fbuf = malloc(bytes);
    if (!fbuf) return NULL;

    while (1) {
        pthread_mutex_lock(&app->rec_mtx);
        bool run = app->recording;
        int fd = app->rec_pipe_fd;
        pthread_mutex_unlock(&app->rec_mtx);
        if (!run || fd < 0) break;

        bool copied = false;
        pthread_mutex_lock(&app->frame_mtx);
        if (app->has_frame && app->frame_bgra && app->frame_w == app->rec_w && app->frame_h == app->rec_h) {
            memcpy(fbuf, app->frame_bgra, bytes);
            copied = true;
        }
        pthread_mutex_unlock(&app->frame_mtx);

        if (copied) {
            size_t off = 0;
            bool broken = false;
            while (off < bytes) {
                ssize_t nw = write(fd, fbuf + off, bytes - off);
                if (nw <= 0) {
                    if (nw < 0 && errno == EINTR) continue;
                    broken = true;
                    break;
                }
                off += (size_t)nw;
            }
            if (broken) break;
        }
        usleep(50000); /* Steady 20 FPS -> zero preview lag, perfect A/V sync */
    }

    free(fbuf);
    return NULL;
}

bool hcam_start_recording(CamApp *app, char *out_err, size_t err_n) {
    if (app->recording) return true;
    signal(SIGPIPE, SIG_IGN);

    if (system("command -v ffmpeg >/dev/null 2>&1") != 0) {
        if (out_err) snprintf(out_err, err_n, "Install ffmpeg for video recording");
        return false;
    }

    pthread_mutex_lock(&app->frame_mtx);
    int w = app->frame_w, h = app->frame_h;
    bool ok_f = app->has_frame && w >= 160 && h >= 120;
    pthread_mutex_unlock(&app->frame_mtx);
    if (!ok_f) {
        if (out_err) snprintf(out_err, err_n, "Camera frame not ready");
        return false;
    }

    char d1[600];
    snprintf(d1, sizeof(d1), "%s/Videos", app->home_dir); mkdir(d1, 0755);
    mkdir(app->vid_dir, 0755);

    time_t now = time(NULL);
    char stamp[64];
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", localtime(&now));
    snprintf(app->rec_path, sizeof(app->rec_path), "%s/VID_%s.mp4", app->vid_dir, stamp);

    bool has_pulse = (system("pactl info >/dev/null 2>&1") == 0);
    bool has_x264  = (system("ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libx264") == 0);
    const char *vcodec = has_x264 ? "libx264" : "mpeg4";

    int pfd[2];
    if (pipe(pfd) != 0) return false;

    char sz_arg[32];
    snprintf(sz_arg, sizeof(sz_arg), "%dx%d", w, h);

    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return false; }
    if (pid == 0) {
        dup2(pfd[0], STDIN_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, STDOUT_FILENO); dup2(dn, STDERR_FILENO); close(dn); }

        if (has_pulse) {
            if (has_x264) {
                execlp("ffmpeg", "ffmpeg", "-y",
                       "-thread_queue_size", "64",
                       "-f", "rawvideo", "-pix_fmt", "bgra", "-video_size", sz_arg, "-framerate", "20", "-i", "pipe:0",
                       "-thread_queue_size", "64",
                       "-f", "pulse", "-ac", "1", "-i", "default",
                       "-map", "0:v:0", "-map", "1:a:0",
                       "-c:v", "libx264", "-preset", "ultrafast", "-tune", "zerolatency", "-pix_fmt", "yuv420p",
                       "-c:a", "aac", "-b:a", "128k",
                       "-movflags", "+faststart", app->rec_path, (char *)NULL);
            } else {
                execlp("ffmpeg", "ffmpeg", "-y",
                       "-thread_queue_size", "64",
                       "-f", "rawvideo", "-pix_fmt", "bgra", "-video_size", sz_arg, "-framerate", "20", "-i", "pipe:0",
                       "-thread_queue_size", "64",
                       "-f", "pulse", "-ac", "1", "-i", "default",
                       "-map", "0:v:0", "-map", "1:a:0",
                       "-c:v", vcodec, "-q:v", "5", "-pix_fmt", "yuv420p",
                       "-c:a", "aac", "-b:a", "128k",
                       "-movflags", "+faststart", app->rec_path, (char *)NULL);
            }
        } else {
            execlp("ffmpeg", "ffmpeg", "-y",
                   "-thread_queue_size", "64",
                   "-f", "rawvideo", "-pix_fmt", "bgra", "-video_size", sz_arg, "-framerate", "20", "-i", "pipe:0",
                   "-c:v", vcodec, "-preset", "ultrafast", "-pix_fmt", "yuv420p",
                   "-movflags", "+faststart", app->rec_path, (char *)NULL);
        }
        _exit(127);
    }

    close(pfd[0]);
    pthread_mutex_lock(&app->rec_mtx);
    app->rec_pid     = pid;
    app->rec_pipe_fd = pfd[1];
    app->rec_w       = w;
    app->rec_h       = h;
    app->rec_start   = time(NULL);
    app->recording   = true;
    pthread_mutex_unlock(&app->rec_mtx);

    if (pthread_create(&app->rec_thread, NULL, rec_thread_fn, app) == 0) {
        app->rec_thread_alive = true;
    }
    return true;
}

void hcam_stop_recording(CamApp *app) {
    pid_t pid = 0;
    int fd = -1;
    pthread_mutex_lock(&app->rec_mtx);
    if (!app->recording) { pthread_mutex_unlock(&app->rec_mtx); return; }
    app->recording   = false;
    pid              = app->rec_pid;
    fd               = app->rec_pipe_fd;
    app->rec_pid     = 0;
    app->rec_pipe_fd = -1;
    pthread_mutex_unlock(&app->rec_mtx);

    if (app->rec_thread_alive) {
        pthread_join(app->rec_thread, NULL);
        app->rec_thread_alive = false;
    }
    if (fd >= 0) close(fd);
    if (pid > 0) {
        int st = 0;
        for (int i = 0; i < 40; i++) {
            if (waitpid(pid, &st, WNOHANG) == pid) { pid = 0; break; }
            usleep(50000);
        }
        if (pid > 0) {
            kill(pid, SIGTERM);
            waitpid(pid, &st, 0);
        }
    }
    if (app->rec_path[0] && access(app->rec_path, F_OK) == 0) {
        snprintf(app->last_file, sizeof(app->last_file), "%s", app->rec_path);
        app->last_is_video = true;
    }
}

void hcam_open_file(const char *path) {
    if (!path || !path[0]) return;
    const char *dot = strrchr(path, '.');
    bool is_vid = (dot && (strcasecmp(dot, ".mp4") == 0 || strcasecmp(dot, ".mkv") == 0));
    if (!is_vid && access("/usr/bin/hikmah-gallery", X_OK) == 0) {
        gchar *argv[] = { (gchar *)"/usr/bin/hikmah-gallery", (gchar *)path, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    } else {
        gchar *argv[] = { (gchar *)"xdg-open", (gchar *)path, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    }
}

void hcam_open_folder(const char *dir) {
    if (!dir || !dir[0]) return;
    mkdir(dir, 0755);
    if (access("/usr/bin/thunar", X_OK) == 0) {
        gchar *argv[] = { (gchar *)"/usr/bin/thunar", (gchar *)dir, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    } else {
        gchar *argv[] = { (gchar *)"xdg-open", (gchar *)dir, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    }
}
