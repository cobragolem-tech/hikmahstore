#include "hikmah-camera.h"

static void show_toast(CamApp *app, const char *msg);
static void trigger_capture_now(CamApp *app);
static void update_thumb(CamApp *app, const char *path, bool is_vid);

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r) {
    if (r > w * 0.5) r = w * 0.5;
    if (r > h * 0.5) r = h * 0.5;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r,  0.0,        M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r,  M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r,     y + r,     r,  M_PI,       M_PI * 1.5);
    cairo_close_path(cr);
}

static void apply_css(CamApp *app) {
    const char *acc = app->accent_hex[0] ? app->accent_hex : HCAM_DEFAULT_ACCENT;
    const char *fg  = app->accent_is_light ? "#0b111c" : "#ffffff";
    gchar *css = g_strdup_printf(
        "window.hcam-win { background-color: #0d1017; color: #f3f4f6; }\n"
        ".hcam-top { background-color: #141821; border-bottom: 1px solid #252b38; padding: 8px 12px; }\n"
        ".hcam-bot { background-color: #141821; border-top: 1px solid #252b38; padding: 12px 16px; }\n"
        ".hcam-status { color: #cbd5e1; font-size: 12.5px; font-weight: 700; }\n"
        ".hcam-hint { color: #7c8598; font-size: 11px; }\n"
        "button.hcam-tool { background-color: #1f2533; background-image: none; color: #e2e8f0; border: 1px solid #2f374a; border-radius: 999px; padding: 5px 11px; font-size: 12px; font-weight: 600; min-height: 28px; }\n"
        "button.hcam-tool:hover { background-color: #2b3346; color: #ffffff; }\n"
        "button.hcam-tool-on { background-color: %s; color: %s; border-color: %s; }\n"
        "button.hcam-tool-on:hover { background-color: %s; color: %s; }\n"
        "button.hcam-mode { background-color: transparent; background-image: none; color: #94a3b8; border: none; border-radius: 999px; padding: 5px 14px; font-size: 12.5px; font-weight: 700; min-height: 28px; }\n"
        "button.hcam-mode-on { background-color: %s; color: %s; }\n"
        "button.hcam-mode-vid { background-color: #dc2626; color: #ffffff; }\n"
        ".hcam-mode-pill { background-color: #0d1017; border: 1px solid #283042; border-radius: 999px; padding: 3px; }\n"
        "button.hcam-shutter { background-color: transparent; background-image: none; border: none; padding: 0; min-width: 60px; min-height: 60px; }\n"
        "button.hcam-thumb { background-color: #0a0d13; background-image: none; border: 1.5px solid #334155; border-radius: 10px; padding: 2px; min-width: 64px; min-height: 48px; }\n"
        "button.hcam-thumb:hover { border-color: %s; }\n"
        "button:focus { outline: none; }\n",
        acc, fg, acc, acc, fg, acc, fg, acc
    );
    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *s = gdk_screen_get_default();
        if (s) gtk_style_context_add_provider_for_screen(s, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 15);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
}

static void show_toast(CamApp *app, const char *msg) {
    snprintf(app->toast_msg, sizeof(app->toast_msg), "%.199s", msg ? msg : "");
    app->toast_alpha = 1.0;
    app->toast_hold_ticks = 55;
    if (app->view_area) gtk_widget_queue_draw(app->view_area);
}

static void update_status(CamApp *app) {
    char buf[192];
    if (app->streaming && app->cur_dev >= 0 && app->cur_dev < app->dev_cnt)
        snprintf(buf, sizeof(buf), "%s  •  %dx%d", app->devs[app->cur_dev].name, app->cap_w, app->cap_h);
    else
        snprintf(buf, sizeof(buf), "%s", app->cam_err[0] ? app->cam_err : "No Camera Detected");
    gtk_label_set_text(GTK_LABEL(app->lbl_status), buf);
}

static void set_cls(GtkWidget *w, const char *c, bool on) {
    GtkStyleContext *sc = gtk_widget_get_style_context(w);
    if (on) gtk_style_context_add_class(sc, c);
    else    gtk_style_context_remove_class(sc, c);
}

static void sync_ui(CamApp *app) {
    set_cls(app->btn_mode_photo, "hcam-mode-on",  !app->video_mode);
    set_cls(app->btn_mode_video, "hcam-mode-vid",  app->video_mode);
    set_cls(app->btn_grid,       "hcam-tool-on",   app->show_grid);
    set_cls(app->btn_mirror,     "hcam-tool-on",   app->mirror_x);
    set_cls(app->btn_timer,      "hcam-tool-on",   app->timer_sec > 0);
    char tb[16]; snprintf(tb, sizeof(tb), "Timer %ds", app->timer_sec);
    gtk_label_set_text(GTK_LABEL(app->lbl_timer), tb);
    gtk_widget_set_sensitive(app->btn_mode_photo, !app->recording);
    gtk_widget_set_sensitive(app->btn_mode_video, !app->recording);
    gtk_widget_set_sensitive(app->btn_switch,     !app->recording);
    gtk_widget_queue_draw(app->btn_shutter);
    gtk_widget_queue_draw(app->view_area);
}

static gboolean on_shutter_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    CamApp *app = (CamApp *)data;
    int aw = gtk_widget_get_allocated_width(w), ah = gtk_widget_get_allocated_height(w);
    double cx = aw * 0.5, cy = ah * 0.5, r = fmin(aw, ah) * 0.5 - 3.0;
    cairo_set_source_rgba(cr, 1, 1, 1, 0.92);
    cairo_set_line_width(cr, 3.0);
    cairo_arc(cr, cx, cy, r, 0, 2.0 * M_PI);
    cairo_stroke(cr);
    if (app->recording) {
        double s = r * 0.80;
        rrect(cr, cx - s * 0.5, cy - s * 0.5, s, s, 6.0);
        cairo_set_source_rgb(cr, 0.94, 0.24, 0.24);
    } else if (app->video_mode) {
        cairo_arc(cr, cx, cy, r - 6.0, 0, 2.0 * M_PI);
        cairo_set_source_rgb(cr, 0.92, 0.22, 0.22);
    } else {
        cairo_arc(cr, cx, cy, r - 6.0, 0, 2.0 * M_PI);
        cairo_set_source_rgb(cr, 0.96, 0.97, 1.0);
    }
    cairo_fill(cr);
    return TRUE;
}

static gboolean on_view_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    CamApp *app = (CamApp *)data;
    int aw = gtk_widget_get_allocated_width(w), ah = gtk_widget_get_allocated_height(w);
    cairo_set_source_rgb(cr, 0.04, 0.05, 0.07);
    cairo_rectangle(cr, 0, 0, aw, ah);
    cairo_fill(cr);

    double vx = 0, vy = 0, vw = aw, vh = ah;
    pthread_mutex_lock(&app->frame_mtx);
    bool got = (app->has_frame && app->frame_bgra && app->frame_w > 0 && app->frame_h > 0);
    if (got) {
        double sc = fmin((double)aw / app->frame_w, (double)ah / app->frame_h);
        vw = app->frame_w * sc; vh = app->frame_h * sc;
        vx = (aw - vw) * 0.5;   vy = (ah - vh) * 0.5;
        cairo_surface_t *s = cairo_image_surface_create_for_data(
            app->frame_bgra, CAIRO_FORMAT_RGB24, app->frame_w, app->frame_h, app->frame_w * 4);
        cairo_save(cr);
        cairo_translate(cr, vx, vy);
        cairo_scale(cr, sc, sc);
        cairo_set_source_surface(cr, s, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_surface_destroy(s);
        app->drawn_seq = app->frame_seq;
    }
    pthread_mutex_unlock(&app->frame_mtx);

    if (!got) {
        const char *msg = app->cam_err[0] ? app->cam_err : "Starting camera...";
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 15.5);
        cairo_text_extents_t ex; cairo_text_extents(cr, msg, &ex);
        cairo_set_source_rgba(cr, 0.72, 0.76, 0.85, 0.92);
        cairo_move_to(cr, (aw - ex.width) * 0.5, ah * 0.5);
        cairo_show_text(cr, msg);
        return FALSE;
    }

    /* 9-Box Rule of Thirds Grid */
    if (app->show_grid) {
        cairo_save(cr);
        for (int pass = 0; pass < 2; pass++) {
            cairo_set_source_rgba(cr, pass ? 1.0 : 0.0, pass ? 1.0 : 0.0, pass ? 1.0 : 0.0, pass ? 0.58 : 0.34);
            cairo_set_line_width(cr, pass ? 1.1 : 2.2);
            for (int i = 1; i <= 2; i++) {
                double gx = vx + vw * (i / 3.0), gy = vy + vh * (i / 3.0);
                cairo_move_to(cr, gx, vy); cairo_line_to(cr, gx, vy + vh);
                cairo_move_to(cr, vx, gy); cairo_line_to(cr, vx + vw, gy);
            }
            cairo_stroke(cr);
        }
        double mx = vx + vw * 0.5, my = vy + vh * 0.5;
        cairo_set_source_rgba(cr, 1, 1, 1, 0.45);
        cairo_move_to(cr, mx - 8, my); cairo_line_to(cr, mx + 8, my);
        cairo_move_to(cr, mx, my - 8); cairo_line_to(cr, mx, my + 8);
        cairo_stroke(cr);
        cairo_restore(cr);
    }

    if (app->recording) {
        long sec = (long)(time(NULL) - app->rec_start); if (sec < 0) sec = 0;
        char rb[32]; snprintf(rb, sizeof(rb), "REC  %02ld:%02ld", sec / 60, sec % 60);
        rrect(cr, vx + 14, vy + 14, 108, 30, 15);
        cairo_set_source_rgba(cr, 0.08, 0.09, 0.12, 0.85); cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.94, 0.24, 0.24, 0.85); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
        if ((sec % 2) == 0) {
            cairo_set_source_rgb(cr, 0.96, 0.24, 0.24);
            cairo_arc(cr, vx + 28, vy + 29, 4.6, 0, 2.0 * M_PI); cairo_fill(cr);
        }
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 12.5); cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_move_to(cr, vx + 40, vy + 33.5); cairo_show_text(cr, rb);
    }

    if (app->cd_remain > 0) {
        char cb[16]; snprintf(cb, sizeof(cb), "%d", app->cd_remain);
        cairo_arc(cr, vx + vw * 0.5, vy + vh * 0.5, 48, 0, 2.0 * M_PI);
        cairo_set_source_rgba(cr, 0.06, 0.08, 0.12, 0.78); cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, app->acc_r, app->acc_g, app->acc_b); cairo_set_line_width(cr, 3); cairo_stroke(cr);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 44);
        cairo_text_extents_t ex; cairo_text_extents(cr, cb, &ex);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_move_to(cr, vx + vw * 0.5 - ex.width * 0.5 - ex.x_bearing, vy + vh * 0.5 + ex.height * 0.5);
        cairo_show_text(cr, cb);
    }

    if (app->flash_alpha > 0.01) {
        cairo_set_source_rgba(cr, 1, 1, 1, app->flash_alpha);
        cairo_rectangle(cr, vx, vy, vw, vh); cairo_fill(cr);
    }

    if (app->toast_alpha > 0.01 && app->toast_msg[0]) {
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 12.5);
        cairo_text_extents_t ex; cairo_text_extents(cr, app->toast_msg, &ex);
        double pw = ex.width + 26, ph = 30, px = vx + (vw - pw) * 0.5, py = vy + vh - ph - 14;
        rrect(cr, px, py, pw, ph, 15);
        cairo_set_source_rgba(cr, 0.08, 0.10, 0.15, 0.88 * app->toast_alpha); cairo_fill(cr);
        cairo_set_source_rgba(cr, 0.96, 0.98, 1.0, app->toast_alpha);
        cairo_move_to(cr, px + 13, py + 19.5); cairo_show_text(cr, app->toast_msg);
    }
    return FALSE;
}

static void update_thumb(CamApp *app, const char *path, bool is_vid) {
    if (!is_vid && path && access(path, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, 58, 42, TRUE, NULL);
        if (pb) {
            gtk_image_set_from_pixbuf(GTK_IMAGE(app->thumb_img), pb);
            g_object_unref(pb);
            gtk_widget_set_tooltip_text(app->btn_thumb, "Open last photo in Hikmah Gallery");
            return;
        }
    }
    gtk_image_set_from_icon_name(GTK_IMAGE(app->thumb_img),
        is_vid ? "video-x-generic" : "image-x-generic", GTK_ICON_SIZE_LARGE_TOOLBAR);
}

static void trigger_capture_now(CamApp *app) {
    if (!app->video_mode) {
        char out[768];
        if (hcam_save_photo(app, out, sizeof(out))) {
            app->flash_alpha = 0.85;
            update_thumb(app, out, false);
            const char *sl = strrchr(out, '/');
            char msg[200]; snprintf(msg, sizeof(msg), "Saved: Pictures/Camera/%s", sl ? sl + 1 : out);
            show_toast(app, msg);
        } else show_toast(app, "Capture failed — camera not ready");
    } else if (!app->recording) {
        char err[160] = "";
        if (hcam_start_recording(app, err, sizeof(err))) { show_toast(app, "Recording started..."); sync_ui(app); }
        else show_toast(app, err[0] ? err : "Could not start recording");
    } else {
        hcam_stop_recording(app);
        sync_ui(app);
        if (app->last_file[0]) {
            update_thumb(app, app->last_file, true);
            const char *sl = strrchr(app->last_file, '/');
            char msg[200]; snprintf(msg, sizeof(msg), "Saved: Videos/Camera/%s", sl ? sl + 1 : app->last_file);
            show_toast(app, msg);
        }
    }
}

static gboolean on_cd_tick(gpointer d) {
    CamApp *a = (CamApp *)d;
    if (--a->cd_remain <= 0) { a->cd_tid = 0; a->cd_remain = 0; trigger_capture_now(a); return G_SOURCE_REMOVE; }
    gtk_widget_queue_draw(a->view_area);
    return G_SOURCE_CONTINUE;
}

static void on_shutter(GtkButton *b, gpointer d) {
    (void)b; CamApp *a = (CamApp *)d;
    if (a->recording) { trigger_capture_now(a); return; }
    if (a->cd_tid > 0) { g_source_remove(a->cd_tid); a->cd_tid = 0; a->cd_remain = 0; show_toast(a, "Timer cancelled"); return; }
    if (!a->streaming) { show_toast(a, "No active camera"); return; }
    if (a->timer_sec > 0) { a->cd_remain = a->timer_sec; gtk_widget_queue_draw(a->view_area); a->cd_tid = g_timeout_add(1000, on_cd_tick, a); }
    else trigger_capture_now(a);
}

static void on_photo(GtkButton *b, gpointer d)  { (void)b; CamApp *a = (CamApp *)d; if (!a->recording) { a->video_mode = false; sync_ui(a); } }
static void on_video(GtkButton *b, gpointer d)  { (void)b; CamApp *a = (CamApp *)d; if (!a->recording) { a->video_mode = true;  sync_ui(a); } }
static void on_grid(GtkButton *b, gpointer d)   { (void)b; CamApp *a = (CamApp *)d; a->show_grid = !a->show_grid; sync_ui(a); show_toast(a, a->show_grid ? "9-Box Grid: ON" : "9-Box Grid: OFF"); }
static void on_mirror(GtkButton *b, gpointer d) { (void)b; CamApp *a = (CamApp *)d; a->mirror_x  = !a->mirror_x;  sync_ui(a); show_toast(a, a->mirror_x  ? "Mirror: ON" : "Mirror: OFF"); }
static void on_timer(GtkButton *b, gpointer d)  { (void)b; CamApp *a = (CamApp *)d; a->timer_sec = (a->timer_sec == 0) ? 3 : (a->timer_sec == 3 ? 5 : 0); sync_ui(a); }
static void on_folder(GtkButton *b, gpointer d) { (void)b; CamApp *a = (CamApp *)d; hcam_open_folder(a->video_mode ? a->vid_dir : a->pic_dir); }
static void on_thumb(GtkButton *b, gpointer d)  { (void)b; CamApp *a = (CamApp *)d; if (a->last_file[0] && access(a->last_file, F_OK) == 0) hcam_open_file(a->last_file); else on_folder(NULL, a); }

static void on_switch(GtkButton *b, gpointer d) {
    (void)b; CamApp *a = (CamApp *)d;
    if (a->recording) return;
    hcam_stop_stream(a); hcam_scan_devices(a);
    if (a->dev_cnt > 0) { int n = (a->cur_dev + 1) % a->dev_cnt; hcam_start_stream(a, n); show_toast(a, a->devs[n].name); }
    else show_toast(a, "No camera detected");
    update_status(a);
}

static gboolean on_key(GtkWidget *w, GdkEventKey *ev, gpointer d) {
    (void)w; CamApp *a = (CamApp *)d;
    if (ev->keyval == GDK_KEY_space || ev->keyval == GDK_KEY_Return) { on_shutter(NULL, a); return TRUE; }
    if (ev->keyval == GDK_KEY_g || ev->keyval == GDK_KEY_G) { on_grid(NULL, a); return TRUE; }
    if (ev->keyval == GDK_KEY_m || ev->keyval == GDK_KEY_M) { on_mirror(NULL, a); return TRUE; }
    if (ev->keyval == GDK_KEY_t || ev->keyval == GDK_KEY_T) { on_timer(NULL, a); return TRUE; }
    return FALSE;
}

static gboolean on_tick(gpointer d) {
    CamApp *a = (CamApp *)d;
    bool red = (a->frame_seq != a->drawn_seq || a->recording);
    if (a->flash_alpha > 0.0) { a->flash_alpha = fmax(0.0, a->flash_alpha - 0.14); red = true; }
    if (a->toast_alpha > 0.0) {
        if (a->toast_hold_ticks > 0) a->toast_hold_ticks--;
        else { a->toast_alpha = fmax(0.0, a->toast_alpha - 0.06); red = true; }
    }
    if (red && a->view_area) gtk_widget_queue_draw(a->view_area);
    return G_SOURCE_CONTINUE;
}

static void on_destroy(GtkWidget *w, gpointer d) {
    (void)w; CamApp *a = (CamApp *)d;
    if (a->anim_tid) g_source_remove(a->anim_tid);
    if (a->cd_tid)   g_source_remove(a->cd_tid);
    hcam_stop_stream(a);
    gtk_main_quit();
}

static GtkWidget *mk_btn(const char *lbl, const char *cls, GCallback cb, CamApp *app) {
    GtkWidget *b = gtk_button_new_with_label(lbl);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), cls);
    g_signal_connect(b, "clicked", cb, app);
    return b;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    static CamApp app;
    memset(&app, 0, sizeof(app));
    app.v4l_fd = -1; app.rec_pipe_fd = -1;
    app.show_grid = true; app.mirror_x = true;
    pthread_mutex_init(&app.frame_mtx, NULL);
    pthread_mutex_init(&app.rec_mtx,   NULL);

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir, sizeof(app.home_dir), "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.sys_conf, sizeof(app.sys_conf), "%s/.config/hikmah/taskbar.conf", app.home_dir);
    snprintf(app.pic_dir,  sizeof(app.pic_dir),  "%s/Pictures/Camera", app.home_dir);
    snprintf(app.vid_dir,  sizeof(app.vid_dir),  "%s/Videos/Camera",   app.home_dir);
    hcam_load_theme(&app); apply_css(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.win), "hcam-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Hikmah Camera");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 900, 600);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-camera");
    g_signal_connect(app.win, "destroy",         G_CALLBACK(on_destroy), &app);
    g_signal_connect(app.win, "key-press-event", G_CALLBACK(on_key),     &app);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *top  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(top), "hcam-top");

    app.lbl_status = gtk_label_new("Detecting camera...");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_status), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(app.lbl_status), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_status), "hcam-status");

    app.btn_grid   = mk_btn("3×3 Grid",   "hcam-tool", G_CALLBACK(on_grid),   &app);
    app.btn_mirror = mk_btn("Mirror",     "hcam-tool", G_CALLBACK(on_mirror), &app);
    app.btn_switch = mk_btn("Switch Cam", "hcam-tool", G_CALLBACK(on_switch), &app);
    GtkWidget *b_dir = mk_btn("Folder",   "hcam-tool", G_CALLBACK(on_folder), &app);

    app.btn_timer = gtk_button_new();
    gtk_widget_set_can_focus(app.btn_timer, FALSE);
    app.lbl_timer = gtk_label_new("Timer 0s");
    gtk_container_add(GTK_CONTAINER(app.btn_timer), app.lbl_timer);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_timer), "hcam-tool");
    g_signal_connect(app.btn_timer, "clicked", G_CALLBACK(on_timer), &app);

    gtk_box_pack_start(GTK_BOX(top), app.lbl_status, TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(top),   b_dir,          FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   app.btn_switch, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   app.btn_timer,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   app.btn_mirror, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   app.btn_grid,   FALSE, FALSE, 0);

    app.view_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(app.view_area, 640, 400);
    g_signal_connect(app.view_area, "draw", G_CALLBACK(on_view_draw), &app);

    GtkWidget *bot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(bot), "hcam-bot");

    app.btn_thumb = gtk_button_new();
    gtk_widget_set_can_focus(app.btn_thumb, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_thumb), "hcam-thumb");
    app.thumb_img = gtk_image_new_from_icon_name("image-x-generic", GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_container_add(GTK_CONTAINER(app.btn_thumb), app.thumb_img);
    g_signal_connect(app.btn_thumb, "clicked", G_CALLBACK(on_thumb), &app);

    GtkWidget *mid = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_set_halign(mid, GTK_ALIGN_CENTER);
    GtkWidget *mpill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
    gtk_widget_set_valign(mpill, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(mpill), "hcam-mode-pill");
    app.btn_mode_photo = mk_btn("Photo", "hcam-mode", G_CALLBACK(on_photo), &app);
    app.btn_mode_video = mk_btn("Video", "hcam-mode", G_CALLBACK(on_video), &app);
    gtk_box_pack_start(GTK_BOX(mpill), app.btn_mode_photo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mpill), app.btn_mode_video, FALSE, FALSE, 0);

    app.btn_shutter = gtk_button_new();
    gtk_widget_set_can_focus(app.btn_shutter, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_shutter), "hcam-shutter");
    GtkWidget *sh_da = gtk_drawing_area_new();
    gtk_widget_set_size_request(sh_da, 60, 60);
    g_signal_connect(sh_da, "draw", G_CALLBACK(on_shutter_draw), &app);
    gtk_container_add(GTK_CONTAINER(app.btn_shutter), sh_da);
    g_signal_connect(app.btn_shutter, "clicked", G_CALLBACK(on_shutter), &app);

    gtk_box_pack_start(GTK_BOX(mid), mpill,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mid), app.btn_shutter, FALSE, FALSE, 0);

    GtkWidget *hint = gtk_label_new("Space: Shoot\nG: 3×3 Grid  •  M: Mirror");
    gtk_label_set_xalign(GTK_LABEL(hint), 1.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hint), "hcam-hint");

    gtk_box_pack_start(GTK_BOX(bot), app.btn_thumb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bot), mid,           TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(bot),   hint,          FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(root), top,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), app.view_area, TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(root),   bot,           FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(app.win), root);

    hcam_scan_devices(&app);
    if (app.dev_cnt > 0) hcam_start_stream(&app, 0);
    else snprintf(app.cam_err, sizeof(app.cam_err), "No camera detected — plug in webcam & click Switch Cam");

    update_status(&app);
    sync_ui(&app);
    gtk_widget_show_all(app.win);
    app.anim_tid = g_timeout_add(33, on_tick, &app);
    gtk_main();

    free(app.frame_bgra);
    pthread_mutex_destroy(&app.frame_mtx);
    pthread_mutex_destroy(&app.rec_mtx);
    return 0;
}
