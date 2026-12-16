#include "hikmah-greeter.h"
#include <pthread.h>
#include <security/pam_appl.h>

static bool g_preview = false;
static bool g_lock_mode = false;
static bool g_grabbed = false;
static int g_grab_tries = 0;
static char g_pend_pw[256] = "";
static bool g_has_pend = false;

static void open_signin(GreeterApp *a);
static void close_signin(GreeterApp *a);
static void update_caps(GreeterApp *a);
static void select_user(GreeterApp *a, int idx);

static void apply_css(GreeterApp *a) {
    static const char *css =
        "window.hg-win { background-color: #050914; color: #f8fafc; }\n"
        ".hg-uname { font-size: 27px; font-weight: 700; color: #fff;\n"
        "  text-shadow: 0 2px 10px rgba(0,0,0,0.55); }\n"
        ".hg-usub { font-size: 12.5px; font-weight: 600; color: rgba(226,232,240,0.82); }\n"
        ".hg-pass-box { background-color: rgba(15,23,42,0.76);\n"
        "  border: 1.5px solid rgba(255,255,255,0.22); border-bottom: 2px solid #38bdf8;\n"
        "  border-radius: 10px; padding: 3px 6px 3px 12px;\n"
        "  box-shadow: 0 8px 26px rgba(0,0,0,0.45); }\n"
        ".hg-pass-err { border-color: rgba(248,113,113,0.85); border-bottom-color: #ef4444; }\n"
        "entry.hg-entry { background: transparent; border: none; box-shadow: none;\n"
        "  color: #fff; caret-color: #38bdf8; font-size: 15px;\n"
        "  min-height: 36px; min-width: 224px; }\n"
        "entry.hg-entry:focus { outline: none; box-shadow: none; }\n"
        "button.hg-in { background: transparent; background-image: none;\n"
        "  color: rgba(226,232,240,0.88); border: none; border-radius: 8px;\n"
        "  min-width: 34px; min-height: 34px; padding: 0; }\n"
        "button.hg-in:hover { background-color: rgba(255,255,255,0.14); color: #fff; }\n"
        "button.hg-go { background-color: #0284c7; background-image: none; color: #fff;\n"
        "  border: none; border-radius: 8px; min-width: 36px; min-height: 34px; padding: 0; }\n"
        "button.hg-go:hover { background-color: #0ea5e9; }\n"
        ".hg-caps { background-color: rgba(245,158,11,0.22); color: #fde68a;\n"
        "  border: 1px solid rgba(251,191,36,0.4); border-radius: 999px;\n"
        "  padding: 3px 12px; font-size: 11.5px; font-weight: 700; }\n"
        ".hg-err { color: #fca5a5; font-size: 12.5px; font-weight: 600;\n"
        "  text-shadow: 0 1px 6px rgba(0,0,0,0.65); }\n"
        ".hg-bar { padding: 14px 22px; }\n"
        "button.hg-bbtn { background-color: rgba(15,23,42,0.52); background-image: none;\n"
        "  color: rgba(248,250,252,0.92); border: 1px solid rgba(255,255,255,0.15);\n"
        "  border-radius: 10px; padding: 6px 11px; min-height: 36px; font-weight: 600; }\n"
        "button.hg-bbtn:hover { background-color: rgba(30,41,59,0.82);\n"
        "  border-color: rgba(255,255,255,0.32); color: #fff; }\n"
        ".hg-stat { background-color: rgba(15,23,42,0.50); color: rgba(248,250,252,0.92);\n"
        "  border: 1px solid rgba(255,255,255,0.14); border-radius: 10px;\n"
        "  padding: 6px 10px; min-height: 36px; font-size: 12px; font-weight: 700; }\n"
        "popover.hg-pop { background-color: rgba(15,23,42,0.95);\n"
        "  border: 1px solid rgba(255,255,255,0.18); border-radius: 13px;\n"
        "  padding: 6px; box-shadow: 0 14px 36px rgba(0,0,0,0.6); }\n"
        "button.hg-pitem { background: transparent; background-image: none; color: #e2e8f0;\n"
        "  border: none; border-radius: 9px; padding: 8px 14px;\n"
        "  font-size: 13px; font-weight: 600; min-width: 162px; }\n"
        "button.hg-pitem:hover { background-color: rgba(56,189,248,0.20); color: #fff; }\n"
        "button.hg-pdanger:hover { background-color: rgba(239,68,68,0.25); color: #fca5a5; }\n"
        ".hg-osk { background-color: rgba(12,18,32,0.92);\n"
        "  border: 1px solid rgba(255,255,255,0.16); border-radius: 16px;\n"
        "  padding: 10px 12px; box-shadow: 0 16px 40px rgba(0,0,0,0.65); }\n"
        "button.hg-key { background-color: rgba(30,41,59,0.88); background-image: none;\n"
        "  color: #f1f5f9; border: 1px solid rgba(255,255,255,0.11); border-radius: 8px;\n"
        "  font-size: 13.5px; font-weight: 600; min-height: 38px; padding: 0 6px; }\n"
        "button.hg-key:hover { background-color: rgba(51,65,85,0.95);\n"
        "  border-color: rgba(56,189,248,0.55); }\n"
        "button.hg-key:active, button.hg-key-on {\n"
        "  background-color: #0284c7; color: #fff; border-color: #38bdf8; }\n"
        ".hg-menu-card { background-color: rgba(15,23,42,0.96);\n"
        "  border: 1px solid rgba(255,255,255,0.20); border-radius: 13px;\n"
        "  padding: 6px; box-shadow: 0 14px 36px rgba(0,0,0,0.65); }\n"
        "button:focus { outline: none; }\n";
    a->css_prov = gtk_css_provider_new();
    gtk_css_provider_load_from_data(a->css_prov, css, -1, NULL);
    GdkScreen *s = gdk_screen_get_default();
    if (s) gtk_style_context_add_provider_for_screen(
        s, GTK_STYLE_PROVIDER(a->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 20);
}

static void ensure_walls(GreeterApp *a, int w, int h) {
    if (w < 320 || h < 200 || (a->wall_sharp && a->scr_w == w && a->scr_h == h)) return;
    a->scr_w = w; a->scr_h = h;
    if (a->wall_sharp) { cairo_surface_destroy(a->wall_sharp); a->wall_sharp = NULL; }
    if (a->wall_blur)  { cairo_surface_destroy(a->wall_blur);  a->wall_blur  = NULL; }
    char wp[512] = "";
    hg_find_best_wallpaper(a->user_cnt > 0 ? &a->users[a->cur_user] : NULL, wp, sizeof(wp));
    a->wall_sharp = hg_load_wallpaper_surface(wp, w, h);
    a->wall_blur  = hg_make_blurred_surface(a->wall_sharp, 7);
}

static void draw_ctext(cairo_t *cr, const char *txt, double cx, double y,
                       double sz, bool bold, double al) {
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, sz);
    cairo_text_extents_t ex;
    cairo_text_extents(cr, txt, &ex);
    double x = cx - ex.width * 0.5 - ex.x_bearing;
    cairo_set_source_rgba(cr, 0, 0, 0, 0.42 * al);
    cairo_move_to(cr, x, y + 3.0); cairo_show_text(cr, txt);
    cairo_set_source_rgba(cr, 1, 1, 1, al);
    cairo_move_to(cr, x, y); cairo_show_text(cr, txt);
}

static gboolean on_bg_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    int aw = gtk_widget_get_allocated_width(w), ah = gtk_widget_get_allocated_height(w);
    ensure_walls(a, aw, ah);
    if (a->wall_sharp) { cairo_set_source_surface(cr, a->wall_sharp, 0, 0); cairo_paint(cr); }

    double ba = a->curtain_prog * (1.0 - a->unlock_fade);
    if (a->wall_blur && ba > 0.005) {
        cairo_set_source_surface(cr, a->wall_blur, 0, 0);
        cairo_paint_with_alpha(cr, ba);
    }

    if (a->curtain_prog < 0.99 && !a->unlocking) {
        double p = a->curtain_prog, al = pow(1.0 - p, 1.35), sy = -p * (ah * 0.44);
        cairo_pattern_t *gt = cairo_pattern_create_linear(0, 0, 0, ah * 0.45);
        cairo_pattern_add_color_stop_rgba(gt, 0, 0, 0, 0, 0.30 * al);
        cairo_pattern_add_color_stop_rgba(gt, 1, 0, 0, 0, 0);
        cairo_set_source(cr, gt);
        cairo_rectangle(cr, 0, 0, aw, ah * 0.45); cairo_fill(cr);
        cairo_pattern_destroy(gt);

        time_t now = time(NULL); struct tm tm_n; localtime_r(&now, &tm_n);
        int hr = tm_n.tm_hour % 12; if (hr == 0) hr = 12;
        char tb[32], db[96];
        snprintf(tb, sizeof(tb), "%d:%02d", hr, tm_n.tm_min);
        strftime(db, sizeof(db), "%A, %B %-d", &tm_n);

        double cx = aw * 0.5, cy = ah * 0.27 + sy;
        double csz = fmax(64.0, fmin(108.0, ah * 0.135));
        draw_ctext(cr, tb, cx, cy, csz, true, al);
        draw_ctext(cr, db, cx, cy + 42.0, fmax(18.0, ah * 0.028), false, al * 0.92);

        double bob = sin((double)(g_get_monotonic_time() / 420000.0)) * 4.5;
        double hy = ah - 92.0 + sy * 0.65;
        cairo_set_source_rgba(cr, 1, 1, 1, 0.74 * al);
        hg_draw_icon_path(cr, HG_IC_CHEV_UP, cx - 12.0, hy - 26.0 + bob, 24.0, 100, false);
        draw_ctext(cr, "Swipe up or click to unlock", cx, hy + 10.0, 13.5, false, al * 0.80);
    }
    return FALSE;
}

static gboolean on_avatar_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    double cx = aw * 0.5;
    double cy = ah * 0.5 - 2.0;
    double r  = 60.0;

    /* Clean soft drop shadow, ZERO white border ring */
    cairo_pattern_t *sh = cairo_pattern_create_radial(cx, cy + 6.0, r * 0.72, cx, cy + 6.0, r + 14.0);
    cairo_pattern_add_color_stop_rgba(sh, 0.0, 0.0, 0.0, 0.0, 0.58);
    cairo_pattern_add_color_stop_rgba(sh, 0.72, 0.0, 0.0, 0.0, 0.24);
    cairo_pattern_add_color_stop_rgba(sh, 1.0, 0.0, 0.0, 0.0, 0.0);
    cairo_set_source(cr, sh);
    cairo_arc(cr, cx, cy + 6.0, r + 14.0, 0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(sh);

    cairo_save(cr);
    cairo_arc(cr, cx, cy, r, 0, 2.0 * M_PI);
    cairo_clip(cr);
    if (a->avatar_surf) {
        cairo_set_source_surface(cr, a->avatar_surf, cx - r, cy - r);
        cairo_paint(cr);
    } else {
        cairo_pattern_t *pg = cairo_pattern_create_linear(cx - r, cy - r, cx + r, cy + r);
        cairo_pattern_add_color_stop_rgb(pg, 0.0, 0.10, 0.38, 0.74);
        cairo_pattern_add_color_stop_rgb(pg, 1.0, 0.05, 0.16, 0.36);
        cairo_set_source(cr, pg);
        cairo_paint(cr);
        cairo_pattern_destroy(pg);

        const char *dn = (a->user_cnt > 0) ? a->users[a->cur_user].display_name : "H";
        char ini[2] = { (char)toupper((unsigned char)(dn[0] ? dn[0] : 'H')), '\0' };
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 54.0);
        cairo_text_extents_t ex;
        cairo_text_extents(cr, ini, &ex);
        double tx = cx - ex.width * 0.5 - ex.x_bearing;
        double ty = cy - ex.height * 0.5 - ex.y_bearing;
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.30);
        cairo_move_to(cr, tx, ty + 2.0);
        cairo_show_text(cr, ini);
        cairo_set_source_rgba(cr, 0.96, 0.98, 1.0, 0.96);
        cairo_move_to(cr, tx, ty);
        cairo_show_text(cr, ini);
    }
    cairo_restore(cr);
    return FALSE;
}


static void apply_visible_cursor(GtkWidget *w, gpointer d) {
    (void)d;
    GdkDisplay *dp = gdk_display_get_default();
    if (!dp) return;
    GdkCursor *cur = gdk_cursor_new_for_display(dp, GDK_LEFT_PTR);
    if (!cur) cur = gdk_cursor_new_from_name(dp, "left_ptr");
    if (!cur) cur = gdk_cursor_new_from_name(dp, "default");
    if (!cur) return;
    GdkWindow *rw = gdk_get_default_root_window();
    if (rw) gdk_window_set_cursor(rw, cur);
    GdkWindow *ww = gtk_widget_get_window(w);
    if (ww) gdk_window_set_cursor(ww, cur);
    g_object_unref(cur);
}

static gboolean try_grab_seat_cb(gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    if (!g_lock_mode || g_grabbed) return G_SOURCE_REMOVE;
    GdkWindow *ww = gtk_widget_get_window(a->win);
    GdkDisplay *dp = gdk_display_get_default();
    GdkSeat *seat = dp ? gdk_display_get_default_seat(dp) : NULL;
    if (!ww || !seat) return G_SOURCE_CONTINUE;
    GdkCursor *cur = gdk_cursor_new_for_display(dp, GDK_LEFT_PTR);
    GdkGrabStatus st = gdk_seat_grab(seat, ww, GDK_SEAT_CAPABILITY_ALL, TRUE, cur, NULL, NULL, NULL);
    if (cur) g_object_unref(cur);
    if (st == GDK_GRAB_SUCCESS) {
        g_grabbed = true;
        gdk_window_focus(ww, GDK_CURRENT_TIME);
        apply_visible_cursor(a->win, NULL);
        return G_SOURCE_REMOVE;
    }
    return (++g_grab_tries > 40) ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE;
}

static gboolean on_win_mapped(GtkWidget *w, GdkEvent *ev, gpointer d) {
    (void)ev;
    apply_visible_cursor(w, NULL);
    if (g_lock_mode && !g_grabbed) { g_grab_tries = 0; g_timeout_add(40, try_grab_seat_cb, d); }
    return FALSE;
}

static void release_lock_grab(void) {
    if (!g_grabbed) return;
    GdkDisplay *dp = gdk_display_get_default();
    GdkSeat *seat = dp ? gdk_display_get_default_seat(dp) : NULL;
    if (seat) gdk_seat_ungrab(seat);
    g_grabbed = false;
}

typedef struct { GreeterApp *app; char user[64]; char pass[256]; bool ok; } PamJob;
static void fail_pw(GreeterApp *a, const char *msg);

static int pam_conv_fn(int n, const struct pam_message **msg, struct pam_response **resp, void *ud) {
    if (n <= 0 || !ud) return PAM_CONV_ERR;
    struct pam_response *r = calloc((size_t)n, sizeof(struct pam_response));
    if (!r) return PAM_BUF_ERR;
    for (int i = 0; i < n; i++) {
        if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF || msg[i]->msg_style == PAM_PROMPT_ECHO_ON)
            r[i].resp = strdup((const char *)ud);
    }
    *resp = r;
    return PAM_SUCCESS;
}

static gboolean on_pam_done_idle(gpointer d) {
    PamJob *j = (PamJob *)d; GreeterApp *a = j->app; bool ok = j->ok;
    memset(j->pass, 0, sizeof(j->pass)); free(j);
    if (ok) {
        gtk_spinner_stop(GTK_SPINNER(a->spinner)); gtk_widget_hide(a->spinner);
        gtk_label_set_text(GTK_LABEL(a->lbl_error), "");
        if (a->osk_visible) { a->osk_visible = false; gtk_widget_hide(a->osk_box); }
        a->unlocking = true; a->unlock_fade = 0.0;
    } else fail_pw(a, "Incorrect password. Please try again.");
    return G_SOURCE_REMOVE;
}

static void *pam_thread_fn(void *arg) {
    PamJob *j = (PamJob *)arg;
    struct pam_conv conv = { pam_conv_fn, j->pass };
    pam_handle_t *pamh = NULL;
    const char *svc = (access("/etc/pam.d/hikmah-lock", R_OK) == 0) ? "hikmah-lock" : "login";
    int rc = pam_start(svc, j->user, &conv, &pamh);
    if (rc == PAM_SUCCESS) {
        rc = pam_authenticate(pamh, 0);
        if (rc == PAM_SUCCESS) pam_acct_mgmt(pamh, 0);
        pam_end(pamh, rc);
    }
    j->ok = (rc == PAM_SUCCESS);
    memset(j->pass, 0, sizeof(j->pass));
    g_idle_add(on_pam_done_idle, j);
    return NULL;
}

static void start_session(GreeterApp *a) {
    if (g_preview || g_lock_mode) { release_lock_grab(); gtk_main_quit(); return; }
    const char *sk = "xfce";
    bool has_xfce = false;
    for (int i = 0; i < a->sess_cnt; i++) {
        if (strcasecmp(a->sessions[i].key, "xfce") == 0) { has_xfce = true; break; }
    }
    if (!has_xfce) {
        const char *def = lightdm_greeter_get_default_session_hint(a->greeter);
        sk = (def && def[0]) ? def : ((a->sess_cnt > 0) ? a->sessions[0].key : NULL);
    }
    GError *err = NULL;
    if (!lightdm_greeter_start_session_sync(a->greeter, sk, &err)) {
        a->unlocking = false; a->unlock_fade = 0.0; a->auth_busy = false;
        gtk_label_set_text(GTK_LABEL(a->lbl_error),
                           (err && err->message) ? err->message : "Failed to start session");
        if (err) g_error_free(err);
        gtk_widget_show(a->auth_box);
        gtk_widget_set_opacity(a->auth_box, 1.0);
        gtk_widget_set_opacity(a->bottom_bar, 1.0);
    }
}

static gboolean on_anim_tick(gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    bool draw = false;
    if (!a->dragging && fabs(a->curtain_target - a->curtain_prog) > 0.002) {
        a->curtain_prog += (a->curtain_target - a->curtain_prog) * 0.22;
        if (fabs(a->curtain_target - a->curtain_prog) <= 0.004)
            a->curtain_prog = a->curtain_target;
        draw = true;
    } else if (a->curtain_prog < 0.99 && !a->unlocking) {
        draw = true;
    }

    if (!a->unlocking) {
        if (a->curtain_prog > 0.16) {
            if (!gtk_widget_get_visible(a->auth_box)) gtk_widget_show(a->auth_box);
            gtk_widget_set_opacity(a->auth_box, fmin(1.0, (a->curtain_prog - 0.16) / 0.68));
            if (a->btn_back) gtk_widget_show(a->btn_back);
            if (a->curtain_target > 0.5 && a->curtain_prog >= 0.90 && !a->entry_ready && !a->auth_busy) {
                a->entry_ready = true;
                gtk_widget_set_sensitive(a->pass_entry, TRUE);
                gtk_widget_set_can_focus(a->pass_entry, TRUE);
                gtk_widget_grab_focus(a->pass_entry);
                update_caps(a);
            }
        } else {
            if (gtk_widget_get_visible(a->auth_box)) gtk_widget_hide(a->auth_box);
            if (a->btn_back) gtk_widget_hide(a->btn_back);
            if (a->entry_ready) {
                a->entry_ready = false;
                gtk_widget_set_can_focus(a->pass_entry, FALSE);
                gtk_widget_set_sensitive(a->pass_entry, FALSE);
                gtk_window_set_focus(GTK_WINDOW(a->win), NULL);
            }
        }
    }
    if (a->shake_phase > 0.0) {
        a->shake_phase -= 0.055;
        int off = (a->shake_phase > 0.0)
            ? (int)(sin(a->shake_phase * 5.0 * M_PI) * 14.0 * a->shake_phase) : 0;
        if (a->shake_phase < 0.0) a->shake_phase = 0.0;
        gtk_widget_set_margin_start(a->pass_row, off > 0 ? off : 0);
        gtk_widget_set_margin_end(a->pass_row,   off < 0 ? -off : 0);
    }
    if (a->unlocking) {
        a->unlock_fade += 0.075;
        double op = fmax(0.0, 1.0 - a->unlock_fade * 1.4);
        gtk_widget_set_opacity(a->auth_box, op);
        gtk_widget_set_opacity(a->bottom_bar, op);
        draw = true;
        if (a->unlock_fade >= 1.0) {
            a->unlock_fade = 1.0;
            start_session(a);
            return G_SOURCE_REMOVE;
        }
    }
    if (draw) gtk_widget_queue_draw(a->bg_canvas);
    return G_SOURCE_CONTINUE;
}

static gboolean on_status_tick(gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    hg_poll_system_status(a);
    if (a->ic_net) {
        gtk_widget_set_tooltip_text(a->ic_net, a->net_iface);
        gtk_widget_queue_draw(a->ic_net);
    }
    if (a->box_bat && a->lbl_bat) {
        if (a->has_battery) {
            char b[16]; snprintf(b, sizeof(b), "%d%%", a->bat_pct);
            gtk_label_set_text(GTK_LABEL(a->lbl_bat), b);
            gtk_widget_show(a->box_bat); gtk_widget_queue_draw(a->box_bat);
        } else {
            gtk_widget_hide(a->box_bat);
        }
    }
    update_caps(a);
    if (!a->unlocking && !a->auth_busy && !a->osk_visible && a->curtain_target > 0.5) {
        const char *t = gtk_entry_get_text(GTK_ENTRY(a->pass_entry));
        if ((!t || !t[0]) && time(NULL) - a->last_activity >= 35) close_signin(a);
    }
    return G_SOURCE_CONTINUE;
}

static void open_signin(GreeterApp *a) {
    a->curtain_target = 1.0; a->last_activity = time(NULL);
    gtk_widget_show(a->auth_box);
    update_caps(a);
}

static void close_signin(GreeterApp *a) {
    if (a->auth_busy || a->unlocking) return;
    a->curtain_target = 0.0;
    a->entry_ready = false;
    gtk_widget_set_can_focus(a->pass_entry, FALSE);
    gtk_widget_set_sensitive(a->pass_entry, FALSE);
    gtk_window_set_focus(GTK_WINDOW(a->win), NULL);
    gtk_entry_set_text(GTK_ENTRY(a->pass_entry), "");
    gtk_label_set_text(GTK_LABEL(a->lbl_error), "");
    gtk_style_context_remove_class(gtk_widget_get_style_context(a->pass_row), "hg-pass-err");
    if (a->osk_visible) { a->osk_visible = false; gtk_widget_hide(a->osk_box); }
}

static gboolean on_press(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w; GreeterApp *a = (GreeterApp *)d;
    if (a->unlocking || ev->button != 1) return FALSE;
    a->last_activity = time(NULL);
    if (a->curtain_prog < 0.85) {
        a->dragging = true;
        a->drag_start_y = ev->y;
        a->drag_start_prog = a->curtain_prog;
        return TRUE;
    }
    gtk_window_set_focus(GTK_WINDOW(a->win), NULL);
    return TRUE;
}
static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer d) {
    (void)w; GreeterApp *a = (GreeterApp *)d;
    if (a->unlocking) return FALSE;
    a->last_activity = time(NULL);
    if (a->curtain_target < 0.5 &&
        (ev->direction == GDK_SCROLL_UP || ev->direction == GDK_SCROLL_SMOOTH)) {
        open_signin(a); return TRUE;
    }
    return FALSE;
}

static gboolean on_motion(GtkWidget *w, GdkEventMotion *ev, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    if (!a->dragging) return FALSE;
    double span = fmax(180.0, gtk_widget_get_allocated_height(w) * 0.36);
    double np = a->drag_start_prog + (a->drag_start_y - ev->y) / span;
    a->curtain_prog = np < 0.0 ? 0.0 : (np > 1.0 ? 1.0 : np);
    gtk_widget_queue_draw(a->bg_canvas);
    return TRUE;
}

static gboolean on_release(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w; GreeterApp *a = (GreeterApp *)d;
    if (!a->dragging) return FALSE;
    a->dragging = false;
    if (fabs(a->drag_start_y - ev->y) < 8.0 || a->curtain_prog >= 0.22) open_signin(a);
    else close_signin(a);
    return TRUE;
}

static void update_caps(GreeterApp *a) {
    if (!a->lbl_caps) return;
    GdkKeymap *km = gdk_keymap_get_for_display(gdk_display_get_default());
    if (km && gdk_keymap_get_caps_lock_state(km)) gtk_widget_show(a->lbl_caps);
    else gtk_widget_hide(a->lbl_caps);
}
static gboolean on_caps_once(gpointer d) { update_caps((GreeterApp *)d); return G_SOURCE_REMOVE; }

static gboolean on_key(GtkWidget *w, GdkEventKey *ev, gpointer d) {
    (void)w; GreeterApp *a = (GreeterApp *)d;
    a->last_activity = time(NULL);
    if (!g_preview) {
        if ((ev->state & GDK_MOD1_MASK) &&
            (ev->keyval == GDK_KEY_F4 || ev->keyval == GDK_KEY_Tab)) return TRUE;
        if (ev->keyval == GDK_KEY_Super_L || ev->keyval == GDK_KEY_Super_R) return TRUE;
    } else if ((ev->state & GDK_CONTROL_MASK) &&
               (ev->keyval == GDK_KEY_q || ev->keyval == GDK_KEY_Q)) {
        gtk_main_quit(); return TRUE;
    }
    if (ev->keyval == GDK_KEY_Caps_Lock) { g_timeout_add(40, on_caps_once, a); return FALSE; }
    if (ev->keyval == GDK_KEY_Escape) {
        if (a->curtain_target > 0.5) { close_signin(a); return TRUE; }
        if (g_preview) { gtk_main_quit(); return TRUE; }
        return TRUE;
    }
    if (a->curtain_target < 0.5 || !a->entry_ready) {
        if (a->curtain_target < 0.5) open_signin(a);
        return TRUE;
    }
    return FALSE;
}

static void fail_pw(GreeterApp *a, const char *msg) {
    a->auth_busy = false; g_has_pend = false; memset(g_pend_pw, 0, sizeof(g_pend_pw));
    gtk_spinner_stop(GTK_SPINNER(a->spinner));
    gtk_widget_hide(a->spinner); gtk_widget_show(a->btn_submit);
    gtk_widget_set_sensitive(a->pass_entry, TRUE);
    gtk_entry_set_text(GTK_ENTRY(a->pass_entry), "");
    gtk_widget_grab_focus(a->pass_entry);
    gtk_label_set_text(GTK_LABEL(a->lbl_error), msg ? msg : "Incorrect password. Try again.");
    hg_add_cls(a->pass_row, "hg-pass-err");
    a->shake_phase = 1.0;
    if (!g_preview && !g_lock_mode && a->greeter && a->user_cnt > 0)
        lightdm_greeter_authenticate(a->greeter, a->users[a->cur_user].username, NULL);
}

static void on_ldm_prompt(LightDMGreeter *g, const char *t, LightDMPromptType tp, gpointer d) {
    (void)t; (void)tp; GreeterApp *a = (GreeterApp *)d;
    a->waiting_prompt = true;
    if (g_has_pend) {
        g_has_pend = false; a->waiting_prompt = false;
        lightdm_greeter_respond(g, g_pend_pw, NULL);
        memset(g_pend_pw, 0, sizeof(g_pend_pw));
    }
}

static void on_ldm_msg(LightDMGreeter *g, const char *t, LightDMMessageType tp, gpointer d) {
    (void)g; (void)tp;
    if (t && t[0]) gtk_label_set_text(GTK_LABEL(((GreeterApp *)d)->lbl_error), t);
}

static void on_ldm_done(LightDMGreeter *g, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    if (lightdm_greeter_get_is_authenticated(g)) {
        gtk_spinner_stop(GTK_SPINNER(a->spinner)); gtk_widget_hide(a->spinner);
        gtk_label_set_text(GTK_LABEL(a->lbl_error), "");
        if (a->osk_visible) { a->osk_visible = false; gtk_widget_hide(a->osk_box); }
        a->unlocking = true; a->unlock_fade = 0.0;
    } else {
        fail_pw(a, "Incorrect password. Please try again.");
    }
}

static gboolean prev_auth_cb(gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    if (!strcmp(g_pend_pw, "hikmah") || !strcmp(g_pend_pw, "1234")) {
        memset(g_pend_pw, 0, sizeof(g_pend_pw));
        gtk_spinner_stop(GTK_SPINNER(a->spinner)); gtk_widget_hide(a->spinner);
        a->unlocking = true; a->unlock_fade = 0.0;
    } else {
        fail_pw(a, "Preview: type 'hikmah' or '1234' to unlock");
    }
    return G_SOURCE_REMOVE;
}

void hg_submit_password(GreeterApp *a) {
    if (a->auth_busy || a->unlocking) return;
    const char *pw = gtk_entry_get_text(GTK_ENTRY(a->pass_entry));
    if (!pw || !pw[0]) { a->shake_phase = 0.7; return; }
    a->auth_busy = true; a->last_activity = time(NULL);
    gtk_style_context_remove_class(gtk_widget_get_style_context(a->pass_row), "hg-pass-err");
    gtk_label_set_text(GTK_LABEL(a->lbl_error), "");
    gtk_widget_set_sensitive(a->pass_entry, FALSE); gtk_widget_hide(a->btn_submit);
    gtk_widget_show(a->spinner); gtk_spinner_start(GTK_SPINNER(a->spinner));
    if (g_lock_mode) {
        PamJob *j = calloc(1, sizeof(PamJob));
        if (!j) { fail_pw(a, "Memory error"); return; }
        j->app = a;
        snprintf(j->user, sizeof(j->user), "%s", a->user_cnt > 0 ? a->users[a->cur_user].username : "root");
        snprintf(j->pass, sizeof(j->pass), "%s", pw);
        pthread_t th;
        if (pthread_create(&th, NULL, pam_thread_fn, j) == 0) pthread_detach(th);
        else { free(j); fail_pw(a, "Auth error"); }
        return;
    }
    snprintf(g_pend_pw, sizeof(g_pend_pw), "%s", pw);
    if (g_preview) { g_timeout_add(360, prev_auth_cb, a); return; }
    if (a->waiting_prompt) {
        a->waiting_prompt = false;
        lightdm_greeter_respond(a->greeter, g_pend_pw, NULL);
        memset(g_pend_pw, 0, sizeof(g_pend_pw));
    } else {
        g_has_pend = true;
        if (a->user_cnt > 0)
            lightdm_greeter_authenticate(a->greeter, a->users[a->cur_user].username, NULL);
    }
}

static void on_act(GtkEntry *e, gpointer d) { (void)e; hg_submit_password((GreeterApp *)d); }
static void on_go(GtkButton *b, gpointer d) { (void)b; hg_submit_password((GreeterApp *)d); }
static void on_bk(GtkButton *b, gpointer d) { (void)b; close_signin((GreeterApp *)d); }

static void on_eye(GtkButton *b, gpointer d) {
    (void)b; GreeterApp *a = (GreeterApp *)d;
    a->pass_visible = !a->pass_visible;
    gtk_entry_set_visibility(GTK_ENTRY(a->pass_entry), a->pass_visible);
    gtk_widget_grab_focus(a->pass_entry);
}

static void on_osk_btn(GtkButton *b, gpointer d) {
    (void)b; GreeterApp *a = (GreeterApp *)d;
    a->last_activity = time(NULL);
    if (a->curtain_target < 0.5) open_signin(a);
    a->osk_visible = !a->osk_visible;
    if (a->osk_visible) gtk_widget_show_all(a->osk_box); else gtk_widget_hide(a->osk_box);
    gtk_widget_grab_focus(a->pass_entry);
}

static void on_pwr_act(GtkButton *b, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    const char *ac = (const char *)g_object_get_data(G_OBJECT(b), "pa");
    gtk_popover_popdown(GTK_POPOVER(a->power_pop));
    if (g_preview) {
        char m[96]; snprintf(m, sizeof(m), "Preview: '%s' action verified", ac ? ac : "");
        gtk_label_set_text(GTK_LABEL(a->lbl_error), m); open_signin(a); return;
    }
    if (!ac) return;
    if (g_lock_mode) {
        if (!strcmp(ac, "sleep")) (void)system("systemctl suspend >/dev/null 2>&1 &");
        else if (!strcmp(ac, "restart")) (void)system("systemctl reboot >/dev/null 2>&1 &");
        else if (!strcmp(ac, "shutdown")) (void)system("systemctl poweroff >/dev/null 2>&1 &");
        return;
    }
    if (!strcmp(ac, "sleep")) lightdm_suspend(NULL);
    else if (!strcmp(ac, "restart")) lightdm_restart(NULL);
    else if (!strcmp(ac, "shutdown")) lightdm_shutdown(NULL);
}

static void show_pop(GtkButton *b, gpointer p) {
    (void)b;
    gtk_widget_show_all(GTK_WIDGET(p));
    gtk_popover_popup(GTK_POPOVER(p));
}

static void on_upick(GtkButton *b, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "ui"));
    if (a->user_pop) gtk_widget_hide(a->user_pop);
    if (idx < 0 || idx >= a->user_cnt) return;
    if (g_lock_mode && idx != 0) {
        char cmd[192];
        snprintf(cmd, sizeof(cmd), "dm-tool switch-to-user '%s' >/dev/null 2>&1 &", a->users[idx].username);
        release_lock_grab();
        (void)system(cmd);
        gtk_main_quit();
        return;
    }
    select_user(a, idx);
    open_signin(a);
}

static void on_toggle_user_menu(GtkButton *b, gpointer d) {
    (void)b;
    GreeterApp *a = (GreeterApp *)d;
    a->last_activity = time(NULL);
    if (!a->user_pop) return;
    if (gtk_widget_get_visible(a->user_pop)) gtk_widget_hide(a->user_pop);
    else gtk_widget_show_all(a->user_pop);
}


static void select_user(GreeterApp *a, int idx) {
    if (idx < 0 || idx >= a->user_cnt) return;
    a->cur_user = idx;
    const HgUserInfo *u = &a->users[idx];
    gtk_label_set_text(GTK_LABEL(a->lbl_user_name), u->display_name);
    char sub[96]; snprintf(sub, sizeof(sub), "@%s  •  Hikmah OS 2.0", u->username);
    gtk_label_set_text(GTK_LABEL(a->lbl_user_sub), sub);
    if (a->lbl_users_btn && a->user_cnt <= 1) gtk_label_set_text(GTK_LABEL(a->lbl_users_btn), u->username);
    if (a->avatar_surf) { cairo_surface_destroy(a->avatar_surf); a->avatar_surf = NULL; }
    a->avatar_surf = hg_load_avatar_surface(u->image_path, 120);
    gtk_widget_show(a->avatar_da);
    gtk_widget_queue_draw(a->avatar_da);
    for (int s = 0; u->session_key[0] && s < a->sess_cnt; s++) {
        if (!strcmp(a->sessions[s].key, u->session_key)) {
            a->cur_sess = s;
            if (a->lbl_sess_btn) gtk_label_set_text(GTK_LABEL(a->lbl_sess_btn), a->sessions[s].name);
            break;
        }
    }
    gtk_entry_set_text(GTK_ENTRY(a->pass_entry), "");
    gtk_label_set_text(GTK_LABEL(a->lbl_error), "");
    a->waiting_prompt = false; g_has_pend = false;
    if (!g_preview && !g_lock_mode && a->greeter) {
        lightdm_greeter_cancel_authentication(a->greeter, NULL);
        lightdm_greeter_authenticate(a->greeter, u->username, NULL);
    }
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--preview")) g_preview = true;
        else if (!strcmp(argv[i], "--lock")) g_lock_mode = true;
    }
    setenv("XCURSOR_SIZE", "24", 0);
    if (!g_preview && !g_lock_mode) (void)system("xsetroot -cursor_name left_ptr >/dev/null 2>&1 || true");
    gtk_init(&argc, &argv);
    static GreeterApp app;
    memset(&app, 0, sizeof(app));
    app.last_activity = time(NULL);

    if (!g_preview && !g_lock_mode) {
        app.greeter = lightdm_greeter_new();
        g_signal_connect(app.greeter, "show-prompt", G_CALLBACK(on_ldm_prompt), &app);
        g_signal_connect(app.greeter, "show-message", G_CALLBACK(on_ldm_msg), &app);
        g_signal_connect(app.greeter, "authentication-complete", G_CALLBACK(on_ldm_done), &app);
        if (!lightdm_greeter_connect_to_daemon_sync(app.greeter, NULL)) {
            fprintf(stderr, "hikmah-greeter: run via LightDM or use --preview\n");
            return 1;
        }
    }
    hg_load_users_and_sessions(&app, g_preview || g_lock_mode);
    hg_poll_system_status(&app);
    apply_css(&app);

    app.win = gtk_window_new(g_lock_mode ? GTK_WINDOW_POPUP : GTK_WINDOW_TOPLEVEL);
    hg_add_cls(app.win, "hg-win");
    gtk_window_set_title(GTK_WINDOW(app.win),
        g_preview ? "Hikmah Lock Screen Preview (ESC / Ctrl+Q)" : "Hikmah Greeter");
    if (g_preview) {
        gtk_window_set_default_size(GTK_WINDOW(app.win), 1180, 680);
        gtk_window_set_position(GTK_WINDOW(app.win), GTK_WIN_POS_CENTER);
    } else {
        GdkDisplay *dp = gdk_display_get_default();
        GdkMonitor *mn = dp ? (gdk_display_get_primary_monitor(dp)
                               ?: gdk_display_get_monitor(dp, 0)) : NULL;
        GdkRectangle g = { 0, 0, 1280, 720 };
        if (mn) gdk_monitor_get_geometry(mn, &g);
        gtk_window_set_decorated(GTK_WINDOW(app.win), FALSE);
        gtk_window_move(GTK_WINDOW(app.win), g.x, g.y);
        gtk_window_set_default_size(GTK_WINDOW(app.win), g.width, g.height);
        gtk_window_set_keep_above(GTK_WINDOW(app.win), TRUE);
        if (!g_lock_mode) gtk_window_fullscreen(GTK_WINDOW(app.win));
    }
    g_signal_connect(app.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(app.win, "realize", G_CALLBACK(apply_visible_cursor), NULL);
    g_signal_connect(app.win, "map-event", G_CALLBACK(on_win_mapped), &app);
    g_signal_connect(app.win, "key-press-event", G_CALLBACK(on_key), &app);

    app.overlay = gtk_overlay_new();
    app.bg_canvas = gtk_drawing_area_new();
    gtk_widget_add_events(app.bg_canvas,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(app.bg_canvas, "draw", G_CALLBACK(on_bg_draw), &app);
    g_signal_connect(app.bg_canvas, "button-press-event", G_CALLBACK(on_press), &app);
    g_signal_connect(app.bg_canvas, "motion-notify-event", G_CALLBACK(on_motion), &app);
    g_signal_connect(app.bg_canvas, "button-release-event", G_CALLBACK(on_release), &app);
    g_signal_connect(app.bg_canvas, "scroll-event", G_CALLBACK(on_scroll), &app);
    g_signal_connect(app.bg_canvas, "realize", G_CALLBACK(apply_visible_cursor), NULL);
    gtk_container_add(GTK_CONTAINER(app.overlay), app.bg_canvas);

    /* Center Sign-In Card */
    app.auth_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_halign(app.auth_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(app.auth_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_bottom(app.auth_box, 54);
    app.avatar_da = gtk_drawing_area_new();
    gtk_widget_set_size_request(app.avatar_da, 148, 148);
    gtk_widget_set_halign(app.avatar_da, GTK_ALIGN_CENTER);
    g_signal_connect(app.avatar_da, "draw", G_CALLBACK(on_avatar_draw), &app);

    app.lbl_user_name = gtk_label_new("User"); hg_add_cls(app.lbl_user_name, "hg-uname");
    app.lbl_user_sub  = gtk_label_new("Hikmah OS 2.0"); hg_add_cls(app.lbl_user_sub, "hg-usub");

    app.pass_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(app.pass_row, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(app.pass_row, 8);
    hg_add_cls(app.pass_row, "hg-pass-box");

    app.pass_entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(app.pass_entry), FALSE);
    gtk_entry_set_invisible_char(GTK_ENTRY(app.pass_entry), 0x2022);
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.pass_entry), "Password / PIN");
    hg_add_cls(app.pass_entry, "hg-entry");
    g_signal_connect(app.pass_entry, "activate", G_CALLBACK(on_act), &app);

    app.btn_eye = gtk_button_new();
    gtk_widget_set_can_focus(app.btn_eye, FALSE); hg_add_cls(app.btn_eye, "hg-in");
    gtk_container_add(GTK_CONTAINER(app.btn_eye), hg_make_icon_widget(HG_IC_EYE, 16, &app));
    g_signal_connect(app.btn_eye, "clicked", G_CALLBACK(on_eye), &app);

    app.btn_submit = gtk_button_new();
    gtk_widget_set_can_focus(app.btn_submit, FALSE); hg_add_cls(app.btn_submit, "hg-go");
    gtk_container_add(GTK_CONTAINER(app.btn_submit), hg_make_icon_widget(HG_IC_ARROW, 16, &app));
    g_signal_connect(app.btn_submit, "clicked", G_CALLBACK(on_go), &app);

    app.spinner = gtk_spinner_new(); gtk_widget_set_size_request(app.spinner, 26, 26);
    gtk_box_pack_start(GTK_BOX(app.pass_row), app.pass_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(app.pass_row), app.btn_eye, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.pass_row), app.btn_submit, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.pass_row), app.spinner, FALSE, FALSE, 4);

    app.lbl_caps = gtk_label_new("CAPS LOCK IS ON");
    gtk_widget_set_halign(app.lbl_caps, GTK_ALIGN_CENTER); hg_add_cls(app.lbl_caps, "hg-caps");
    app.lbl_error = gtk_label_new("");
    gtk_widget_set_halign(app.lbl_error, GTK_ALIGN_CENTER); hg_add_cls(app.lbl_error, "hg-err");

    gtk_box_pack_start(GTK_BOX(app.auth_box), app.avatar_da, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.auth_box), app.lbl_user_name, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.auth_box), app.lbl_user_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.auth_box), app.pass_row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.auth_box), app.lbl_caps, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.auth_box), app.lbl_error, FALSE, FALSE, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.auth_box);

    app.osk_box = hg_build_osk(&app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.osk_box);

    /* Bottom Utility Bar */
    app.bottom_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_valign(app.bottom_bar, GTK_ALIGN_END);
    gtk_widget_set_hexpand(app.bottom_bar, TRUE);
    hg_add_cls(app.bottom_bar, "hg-bar");

    app.btn_back = hg_make_bar_icon_btn(HG_IC_BACK, 16, "Back to Lock Screen (Esc)", &app);
    g_signal_connect(app.btn_back, "clicked", G_CALLBACK(on_bk), &app);
    gtk_box_pack_start(GTK_BOX(app.bottom_bar), app.btn_back, FALSE, FALSE, 0);

    /* Bottom-Left User Button: Single user -> username | Multi-user -> "Users  >" + Right-Side Popup */
    if (app.user_cnt == 1) {
        GtkWidget *upill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
        hg_add_cls(upill, "hg-stat");
        app.lbl_users_btn = gtk_label_new(app.users[0].username);
        gtk_box_pack_start(GTK_BOX(upill), hg_make_icon_widget(HG_IC_USER, 16, &app), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(upill), app.lbl_users_btn, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(app.bottom_bar), upill, FALSE, FALSE, 0);
    } else if (app.user_cnt > 1) {
        app.btn_users = gtk_button_new();
        gtk_widget_set_can_focus(app.btn_users, FALSE);
        hg_add_cls(app.btn_users, "hg-bbtn");
        GtkWidget *uh = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 7);
        app.lbl_users_btn = gtk_label_new("Users  >");
        gtk_box_pack_start(GTK_BOX(uh), hg_make_icon_widget(HG_IC_USER, 16, &app), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(uh), app.lbl_users_btn, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(app.btn_users), uh);
        gtk_box_pack_start(GTK_BOX(app.bottom_bar), app.btn_users, FALSE, FALSE, 0);

        app.user_pop = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        gtk_widget_set_halign(app.user_pop, GTK_ALIGN_START);
        gtk_widget_set_valign(app.user_pop, GTK_ALIGN_END);
        gtk_widget_set_margin_start(app.user_pop, 156);
        gtk_widget_set_margin_bottom(app.user_pop, 14);
        hg_add_cls(app.user_pop, "hg-menu-card");
        for (int i = 0; i < app.user_cnt; i++) {
            char ulbl[128];
            snprintf(ulbl, sizeof(ulbl), "%s (@%s)", app.users[i].display_name, app.users[i].username);
            GtkWidget *ui = hg_make_pop_item(HG_IC_USER, ulbl, false, &app);
            g_object_set_data(G_OBJECT(ui), "ui", GINT_TO_POINTER(i));
            g_signal_connect(ui, "clicked", G_CALLBACK(on_upick), &app);
            gtk_box_pack_start(GTK_BOX(app.user_pop), ui, FALSE, FALSE, 0);
        }
        gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.user_pop);
        g_signal_connect(app.btn_users, "clicked", G_CALLBACK(on_toggle_user_menu), &app);
    }

    /* Session switcher removed */

    app.btn_power = hg_make_bar_icon_btn(HG_IC_POWER, 17, "Power (Sleep / Restart / Shut Down)", &app);
    app.power_pop = gtk_popover_new(app.btn_power); hg_add_cls(app.power_pop, "hg-pop");
    GtkWidget *pv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    const char *pnames[3] = { "Sleep", "Restart", "Shut Down" };
    const char *pacts[3]  = { "sleep", "restart", "shutdown" };
    const HgIconKind pics[3] = { HG_IC_SLEEP, HG_IC_RESTART, HG_IC_POWER };
    for (int i = 0; i < 3; i++) {
        GtkWidget *pi = hg_make_pop_item(pics[i], pnames[i], i == 2, &app);
        g_object_set_data(G_OBJECT(pi), "pa", (gpointer)pacts[i]);
        g_signal_connect(pi, "clicked", G_CALLBACK(on_pwr_act), &app);
        gtk_box_pack_start(GTK_BOX(pv), pi, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(app.power_pop), pv);
    g_signal_connect(app.btn_power, "clicked", G_CALLBACK(show_pop), app.power_pop);

    app.btn_osk = hg_make_bar_icon_btn(HG_IC_KEYBOARD, 18, "On-Screen Keyboard", &app);
    g_signal_connect(app.btn_osk, "clicked", G_CALLBACK(on_osk_btn), &app);

    app.box_bat = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6); hg_add_cls(app.box_bat, "hg-stat");
    app.lbl_bat = gtk_label_new("100%");
    gtk_box_pack_start(GTK_BOX(app.box_bat), hg_make_icon_widget(HG_IC_BATTERY, 18, &app), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.box_bat), app.lbl_bat, FALSE, FALSE, 0);

    GtkWidget *npill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); hg_add_cls(npill, "hg-stat");
    app.ic_net = hg_make_icon_widget(HG_IC_WIFI, 17, &app);
    gtk_widget_set_tooltip_text(app.ic_net, app.net_iface);
    gtk_box_pack_start(GTK_BOX(npill), app.ic_net, FALSE, FALSE, 0);

    gtk_box_pack_end(GTK_BOX(app.bottom_bar), app.btn_power, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.bottom_bar), app.btn_osk,   FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.bottom_bar), app.box_bat,   FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.bottom_bar), npill,         FALSE, FALSE, 0);

    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.bottom_bar);
    gtk_container_add(GTK_CONTAINER(app.win), app.overlay);

    gtk_widget_show_all(app.win);
    gtk_widget_hide(app.auth_box);
    if (app.user_pop) gtk_widget_hide(app.user_pop); gtk_widget_hide(app.osk_box); gtk_widget_hide(app.spinner);
    gtk_widget_hide(app.lbl_caps); gtk_widget_hide(app.btn_back);
    gtk_widget_set_can_focus(app.pass_entry, FALSE);
    gtk_widget_set_sensitive(app.pass_entry, FALSE);
    gtk_window_set_focus(GTK_WINDOW(app.win), NULL);
    apply_visible_cursor(app.win, NULL);
    if (!app.has_battery) gtk_widget_hide(app.box_bat);
    if (app.user_cnt > 0) select_user(&app, 0);
    on_status_tick(&app);

    g_timeout_add(16, on_anim_tick, &app);
    g_timeout_add(2500, on_status_tick, &app);
    gtk_main();
    release_lock_grab();
    return 0;
}
