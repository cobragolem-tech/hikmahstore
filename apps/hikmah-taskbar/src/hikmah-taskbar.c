/*
 * Hikmah Docklike Taskbar — Phase 4 Fix 2:
 *   - Global X11 Super (Windows) key grab to toggle Start Menu from anywhere
 *   - REAL Live Window Thumbnails: walks XQueryTree to xfwm4 top-level composited
 *     frame -> XCompositeNameWindowPixmap -> XGetImage -> direct 24-bit RGB Pixbuf
 *     (zero blank/white Cairo alpha bugs; automatic fallback to direct client_xid!)
 *   - Zero hover-vanish & 100% reliable preview clicks:
 *       * Disables overlapping GTK tooltips on running dock buttons
 *       * Ignores GDK_NOTIFY_INFERIOR + checks live pointer bounds before hiding
 *       * Flush positioning above taskbar + crisp symmetric margins
 *       * Direct button-press-event activation with real X11 event timestamp
 */

#include "hikmah-taskbar.h"

static void hide_preview_popup(HikmahShell *sh);
static void hide_calendar_flyout(HikmahShell *sh);
static void hide_overflow_popup(HikmahShell *sh);
static void hide_tray_popup(HikmahShell *sh);
static void xtray_add_client(HikmahShell *sh, Window icon_win);
static void xtray_relayout(HikmahShell *sh);
static void update_notif_badge(HikmahShell *sh);
static void toast_push(HikmahShell *sh, guint32 nid, const char *app_name, const char *app_icon, const char *summary, const char *body, const char *time_str, gint32 timeout_ms);
static void toast_hide_all(HikmahShell *sh);
static void on_clock_clicked(GtkWidget *btn, gpointer data);
static void populate_overflow_popup(HikmahShell *sh);
static void rebuild_notif_list_ui(HikmahShell *sh);
static void hikmah_rebuild_dock_now(HikmahShell *sh);

/* ==================== HELPERS ==================== */
int hikmah_effective_bar_h(HikmahShell *sh) {
    if (sh->actual_bar_h >= 24 && sh->actual_bar_h <= 96) return sh->actual_bar_h;
    if (sh->bar_win) {
        int ah = gtk_widget_get_allocated_height(sh->bar_win);
        if (ah >= 24 && ah <= 96) return ah;
    }
    return sh->bar_h > 0 ? sh->bar_h : 40;
}

static gboolean destroy_widget_deferred_cb(gpointer data) {
    GtkWidget *w = GTK_WIDGET(data);
    if (w) gtk_widget_destroy(w);
    return G_SOURCE_REMOVE;
}

void hikmah_destroy_menu_deferred(GtkWidget *menu) {
    if (!menu) return;
    g_timeout_add(120, destroy_widget_deferred_cb, menu);
}

static void on_generic_menu_deactivate(GtkWidget *menu, gpointer data) {
    (void)data;
    hikmah_destroy_menu_deferred(menu);
}

void hikmah_ensure_config_dir(HikmahShell *sh) {
    char dir1[600], dir2[640];
    snprintf(dir1, sizeof(dir1), "%s/.config", sh->home_dir);
    snprintf(dir2, sizeof(dir2), "%s/.config/hikmah", sh->home_dir);
    mkdir(dir1, 0700);
    mkdir(dir2, 0700);
}


void hikmah_run_cmd_capture(const char *cmd, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = 0;
    FILE *fp = popen(cmd, "r");
    if (!fp) return;
    size_t n = fread(out, 1, out_sz - 1, fp);
    out[n] = 0;
    pclose(fp);
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) {
        out[--n] = 0;
    }
}

void hikmah_sync_dnd_ui(HikmahShell *sh) {
    if (sh->dnd_switch) {
        sh->cc_updating_ui = true;
        gtk_switch_set_active(GTK_SWITCH(sh->dnd_switch), sh->dnd_enabled ? TRUE : FALSE);
        sh->cc_updating_ui = false;
    }
    if (sh->dnd_enabled) toast_hide_all(sh);
    update_notif_badge(sh);
}

static void str_tolower_copy(char *dst, size_t n, const char *src) {
    if (!src) { dst[0] = 0; return; }
    size_t i = 0;
    for (; i + 1 < n && src[i]; i++) dst[i] = (char)tolower((unsigned char)src[i]);
    dst[i] = 0;
}

static void load_config(HikmahShell *sh) {
    sh->dark_theme = true;
    snprintf(sh->accent_color, sizeof(sh->accent_color), "#3b82f6");
    sh->use_custom_color = false;
    snprintf(sh->custom_color, sizeof(sh->custom_color), "#161b22");
    sh->locked = false;
    sh->enable_hover_peek = true;
    sh->dnd_enabled = false;
    sh->power_mode = 1;
    sh->eye_comfort_on = false;
    sh->airplane_on = false;
    sh->location_on = false;
    snprintf(sh->hotspot_ssid, sizeof(sh->hotspot_ssid), "Hikmah-Hotspot");
    snprintf(sh->hotspot_pass, sizeof(sh->hotspot_pass), "hikmah1234");
    snprintf(sh->hotspot_sec,  sizeof(sh->hotspot_sec),  "WPA2-PSK");

    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", sh->home_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "THEME=", 6) == 0) {
            sh->dark_theme = (strcasecmp(line + 6, "light") != 0);
        } else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#') {
            snprintf(sh->accent_color, sizeof(sh->accent_color), "%.15s", line + 13);
        } else if (strncmp(line, "USE_CUSTOM_COLOR=", 17) == 0) {
            sh->use_custom_color = (atoi(line + 17) != 0);
        } else if (strncmp(line, "CUSTOM_COLOR=", 13) == 0 && line[13] == '#') {
            snprintf(sh->custom_color, sizeof(sh->custom_color), "%.15s", line + 13);
        } else if (strncmp(line, "LOCKED=", 7) == 0) {
            sh->locked = (atoi(line + 7) != 0);
        } else if (strncmp(line, "HOVER_PEEK=", 11) == 0) {
            sh->enable_hover_peek = (atoi(line + 11) != 0);
        } else if (strncmp(line, "DND=", 4) == 0) {
            sh->dnd_enabled = (atoi(line + 4) != 0);
        } else if (strncmp(line, "POWER_MODE=", 11) == 0) {
            sh->power_mode = atoi(line + 11);
        } else if (strncmp(line, "EYE_COMFORT=", 12) == 0) {
            sh->eye_comfort_on = (atoi(line + 12) != 0);
        } else if (strncmp(line, "AIRPLANE=", 9) == 0) {
            sh->airplane_on = (atoi(line + 9) != 0);
        } else if (strncmp(line, "LOCATION=", 9) == 0) {
            sh->location_on = (atoi(line + 9) != 0);
        } else if (strncmp(line, "HOTSPOT_SSID=", 13) == 0 && line[13]) {
            snprintf(sh->hotspot_ssid, sizeof(sh->hotspot_ssid), "%.63s", line + 13);
        } else if (strncmp(line, "HOTSPOT_PASS=", 13) == 0 && line[13]) {
            snprintf(sh->hotspot_pass, sizeof(sh->hotspot_pass), "%.63s", line + 13);
        } else if (strncmp(line, "HOTSPOT_SEC=", 12) == 0 && line[12]) {
            snprintf(sh->hotspot_sec, sizeof(sh->hotspot_sec), "%.31s", line + 12);
        }
    }
    fclose(f);
}

void hikmah_save_config(HikmahShell *sh) {
    hikmah_ensure_config_dir(sh);
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", sh->home_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "THEME=%s\n", sh->dark_theme ? "dark" : "light");
    fprintf(f, "ACCENT_COLOR=%s\n", sh->accent_color[0] ? sh->accent_color : "#3b82f6");
    fprintf(f, "USE_CUSTOM_COLOR=%d\n", sh->use_custom_color ? 1 : 0);
    fprintf(f, "CUSTOM_COLOR=%s\n", sh->custom_color);
    fprintf(f, "LOCKED=%d\n", sh->locked ? 1 : 0);
    fprintf(f, "HOVER_PEEK=%d\n", sh->enable_hover_peek ? 1 : 0);
    fprintf(f, "DND=%d\n", sh->dnd_enabled ? 1 : 0);
    fprintf(f, "POWER_MODE=%d\n", sh->power_mode);
    fprintf(f, "EYE_COMFORT=%d\n", sh->eye_comfort_on ? 1 : 0);
    fprintf(f, "AIRPLANE=%d\n", sh->airplane_on ? 1 : 0);
    fprintf(f, "LOCATION=%d\n", sh->location_on ? 1 : 0);
    fprintf(f, "HOTSPOT_SSID=%s\n", sh->hotspot_ssid);
    fprintf(f, "HOTSPOT_PASS=%s\n", sh->hotspot_pass);
    fprintf(f, "HOTSPOT_SEC=%s\n", sh->hotspot_sec);
    fclose(f);
}

static void save_pins(HikmahShell *sh) {
    hikmah_ensure_config_dir(sh);
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar-pins.conf", sh->home_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < sh->tb_pin_count; i++) {
        if (sh->tb_pins[i][0]) fprintf(f, "%s\n", sh->tb_pins[i]);
    }
    fclose(f);
}

static void load_pins(HikmahShell *sh) {
    sh->tb_pin_count = 0;
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar-pins.conf", sh->home_dir);
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(sh->tb_pins[sh->tb_pin_count++], 128, "thunar");
        if (access("/usr/bin/markaz", X_OK) == 0)
            snprintf(sh->tb_pins[sh->tb_pin_count++], 128, "markaz");
        else
            snprintf(sh->tb_pins[sh->tb_pin_count++], 128, "xfce4-terminal");
        save_pins(sh);
        return;
    }
    char line[160];
    while (fgets(line, sizeof(line), f) && sh->tb_pin_count < MAX_PINS) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] && line[0] != '#' && strcasecmp(line, "thunar-bulk-rename") != 0) {
            snprintf(sh->tb_pins[sh->tb_pin_count++], 128, "%.127s", line);
        }
    }
    fclose(f);
}

bool hikmah_is_taskbar_pinned(HikmahShell *sh, const char *key) {
    if (!key || !key[0]) return false;
    for (int i = 0; i < sh->tb_pin_count; i++) {
        if (strcasecmp(sh->tb_pins[i], key) == 0) return true;
    }
    return false;
}

void hikmah_toggle_taskbar_pin(HikmahShell *sh, const char *key) {
    if (!key || !key[0]) return;
    for (int i = 0; i < sh->tb_pin_count; i++) {
        if (strcasecmp(sh->tb_pins[i], key) == 0) {
            for (int j = i; j + 1 < sh->tb_pin_count; j++) strcpy(sh->tb_pins[j], sh->tb_pins[j + 1]);
            sh->tb_pin_count--;
            save_pins(sh);
            hikmah_schedule_rebuild_dock(sh);
            return;
        }
    }
    if (sh->tb_pin_count < MAX_PINS) {
        snprintf(sh->tb_pins[sh->tb_pin_count++], 128, "%.127s", key);
        save_pins(sh);
        hikmah_schedule_rebuild_dock(sh);
    }
}

void hikmah_spawn_detached(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[4] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

const char *hikmah_terminal_cmd(void) {
    if (access("/usr/bin/markaz", X_OK) == 0) return "/usr/bin/markaz";
    if (access("/usr/bin/xfce4-terminal", X_OK) == 0) return "/usr/bin/xfce4-terminal";
    return "/usr/bin/x-terminal-emulator";
}

void hikmah_open_folder(const char *path) {
    if (!path || !path[0]) return;
    gchar *q = g_shell_quote(path);
    const char *fm = (access("/usr/bin/thunar", X_OK) == 0) ? "/usr/bin/thunar" : "xdg-open";
    gchar *cmd = g_strdup_printf("%s %s", fm, q);
    hikmah_spawn_detached(cmd);
    g_free(cmd);
    g_free(q);
}

GtkWidget *hikmah_make_icon(const char *icon_name, int px) {
    if (icon_name && icon_name[0] == '/' && access(icon_name, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(icon_name, px, px, TRUE, NULL);
        if (pb) {
            GtkWidget *img = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            return img;
        }
    }
    if (icon_name && strcasecmp(icon_name, "markaz") == 0 && access(MARKAZ_ICON_PNG, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(MARKAZ_ICON_PNG, px, px, TRUE, NULL);
        if (pb) {
            GtkWidget *img = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            return img;
        }
    }
    const char *fallback = (icon_name && icon_name[0]) ? icon_name : "application-x-executable";
    GtkWidget *img = gtk_image_new_from_icon_name(fallback, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(img), px);
    return img;
}

/* ==================== GLOBAL SUPER (WINDOWS) KEY GRAB ==================== */
static GdkFilterReturn on_x11_root_event(GdkXEvent *xevent, GdkEvent *event, gpointer data) {
    (void)event;
    HikmahShell *sh = (HikmahShell *)data;
    XEvent *xev = (XEvent *)xevent;
    if (xev->type == KeyPress) {
        unsigned int kc = xev->xkey.keycode;
        if ((sh->super_l_kc && kc == sh->super_l_kc) ||
            (sh->super_r_kc && kc == sh->super_r_kc)) {
            hikmah_startmenu_toggle(sh);
            return GDK_FILTER_REMOVE;
        }
    } else if (xev->type == ClientMessage && sh->atom_tray_opcode &&
               xev->xclient.message_type == sh->atom_tray_opcode) {
        if (xev->xclient.data.l[1] == 0) {
            Window icon_win = (Window)xev->xclient.data.l[2];
            if (icon_win != 0) {
                xtray_add_client(sh, icon_win);
            }
            return GDK_FILTER_REMOVE;
        }
    }
    return GDK_FILTER_CONTINUE;
}

static void setup_global_super_key(HikmahShell *sh) {
    GdkDisplay *gdpy = gdk_display_get_default();
    Display *xdpy = gdpy ? gdk_x11_display_get_xdisplay(gdpy) : NULL;
    if (!xdpy) return;

    Window root = DefaultRootWindow(xdpy);
    sh->super_l_kc = XKeysymToKeycode(xdpy, XK_Super_L);
    sh->super_r_kc = XKeysymToKeycode(xdpy, XK_Super_R);

    unsigned int mods[4] = { 0, LockMask, Mod2Mask, LockMask | Mod2Mask };
    gdk_x11_display_error_trap_push(gdpy);
    for (int i = 0; i < 4; i++) {
        if (sh->super_l_kc) XGrabKey(xdpy, (int)sh->super_l_kc, mods[i], root, False, GrabModeAsync, GrabModeAsync);
        if (sh->super_r_kc) XGrabKey(xdpy, (int)sh->super_r_kc, mods[i], root, False, GrabModeAsync, GrabModeAsync);
    }
    XSync(xdpy, False);
    gdk_x11_display_error_trap_pop_ignored(gdpy);

    gdk_window_add_filter(NULL, on_x11_root_event, sh);
}

/* ==================== UNIFIED LIGHT/DARK + CUSTOM COLOR CSS ==================== */
static void blend_hex(const GdkRGBA *base, double tr, double tg, double tb, double amt, char *out, size_t sz) {
    double r = base->red   + (tr - base->red)   * amt;
    double g = base->green + (tg - base->green) * amt;
    double b = base->blue  + (tb - base->blue)  * amt;
    if (r < 0.0) r = 0.0;
    else if (r > 1.0) r = 1.0;
    if (g < 0.0) g = 0.0;
    else if (g > 1.0) g = 1.0;
    if (b < 0.0) b = 0.0;
    else if (b > 1.0) b = 1.0;
    snprintf(out, sz, "#%02x%02x%02x", (int)(r * 255.0 + 0.5), (int)(g * 255.0 + 0.5), (int)(b * 255.0 + 0.5));
}

static void update_settings_theme_buttons(HikmahShell *sh) {
    if (sh->set_dark_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(sh->set_dark_btn);
        if (sh->dark_theme) gtk_style_context_add_class(sc, "selected");
        else gtk_style_context_remove_class(sc, "selected");
    }
    if (sh->set_light_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(sh->set_light_btn);
        if (!sh->dark_theme) gtk_style_context_add_class(sc, "selected");
        else gtk_style_context_remove_class(sc, "selected");
    }
}

void hikmah_apply_theme_css(HikmahShell *sh) {
    bool dk = sh->dark_theme;

    GtkSettings *gs = gtk_settings_get_default();
    if (gs) {
        g_object_set(G_OBJECT(gs),
            "gtk-theme-name", dk ? "Adwaita-dark" : "Adwaita",
            "gtk-application-prefer-dark-theme", dk ? TRUE : FALSE, NULL);
    }

    char b_pane[16], b_surf[16], b_inp[16], b_bdr_str[16], b_bdr_sub[16];
    char b_hov[16], b_btn[16], b_btn_hov[16], b_sb_tr[16], b_sb_th[16];

    const char *pane_bg  = dk ? "#12171e" : "#ffffff";
    const char *surf_bg  = dk ? "#18202b" : "#f4f7fb";
    const char *inp_bg   = dk ? "#0d1117" : "#ffffff";
    const char *fg_main  = dk ? "#e6edf3" : "#141b24";
    const char *fg_sub   = dk ? "#9aa7b8" : "#4e5d6f";
    const char *fg_ph    = dk ? "#8593a4" : "#64748b";
    const char *bdr_str  = dk ? "#394658" : "#a8b8ca";
    const char *bdr_sub  = dk ? "#2a3340" : "#cad5e2";
    const char *item_hov = dk ? "#263140" : "#d6e4f5";
    const char *btn_bg   = dk ? "#232c39" : "#ffffff";
    const char *btn_hov  = dk ? "#2d394a" : "#e2ecf7";
    const char *accent   = (sh->accent_color[0] == '#') ? sh->accent_color : (dk ? "#3b82f6" : "#1d6fd8");

    const char *sb_trough = dk ? "#12171e" : "#ffffff";
    const char *sb_thumb  = dk ? "rgba(255, 255, 255, 0.24)" : "rgba(20, 30, 45, 0.26)";

    const char *shell_bg     = sh->use_custom_color ? sh->custom_color : (dk ? "#161b22" : "#e4ebf4");
    const char *shell_fg     = dk ? "#e6edf3" : "#141b24";
    const char *shell_muted  = dk ? "#9aa7b8" : "#4b5a6b";
    const char *shell_bdr    = dk ? "#2b3544" : "#b5c3d3";
    const char *shell_sep    = dk ? "rgba(255, 255, 255, 0.14)" : "rgba(0, 0, 0, 0.14)";
    const char *shell_hov    = dk ? "rgba(255, 255, 255, 0.14)" : "rgba(0, 0, 0, 0.08)";
    const char *shell_btn_bg = dk ? "rgba(255, 255, 255, 0.10)" : "rgba(255, 255, 255, 0.78)";
    const char *shell_btn_hv = dk ? "rgba(255, 255, 255, 0.18)" : "rgba(255, 255, 255, 0.96)";

    const char *run_bg   = dk ? "rgba(255, 255, 255, 0.11)" : "rgba(255, 255, 255, 0.65)";
    const char *run_bdr  = dk ? "rgba(255, 255, 255, 0.28)" : "rgba(35, 70, 115, 0.36)";
    const char *act_bg   = dk ? "rgba(130, 195, 255, 0.24)" : "rgba(180, 218, 255, 0.80)";
    const char *act_bdr  = dk ? "rgba(150, 210, 255, 0.65)" : "rgba(29, 111, 216, 0.72)";
    const char *min_bg   = dk ? "rgba(255, 255, 255, 0.05)" : "rgba(30, 50, 80, 0.09)";

    /* Chameleon Harmonic Color Blending: EVERY inner pane, tile, input, hover & scrollbar
       blends seamlessly with ANY custom color picked by the user! */
    if (sh->use_custom_color) {
        GdkRGBA rgba;
        if (gdk_rgba_parse(&rgba, sh->custom_color)) {
            double lum = 0.299 * rgba.red + 0.587 * rgba.green + 0.114 * rgba.blue;
            if (lum > 0.54) {
                /* Light custom tint -> crisp blended light surfaces + dark legible text */
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.72, b_pane,    sizeof(b_pane));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.44, b_surf,    sizeof(b_surf));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.88, b_inp,     sizeof(b_inp));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.58, b_btn,     sizeof(b_btn));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.10, b_btn_hov, sizeof(b_btn_hov));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.13, b_hov,     sizeof(b_hov));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.16, b_bdr_sub, sizeof(b_bdr_sub));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.28, b_bdr_str, sizeof(b_bdr_str));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.72, b_sb_tr,   sizeof(b_sb_tr));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.28, b_sb_th,   sizeof(b_sb_th));

                pane_bg   = b_pane;    surf_bg  = b_surf;    inp_bg   = b_inp;
                btn_bg    = b_btn;     btn_hov  = b_btn_hov; item_hov = b_hov;
                bdr_sub   = b_bdr_sub; bdr_str  = b_bdr_str;
                sb_trough = b_sb_tr;   sb_thumb = b_sb_th;
                fg_main   = "#111822"; fg_sub   = "#384656"; fg_ph    = "#556578";

                shell_fg     = "#111822";
                shell_muted  = "#384656";
                shell_bdr    = "rgba(0, 0, 0, 0.22)";
                shell_sep    = "rgba(0, 0, 0, 0.15)";
                shell_hov    = "rgba(0, 0, 0, 0.09)";
                shell_btn_bg = "rgba(255, 255, 255, 0.72)";
                shell_btn_hv = "rgba(255, 255, 255, 0.94)";
                run_bg       = "rgba(255, 255, 255, 0.52)";
                run_bdr      = "rgba(0, 0, 0, 0.26)";
                act_bg       = "rgba(255, 255, 255, 0.84)";
                act_bdr      = accent;
                min_bg       = "rgba(0, 0, 0, 0.07)";
            } else {
                /* Dark/Rich custom tint -> deep blended inner panes + crisp light text */
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.24, b_pane,    sizeof(b_pane));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.12, b_surf,    sizeof(b_surf));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.36, b_inp,     sizeof(b_inp));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.10, b_btn,     sizeof(b_btn));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.18, b_btn_hov, sizeof(b_btn_hov));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.16, b_hov,     sizeof(b_hov));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.14, b_bdr_sub, sizeof(b_bdr_sub));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.26, b_bdr_str, sizeof(b_bdr_str));
                blend_hex(&rgba, 0.0, 0.0, 0.0, 0.24, b_sb_tr,   sizeof(b_sb_tr));
                blend_hex(&rgba, 1.0, 1.0, 1.0, 0.28, b_sb_th,   sizeof(b_sb_th));

                pane_bg   = b_pane;    surf_bg  = b_surf;    inp_bg   = b_inp;
                btn_bg    = b_btn;     btn_hov  = b_btn_hov; item_hov = b_hov;
                bdr_sub   = b_bdr_sub; bdr_str  = b_bdr_str;
                sb_trough = b_sb_tr;   sb_thumb = b_sb_th;
                fg_main   = "#eef4fb"; fg_sub   = "#b5c5d8"; fg_ph    = "#8da0b5";

                shell_fg     = "#f0f6fc";
                shell_muted  = "#b9c7d8";
                shell_bdr    = "rgba(255, 255, 255, 0.22)";
                shell_sep    = "rgba(255, 255, 255, 0.16)";
                shell_hov    = "rgba(255, 255, 255, 0.15)";
                shell_btn_bg = "rgba(255, 255, 255, 0.11)";
                shell_btn_hv = "rgba(255, 255, 255, 0.20)";
                run_bg       = "rgba(255, 255, 255, 0.13)";
                run_bdr      = "rgba(255, 255, 255, 0.30)";
                act_bg       = "rgba(255, 255, 255, 0.22)";
                act_bdr      = accent;
                min_bg       = "rgba(255, 255, 255, 0.06)";
            }
        }
    }

    int start_w = sh->bar_h + 2;

    gchar *css = g_strdup_printf(
        "#hikmah-taskbar, #hikmah-start-menu, #hikmah-cal-flyout, #hikmah-preview-popup, "
        "#hikmah-overflow-popup, #hikmah-cc-win, #hikmah-tray-popup, #hikmah-ghost-tip, #hikmah-toast-win, #hikmah-tb-settings, #hikmah-profile-win {\n"
        "  background-image: none; text-shadow: none; -gtk-icon-shadow: none;\n"
        "}\n"
        "#hikmah-taskbar button, #hikmah-start-menu button, #hikmah-cal-flyout button, "
        "#hikmah-preview-popup button, #hikmah-overflow-popup button, #hikmah-cc-win button, #hikmah-tray-popup button, #hikmah-tb-settings button, #hikmah-profile-win button {\n"
        "  background-image: none; text-shadow: none; -gtk-icon-shadow: none; outline: none; min-height: 0;\n"
        "}\n"
        /* Taskbar */
        "#hikmah-taskbar { background-color: %s; border-top: 1px solid %s; color: %s; padding: 0; margin: 0; }\n"
        "#start-btn { min-width: %dpx; padding: 0 8px; margin: 0; border-radius: 0; "
        "  background-color: transparent; border: none; border-right: 1px solid %s; box-shadow: none; }\n"
        "#start-btn:hover { background-color: %s; }\n"
        "#start-btn.active { background-color: %s; }\n"
        ".dock-btn { min-width: 0; padding: 2px 6px; margin: 0; border-radius: 3px; "
        "  background-color: transparent; border: 1px solid transparent; box-shadow: none; color: %s; }\n"
        "#overflow-btn { min-width: 26px; padding: 0 5px; margin: 2px 2px; border-radius: 3px; "
        "  background-color: transparent; border: 1px solid transparent; color: %s; font-size: 13px; font-weight: 700; box-shadow: none; }\n"
        "#overflow-btn:hover, #overflow-btn.active { background-color: %s; border-color: %s; }\n"
        "#hikmah-overflow-popup { background-color: %s; border: 1px solid %s; border-bottom: none; border-radius: 0; color: %s; }\n"
        ".ov-hdr { font-size: 10.5px; font-weight: 700; color: %s; padding: 4px 8px 2px 8px; }\n"
        ".ov-list-pane { background-color: %s; border: 1px solid %s; border-radius: 0; padding: 3px; }\n"
        ".ov-row-btn { padding: 5px 8px; margin: 1px 0; border-radius: 2px; background-color: transparent; "
        "  border: 1px solid transparent; color: %s; font-size: 12px; box-shadow: none; }\n"
        ".ov-row-btn:hover { background-color: %s; border-color: %s; }\n"
        ".ov-row-btn.running { background-color: %s; border-color: %s; }\n"
        ".ov-row-btn.active { background-color: %s; border-color: %s; font-weight: 600; }\n"
        ".dock-btn:hover { background-color: %s; border-color: %s; }\n"
        ".dock-btn.running { background-color: %s; border-color: %s; }\n"
        ".dock-btn.active { background-color: %s; border-color: %s; }\n"
        ".dock-btn.minimized { background-color: %s; border-color: %s; }\n"
        ".dock-btn.multi { box-shadow: inset -2px 0 0 %s; }\n"
        ".dock-btn.dragging { background-color: %s; border: 1px solid %s; box-shadow: inset 0 0 0 1px %s; }\n"
        ".dock-count { font-size: 9px; font-weight: 700; color: %s; }\n"
        /* Clock & Peek Strip */
        ".tray-clock-btn { padding: 0 5px; margin: 0; border-radius: 0; background-color: transparent; "
        "  border: none; box-shadow: none; color: %s; }\n"
        ".tray-clock-btn:hover { background-color: %s; }\n"
        ".clk-time { font-size: 11px; font-weight: 600; color: %s; }\n"
        ".clk-date { font-size: 10px; color: %s; }\n"
        ".notif-dot { font-size: 9px; font-weight: 700; padding: 1px 5px; border-radius: 8px; "
        "  background-color: %s; color: #ffffff; }\n"
        "#peek-desktop { min-width: 12px; padding: 0; margin: 0; border-radius: 0; "
        "  background-color: transparent; border: none; border-left: 1px solid %s; box-shadow: none; }\n"
        "#peek-desktop:hover { background-color: %s; }\n"
        /* Crisp, Tightly Aligned Hover Preview Popup */
        "#hikmah-preview-popup { background-color: %s; border: 1px solid %s; border-bottom: none; border-radius: 0; padding: 0; color: %s; }\n"
        ".prev-card { background-color: %s; border: 1px solid %s; border-radius: 2px; padding: 6px; margin: 0; }\n"
        ".prev-card:hover { border-color: %s; }\n"
        ".prev-title { font-size: 11.5px; font-weight: 600; color: %s; }\n"
        ".prev-close { min-width: 20px; min-height: 20px; padding: 0; margin: 0; border-radius: 2px; "
        "  background-color: transparent; border: none; color: %s; font-weight: 700; font-size: 13px; box-shadow: none; }\n"
        ".prev-close:hover { background-color: #d94646; color: #ffffff; }\n"
        ".prev-thumb-box { background-color: #0d1117; border: 1px solid %s; padding: 0; margin: 0; }\n"
        ".prev-thumb-fb { font-size: 11px; color: #9aa7b8; }\n"
        /* Start Menu */
        "#hikmah-start-menu { background-color: %s; border: 1px solid %s; border-bottom: none; border-radius: 0; color: %s; }\n"
        "#sm-left-pane { background-color: %s; border: 1px solid %s; border-radius: 0; }\n"
        ".sm-sec-hdr { font-size: 10px; font-weight: 700; color: %s; padding: 3px 10px 1px 10px; }\n"
        ".sm-muted { font-size: 11px; color: %s; padding: 4px 10px; }\n"
        ".sm-prog-btn { padding: 4px 8px; margin: 1px 4px; border-radius: 2px; background-color: transparent; "
        "  border: 1px solid transparent; color: %s; font-size: 12px; box-shadow: none; }\n"
        ".sm-prog-btn:hover { background-color: %s; border-color: %s; }\n"
        ".sm-prog-btn.kb-selected, .sm-all-btn.kb-selected, .sm-place-btn.kb-selected, .sm-user-btn.kb-selected, .sd-main.kb-selected, .sd-arrow.kb-selected { background-color: %s; border-color: %s; color: #ffffff; }\n"
        ".az-hdr-btn { padding: 2px 10px; margin: 2px 4px; border-radius: 2px; background-color: transparent; "
        "  border: 1px solid transparent; color: %s; font-size: 13px; font-weight: 700; box-shadow: none; }\n"
        ".az-hdr-btn:hover { background-color: %s; }\n"
        ".az-tile { min-height: 34px; border-radius: 2px; background-color: %s; border: 1px solid %s; "
        "  color: %s; font-size: 13px; font-weight: 700; box-shadow: none; }\n"
        ".az-tile.active { background-color: %s; border-color: %s; color: %s; }\n"
        ".az-tile.active:hover { background-color: %s; color: #ffffff; border-color: %s; }\n"
        ".sm-all-btn { padding: 5px 10px; margin: 2px 4px; border-radius: 2px; background-color: transparent; "
        "  border: 1px solid transparent; color: %s; font-size: 12px; font-weight: 600; box-shadow: none; }\n"
        ".sm-all-btn:hover { background-color: %s; }\n"
        "#sm-search-wrap { background-color: %s; padding: 6px 8px; }\n"
        "entry#sm-search { background-image: none; background-color: %s; color: %s; border: 1px solid %s; "
        "  border-radius: 2px; padding: 5px 8px; font-size: 12px; box-shadow: none; outline: none; caret-color: %s; }\n"
        "entry#sm-search:focus { border-color: %s; box-shadow: none; outline: none; }\n"
        "#sm-search-ph { color: %s; font-size: 12px; padding-left: 9px; background-color: transparent; }\n"
        ".sm-user-btn { padding: 4px 6px; margin: 0; border-radius: 2px; background-color: transparent; "
        "  border: 1px solid transparent; box-shadow: none; }\n"
        ".sm-user-btn:hover { background-color: %s; border-color: %s; }\n"
        "#sm-user-avatar { min-width: 34px; min-height: 34px; border-radius: 2px; background-color: %s; "
        "  color: #ffffff; font-weight: 700; font-size: 15px; }\n"
        ".sm-user-name { font-size: 12.5px; font-weight: 700; color: %s; }\n"
        ".sm-user-sub  { font-size: 10px; color: %s; }\n"
        ".sm-place-btn { padding: 4px 8px; margin: 1px 0; border-radius: 2px; background-color: transparent; "
        "  border: 1px solid transparent; color: %s; font-size: 12px; box-shadow: none; }\n"
        ".sm-place-btn:hover { background-color: %s; border-color: %s; }\n"
        ".sm-sep { background-color: %s; min-height: 1px; margin: 3px 4px; }\n"
        ".sm-right-sep { background-color: %s; min-height: 1px; margin: 3px 4px; }\n"
        ".sd-main { padding: 0 10px; min-height: 28px; border-radius: 0; background-color: %s; "
        "  border: 1px solid %s; border-right: none; color: %s; font-size: 12px; font-weight: 600; box-shadow: none; }\n"
        ".sd-arrow { padding: 0 6px; min-height: 28px; border-radius: 0; background-color: %s; "
        "  border: 1px solid %s; color: %s; font-size: 10px; box-shadow: none; }\n"
        ".sd-main:hover, .sd-arrow:hover { background-color: %s; border-color: %s; }\n"
        /* Calendar + Notification Center */
        "#hikmah-cal-flyout { background-color: %s; border: 1px solid %s; border-bottom: none; border-radius: 0; color: %s; }\n"
        ".cal-big-time { font-size: 22px; font-weight: 700; color: %s; }\n"
        ".cal-big-date { font-size: 11.5px; color: %s; }\n"
        ".notif-pane { background-color: %s; border: 1px solid %s; padding: 8px; }\n"
        ".notif-card { background-color: %s; border: 1px solid %s; padding: 6px 8px; margin-bottom: 5px; }\n"
        ".notif-hdr { font-size: 12px; font-weight: 700; color: %s; }\n"
        ".notif-body { font-size: 11px; color: %s; }\n"
        "calendar { background-image: none; background-color: %s; color: %s; border: 1px solid %s; }\n"
        "calendar:selected { background-color: %s; color: #ffffff; }\n"
        /* Control Center Pill (Transparent until Hovered — Whole Pill Highlights!) */
        "#tray-arrow-btn { min-width: 22px; padding: 0 5px; margin: 2px 1px; border-radius: 2px; "
        "  background-color: transparent; border: 1px solid transparent; color: %s; font-size: 12px; font-weight: 700; box-shadow: none; }\n"
        "#tray-arrow-btn:hover, #tray-arrow-btn.active { background-color: %s; border-color: %s; }\n"
        "#cc-pill { padding: 0; margin: 3px 3px; border-radius: 3px; background-color: transparent; border: 1px solid transparent; color: %s; }\n"
        "#cc-pill.hovered, #cc-pill.active { background-color: %s; border-color: %s; }\n"
        "#hikmah-ghost-tip { background-color: %s; border: 1px solid %s; border-radius: 2px; color: %s; padding: 0; }\n"
        ".ghost-tip-lbl { font-size: 11px; font-weight: 500; color: %s; padding: 5px 10px; }\n"
        ".cc-pill-bat { font-size: 10.5px; font-weight: 600; color: %s; }\n"
        ".cc-bt-conn { color: %s; }\n"
        /* Windows 10 Metro Classic Control Center Popup */
        "#hikmah-cc-win { background-color: %s; border: 1px solid %s; border-bottom: none; border-radius: 0; color: %s; }\n"
        ".cc-split-tile { background-color: %s; border: 1px solid %s; border-radius: 2px; }\n"
        ".cc-split-tile.on { background-color: %s; border-color: %s; }\n"
        ".cc-tile-left { padding: 4px; margin: 0; border-radius: 0; background-color: transparent; "
        "  border: none; border-right: 1px solid %s; color: %s; box-shadow: none; }\n"
        ".cc-tile-left:hover { background-color: %s; }\n"
        ".cc-tile-right { padding: 4px 8px; margin: 0; border-radius: 0; background-color: transparent; "
        "  border: none; color: %s; box-shadow: none; }\n"
        ".cc-tile-right:hover { background-color: %s; }\n"
        ".cc-split-tile.on .cc-tile-left, .cc-split-tile.on .cc-tile-right, "
        ".cc-split-tile.on .cc-tile-lbl, .cc-split-tile.on .cc-tile-sub, .cc-split-tile.on .cc-tile-arr { color: #ffffff; }\n"
        ".cc-tile { padding: 6px 8px; border-radius: 2px; background-color: %s; border: 1px solid %s; color: %s; box-shadow: none; }\n"
        ".cc-tile:hover { background-color: %s; border-color: %s; }\n"
        ".cc-tile.on { background-color: %s; border-color: %s; color: #ffffff; }\n"
        ".cc-tile.on .cc-tile-lbl, .cc-tile.on .cc-tile-sub, .cc-tile.on .cc-tile-arr { color: #ffffff; }\n"
        ".cc-tile-lbl { font-size: 11.5px; font-weight: 600; color: %s; }\n"
        ".cc-tile-sub { font-size: 10px; color: %s; }\n"
        ".cc-tile-arr { font-size: 14px; font-weight: 700; color: %s; }\n"
        ".cc-sub-title { font-size: 13px; font-weight: 700; color: %s; }\n"
        ".cc-sliders-box { background-color: %s; border: 1px solid %s; border-radius: 2px; padding: 8px 10px; color: %s; }\n"
        ".cc-sliders-box .cc-icon-btn { color: %s; }\n"
        "#hikmah-cc-win scale trough { min-height: 4px; border-radius: 0; background-color: %s; }\n"
        "#hikmah-cc-win scale highlight { background-color: %s; border-radius: 0; }\n"
        "#hikmah-cc-win scale slider { min-width: 12px; min-height: 16px; border-radius: 1px; background-color: %s; border: 1px solid %s; }\n"
        ".cc-sep { background-color: %s; min-height: 1px; }\n"
        ".cc-icon-btn { min-width: 28px; min-height: 28px; padding: 2px 6px; border-radius: 2px; "
        "  background-color: transparent; border: 1px solid transparent; color: %s; box-shadow: none; }\n"
        ".cc-icon-btn:hover { background-color: %s; border-color: %s; }\n"
        ".cc-foot-lbl { font-size: 11.5px; font-weight: 600; color: %s; }\n"
        ".cc-list-card { background-color: %s; border: 1px solid %s; border-radius: 2px; padding: 6px 8px; }\n"
        ".cc-list-btn { padding: 2px; background-color: transparent; border: none; box-shadow: none; }\n"
        ".cc-act-btn { padding: 4px 10px; border-radius: 2px; background-color: %s; border: 1px solid %s; color: %s; font-size: 11px; font-weight: 600; box-shadow: none; }\n"
        ".cc-act-btn:hover { background-color: %s; border-color: %s; }\n"
        ".cc-act-btn.primary { background-color: %s; border-color: %s; color: #ffffff; }\n"
        "entry.cc-entry { background-image: none; background-color: %s; color: %s; border: 1px solid %s; border-radius: 2px; padding: 4px 8px; font-size: 11.5px; box-shadow: none; }\n"
        /* Windows 10 Metro Classic Hidden Status Tray Popup (< Arrow) */
        "#hikmah-tray-popup { background-color: %s; border: 1px solid %s; border-bottom: none; border-radius: 0; color: %s; }\n"
        ".tray-cell { min-width: 34px; min-height: 34px; padding: 3px; border-radius: 2px; background-color: %s; border: 1px solid %s; }\n"
        ".tray-empty { font-size: 11.5px; color: %s; padding: 8px 12px; }\n"
        /* Android-Style Compact Bottom-Right Notification Toasts (Max 4) */
        "#hikmah-toast-win { background-color: transparent; border: none; padding: 0; }\n"
        ".toast-card { background-color: %s; border: 1px solid %s; border-left: 3px solid %s; border-radius: 6px; color: %s; padding: 0; margin: 0; }\n"
        ".toast-card:hover { background-color: %s; border-color: %s; }\n"
        ".toast-app { font-size: 9.5px; font-weight: 700; color: %s; }\n"
        ".toast-time { font-size: 9px; color: %s; }\n"
        ".toast-sum { font-size: 11px; font-weight: 700; color: %s; }\n"
        ".toast-body { font-size: 10.5px; color: %s; }\n"
        /* Chameleon Scrollbars (blend dynamically with Dark, Light & ANY Custom Color!) */
        "#hikmah-start-menu scrollbar, #hikmah-cal-flyout scrollbar, #hikmah-overflow-popup scrollbar, #hikmah-cc-win scrollbar, #hikmah-tray-popup scrollbar { "
        "  background-color: %s; border: none; min-width: 7px; min-height: 7px; padding: 0; margin: 0; "
        "  -GtkScrollbar-has-backward-stepper: 0; -GtkScrollbar-has-forward-stepper: 0; }\n"
        "#hikmah-start-menu scrollbar trough, #hikmah-cal-flyout scrollbar trough, #hikmah-overflow-popup scrollbar trough, #hikmah-cc-win scrollbar trough, #hikmah-tray-popup scrollbar trough { "
        "  background-color: %s; border: none; border-radius: 0; min-width: 7px; }\n"
        "#hikmah-start-menu scrollbar slider, #hikmah-cal-flyout scrollbar slider, #hikmah-overflow-popup scrollbar slider, #hikmah-cc-win scrollbar slider, #hikmah-tray-popup scrollbar slider { "
        "  background-color: %s; border: none; border-radius: 4px; min-width: 5px; min-height: 28px; margin: 1px; }\n"
        "#hikmah-start-menu scrollbar slider:hover, #hikmah-cal-flyout scrollbar slider:hover, #hikmah-overflow-popup scrollbar slider:hover, #hikmah-cc-win scrollbar slider:hover, #hikmah-tray-popup scrollbar slider:hover, "
        "#hikmah-start-menu scrollbar slider:active, #hikmah-cal-flyout scrollbar slider:active, #hikmah-overflow-popup scrollbar slider:active, #hikmah-cc-win scrollbar slider:active, #hikmah-tray-popup scrollbar slider:active { "
        "  background-color: %s; }\n"
        "#hikmah-start-menu scrolledwindow junction, #hikmah-cal-flyout scrolledwindow junction, #hikmah-cc-win scrolledwindow junction { background-color: %s; }\n"
        /* Settings, Profile & Menus */
        "#hikmah-tb-settings, #hikmah-profile-win { background-color: %s; color: %s; }\n"
        "#hikmah-tb-settings checkbutton { color: %s; }\n"
        ".set-section { font-size: 12px; font-weight: 700; color: %s; margin-top: 4px; }\n"
        ".set-btn { padding: 6px 10px; border-radius: 2px; background-color: %s; border: 1px solid %s; color: %s; box-shadow: none; }\n"
        ".set-btn:hover { background-color: %s; border-color: %s; }\n"
        ".set-btn.selected { background-color: %s; border-color: %s; color: #ffffff; font-weight: 700; }\n"
        "menu { background-image: none; background-color: %s; color: %s; border: 1px solid %s; }\n"
        "menuitem { padding: 5px 14px; color: %s; }\n"
        "menuitem:hover { background-color: %s; color: #ffffff; }\n",
        /* taskbar + overflow */
        shell_bg, shell_bdr, shell_fg,
        start_w, shell_bdr, shell_hov, act_bg,
        shell_fg,
        shell_fg, shell_hov, run_bdr,
        shell_bg, shell_bdr, shell_fg,
        shell_muted,
        pane_bg, bdr_sub,
        fg_main, item_hov, bdr_sub,
        run_bg, run_bdr,
        act_bg, act_bdr,
        shell_hov, run_bdr,
        run_bg, run_bdr,
        act_bg, act_bdr,
        min_bg, shell_bdr,
        act_bdr,
        act_bg, accent, accent,
        shell_fg,
        /* clock & peek */
        shell_fg, shell_hov, shell_fg, shell_muted, accent,
        shell_bdr, shell_hov,
        /* preview */
        shell_bg, shell_bdr, shell_fg,
        pane_bg, bdr_sub, accent,
        fg_main, fg_sub, bdr_sub,
        /* start menu */
        shell_bg, shell_bdr, shell_fg,
        pane_bg, bdr_sub,
        fg_sub, fg_sub,
        fg_main, item_hov, bdr_sub,
        accent, accent,
        accent, item_hov,
        surf_bg, bdr_sub, fg_sub,
        btn_bg, bdr_str, fg_main,
        accent, accent,
        fg_main, item_hov,
        surf_bg,
        inp_bg, fg_main, bdr_str, fg_main,
        bdr_str, fg_ph,
        /* start menu right */
        shell_hov, shell_sep, accent, shell_fg, shell_muted,
        shell_fg, shell_hov, shell_sep,
        bdr_sub, shell_sep,
        shell_btn_bg, shell_bdr, shell_fg,
        shell_btn_bg, shell_bdr, shell_muted,
        shell_btn_hv, accent,
        /* calendar */
        shell_bg, shell_bdr, shell_fg,
        shell_fg, shell_muted,
        pane_bg, bdr_sub,
        surf_bg, bdr_sub,
        fg_main, fg_sub,
        pane_bg, fg_main, bdr_sub, accent,
        /* control center pill + metro classic cc + status tray */
        shell_fg, shell_hov, run_bdr,
        shell_fg, shell_hov, run_bdr,
        pane_bg, bdr_str, fg_main, fg_main,
        shell_fg, accent,
        shell_bg, shell_bdr, shell_fg,
        pane_bg, bdr_sub,
        accent, accent,
        bdr_sub, fg_main, item_hov,
        fg_main, item_hov,
        pane_bg, bdr_sub, fg_main,
        item_hov, bdr_str,
        accent, accent,
        fg_main, fg_sub, fg_sub,
        shell_fg,
        pane_bg, bdr_sub, fg_main, fg_main,
        bdr_str, accent, fg_main, bdr_str,
        shell_sep,
        shell_fg, shell_hov, shell_bdr,
        shell_fg,
        pane_bg, bdr_sub,
        btn_bg, bdr_str, fg_main,
        btn_hov, accent,
        accent, accent,
        inp_bg, fg_main, bdr_str,
        shell_bg, shell_bdr, shell_fg,
        pane_bg, bdr_sub,
        shell_muted,
        /* android compact toasts */
        pane_bg, bdr_str, accent, fg_main,
        item_hov, accent,
        accent, fg_sub,
        fg_main, fg_sub,
        /* chameleon scrollbars */
        sb_trough, sb_trough, sb_thumb, accent, sb_trough,
        /* settings */
        surf_bg, fg_main, fg_main, fg_main,
        btn_bg, bdr_str, fg_main,
        btn_hov, accent, accent, accent,
        surf_bg, fg_main, bdr_str,
        fg_main, accent
    );

    if (!sh->css_provider) {
        sh->css_provider = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(sh->css_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
            );
        }
    }
    gtk_css_provider_load_from_data(sh->css_provider, css, -1, NULL);
    g_free(css);
    update_settings_theme_buttons(sh);
}

/* ==================== DESKTOP APPLICATIONS SCANNER ==================== */
static int cmp_apps(const void *a, const void *b) {
    return strcasecmp(((const AppEntry *)a)->name, ((const AppEntry *)b)->name);
}

static bool app_exists(HikmahShell *sh, const char *id) {
    for (int i = 0; i < sh->app_count; i++) {
        if (strcasecmp(sh->apps[i].id, id) == 0) return true;
    }
    return false;
}

static void clean_exec_codes(char *exec) {
    for (char *p = exec; *p; p++) {
        if (p[0] == '%' && p[1] != '\0') { p[0] = ' '; p[1] = ' '; p++; }
    }
    size_t len = strlen(exec);
    while (len > 0 && isspace((unsigned char)exec[len - 1])) exec[--len] = 0;
}

static void scan_desktop_dir(HikmahShell *sh, const char *dir_path) {
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && sh->app_count < MAX_APPS) {
        size_t nlen = strlen(de->d_name);
        if (nlen < 9 || strcmp(de->d_name + nlen - 8, ".desktop") != 0) continue;
        if (strcasestr(de->d_name, "bulk-rename") != NULL) continue;

        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", dir_path, de->d_name);
        FILE *f = fopen(fpath, "r");
        if (!f) continue;

        AppEntry a;
        memset(&a, 0, sizeof(a));
        snprintf(a.id, sizeof(a.id), "%.*s", (int)(nlen - 8), de->d_name);
        snprintf(a.desktop_path, sizeof(a.desktop_path), "%.511s", fpath);
        snprintf(a.icon, sizeof(a.icon), "application-x-executable");
        bool in_entry = false, nodisplay = false, hidden = false;
        char type[32] = "";

        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '[') { in_entry = (strcmp(line, "[Desktop Entry]") == 0); continue; }
            if (!in_entry) continue;
            if (strncmp(line, "Type=", 5) == 0) snprintf(type, sizeof(type), "%.31s", line + 5);
            else if (strncmp(line, "Name=", 5) == 0 && !a.name[0]) snprintf(a.name, sizeof(a.name), "%.127s", line + 5);
            else if (strncmp(line, "Exec=", 5) == 0 && !a.exec[0]) snprintf(a.exec, sizeof(a.exec), "%.511s", line + 5);
            else if (strncmp(line, "Icon=", 5) == 0) snprintf(a.icon, sizeof(a.icon), "%.127s", line + 5);
            else if (strncmp(line, "StartupWMClass=", 15) == 0) snprintf(a.wm_class, sizeof(a.wm_class), "%.127s", line + 15);
            else if (strncmp(line, "Categories=", 11) == 0) snprintf(a.category, sizeof(a.category), "%.127s", line + 11);
            else if (strcmp(line, "NoDisplay=true") == 0) nodisplay = true;
            else if (strcmp(line, "Hidden=true") == 0) hidden = true;
        }
        fclose(f);

        if (strcasestr(a.exec, "--bulk-rename") != NULL) continue;

        if (!nodisplay && !hidden && strcmp(type, "Application") == 0 &&
            a.name[0] && a.exec[0] && !app_exists(sh, a.id)) {
            clean_exec_codes(a.exec);
            a.is_settings = (strcasecmp(a.id, "hikmah-settings") != 0) && (
                             strstr(a.category, "Settings") != NULL ||
                             strstr(a.category, "DesktopSettings") != NULL ||
                             strstr(a.id, "xfce") != NULL ||
                             strstr(a.id, "xfwm4") != NULL ||
                             strstr(a.id, "xfdesktop") != NULL ||
                             strcasecmp(a.id, "thunar-settings") == 0);
            sh->apps[sh->app_count++] = a;
        }
    }
    closedir(d);
}

void hikmah_load_applications(HikmahShell *sh) {
    sh->app_count = 0;
    scan_desktop_dir(sh, "/usr/share/applications");
    char local_dir[640];
    snprintf(local_dir, sizeof(local_dir), "%s/.local/share/applications", sh->home_dir);
    scan_desktop_dir(sh, local_dir);
    qsort(sh->apps, (size_t)sh->app_count, sizeof(AppEntry), cmp_apps);
}

const AppEntry *hikmah_find_app_by_id(HikmahShell *sh, const char *id) {
    if (!id || !id[0]) return NULL;
    for (int i = 0; i < sh->app_count; i++) {
        if (strcasecmp(sh->apps[i].id, id) == 0) return &sh->apps[i];
    }
    return NULL;
}

static const AppEntry *match_window_to_app(HikmahShell *sh, WnckWindow *w) {
    const char *cls  = wnck_window_get_class_group_name(w);
    const char *inst = wnck_window_get_class_instance_name(w);
    const char *name = wnck_window_get_name(w);

    for (int i = 0; i < sh->app_count; i++) {
        AppEntry *a = &sh->apps[i];
        if (cls && cls[0]) {
            if (strcasecmp(a->id, cls) == 0) return a;
            if (a->wm_class[0] && strcasecmp(a->wm_class, cls) == 0) return a;
        }
        if (inst && inst[0]) {
            if (strcasecmp(a->id, inst) == 0) return a;
            if (a->wm_class[0] && strcasecmp(a->wm_class, inst) == 0) return a;
        }
    }
    for (int i = 0; i < sh->app_count; i++) {
        AppEntry *a = &sh->apps[i];
        char bin[128] = "";
        const char *sp = strchr(a->exec, ' ');
        size_t elen = sp ? (size_t)(sp - a->exec) : strlen(a->exec);
        if (elen >= sizeof(bin)) elen = sizeof(bin) - 1;
        memcpy(bin, a->exec, elen);
        bin[elen] = 0;
        const char *base = strrchr(bin, '/');
        base = base ? base + 1 : bin;
        if (cls && cls[0] && strcasecmp(base, cls) == 0) return a;
        if (inst && inst[0] && strcasecmp(base, inst) == 0) return a;
        if (name && strcasestr(name, a->name) && strcasecmp(a->id, "markaz") == 0) return a;
    }
    return NULL;
}

/* ==================== RESPONSIVE GEOMETRY & X11 STRUT ==================== */
static void update_responsive_metrics(HikmahShell *sh) {
    GdkDisplay *dpy = gdk_display_get_default();
    GdkMonitor *mon = dpy ? gdk_display_get_primary_monitor(dpy) : NULL;
    if (!mon && dpy) mon = gdk_display_get_monitor(dpy, 0);
    GdkRectangle geo = { 0, 0, 1280, 720 };
    if (mon) gdk_monitor_get_geometry(mon, &geo);

    sh->mon_x = geo.x;
    sh->mon_y = geo.y;
    sh->mon_w = (geo.width > 320) ? geo.width : 1280;
    sh->mon_h = (geo.height > 240) ? geo.height : 720;

    if (sh->mon_h <= 768) {
        sh->bar_h = 40;
        sh->icon_px = 22;
    } else if (sh->mon_h <= 1080) {
        sh->bar_h = 42;
        sh->icon_px = 24;
    } else {
        sh->bar_h = 48;
        sh->icon_px = 28;
    }
}

static void apply_x11_strut(HikmahShell *sh, int height) {
    GdkWindow *gw = gtk_widget_get_window(sh->bar_win);
    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gw || !gdpy) return;
    Display *xdpy = gdk_x11_display_get_xdisplay(gdpy);
    Window xwin = gdk_x11_window_get_xid(gw);
    if (!xdpy || !xwin) return;

    gdk_x11_display_error_trap_push(gdpy);
    long strut[12] = { 0 };
    strut[3]  = height;
    strut[10] = sh->mon_x;
    strut[11] = sh->mon_x + sh->mon_w - 1;

    Atom a_part = XInternAtom(xdpy, "_NET_WM_STRUT_PARTIAL", False);
    Atom a_str  = XInternAtom(xdpy, "_NET_WM_STRUT", False);
    XChangeProperty(xdpy, xwin, a_part, XA_CARDINAL, 32, PropModeReplace, (const unsigned char *)strut, 12);
    XChangeProperty(xdpy, xwin, a_str,  XA_CARDINAL, 32, PropModeReplace, (const unsigned char *)strut, 4);
    XSync(xdpy, False);
    gdk_x11_display_error_trap_pop_ignored(gdpy);
}

static void position_taskbar(HikmahShell *sh) {
    update_responsive_metrics(sh);
    hikmah_apply_theme_css(sh);
    int h = sh->bar_h;
    if (sh->actual_bar_h > h) h = sh->actual_bar_h;
    gtk_widget_set_size_request(sh->bar_win, sh->mon_w, sh->bar_h);
    gtk_window_resize(GTK_WINDOW(sh->bar_win), sh->mon_w, h);
    gtk_window_move(GTK_WINDOW(sh->bar_win), sh->mon_x, sh->mon_y + sh->mon_h - h);
    apply_x11_strut(sh, h);
}

static void on_bar_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (alloc->height >= 24 && alloc->height != sh->actual_bar_h) {
        sh->actual_bar_h = alloc->height;
        gtk_window_move(GTK_WINDOW(sh->bar_win), sh->mon_x, sh->mon_y + sh->mon_h - sh->actual_bar_h);
        apply_x11_strut(sh, sh->actual_bar_h);
    }
}

void hikmah_hide_popups_except(HikmahShell *sh, const char *keep) {
    if (!keep || strcmp(keep, "start") != 0)    hikmah_startmenu_hide(sh);
    if (!keep || strcmp(keep, "cal") != 0)      hide_calendar_flyout(sh);
    if (!keep || strcmp(keep, "prev") != 0)     hide_preview_popup(sh);
    if (!keep || strcmp(keep, "overflow") != 0) hide_overflow_popup(sh);
    if (!keep || strcmp(keep, "cc") != 0)       hikmah_cc_hide(sh);
    if (!keep || strcmp(keep, "tray") != 0)     hide_tray_popup(sh);
}

/* ==================== REAL LIVE WINDOW PIXEL CAPTURE (XImage -> RGB Pixbuf) ==================== */
static int mask_shift(unsigned long mask) {
    int s = 0;
    if (!mask) return 0;
    while ((mask & 1UL) == 0) { mask >>= 1; s++; }
    return s;
}

static int mask_bits(unsigned long mask) {
    int b = 0;
    while (mask) { b += (int)(mask & 1UL); mask >>= 1; }
    return b > 0 ? b : 8;
}

static Window find_toplevel_frame(Display *xdpy, Window client) {
    Window cur = client, root = 0, parent = 0, *children = NULL;
    unsigned int nchild = 0;
    for (int depth = 0; depth < 12; depth++) {
        if (!XQueryTree(xdpy, cur, &root, &parent, &children, &nchild)) break;
        if (children) XFree(children);
        if (parent == 0 || parent == root) return cur;
        cur = parent;
    }
    return client;
}

static GdkPixbuf *ximage_to_scaled_rgb_pixbuf(XImage *img, int max_w, int max_h) {
    if (!img || img->width <= 8 || img->height <= 8) return NULL;
    double sx = (double)max_w / (double)img->width;
    double sy = (double)max_h / (double)img->height;
    double sc = (sx < sy) ? sx : sy;
    int tw = (int)(img->width * sc);
    int th = (int)(img->height * sc);
    if (tw < 24) tw = 24;
    if (th < 18) th = 18;
    if (tw > max_w) tw = max_w;
    if (th > max_h) th = max_h;

    GdkPixbuf *pb = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, tw, th);
    if (!pb) return NULL;

    guchar *pixels = gdk_pixbuf_get_pixels(pb);
    int rowstride = gdk_pixbuf_get_rowstride(pb);

    unsigned long rm = img->red_mask   ? img->red_mask   : 0x00ff0000UL;
    unsigned long gm = img->green_mask ? img->green_mask : 0x0000ff00UL;
    unsigned long bm = img->blue_mask  ? img->blue_mask  : 0x000000ffUL;
    int rs = mask_shift(rm), gs = mask_shift(gm), bs = mask_shift(bm);
    int rb = mask_bits(rm),  gb = mask_bits(gm),  bb = mask_bits(bm);

    unsigned long first_px = XGetPixel(img, img->width / 2, img->height / 2);
    bool all_same = true;

    for (int y = 0; y < th; y++) {
        int src_y = (y * img->height) / th;
        if (src_y >= img->height) src_y = img->height - 1;
        guchar *row = pixels + y * rowstride;
        for (int x = 0; x < tw; x++) {
            int src_x = (x * img->width) / tw;
            if (src_x >= img->width) src_x = img->width - 1;
            unsigned long px = XGetPixel(img, src_x, src_y);
            if (px != first_px) all_same = false;

            unsigned long rv = (px & rm) >> rs;
            unsigned long gv = (px & gm) >> gs;
            unsigned long bv = (px & bm) >> bs;
            if (rb < 8) rv = (rv * 255UL) / ((1UL << rb) - 1UL);
            if (gb < 8) gv = (gv * 255UL) / ((1UL << gb) - 1UL);
            if (bb < 8) bv = (bv * 255UL) / ((1UL << bb) - 1UL);

            row[x * 3 + 0] = (guchar)(rv & 0xff);
            row[x * 3 + 1] = (guchar)(gv & 0xff);
            row[x * 3 + 2] = (guchar)(bv & 0xff);
        }
    }

    /* If image is completely blank/uniform solid color (e.g. dead backing store), reject it */
    if (all_same && (first_px == 0UL || (first_px & 0x00ffffffUL) == 0x00ffffffUL)) {
        g_object_unref(pb);
        return NULL;
    }
    return pb;
}

static GdkPixbuf *try_grab_drawable(Display *xdpy, Drawable d, int w, int h, int max_w, int max_h) {
    if (!d || w <= 16 || h <= 16) return NULL;
    XImage *img = XGetImage(xdpy, d, 0, 0, (unsigned int)w, (unsigned int)h, AllPlanes, ZPixmap);
    if (!img) return NULL;
    GdkPixbuf *pb = ximage_to_scaled_rgb_pixbuf(img, max_w, max_h);
    XDestroyImage(img);
    return pb;
}

static GdkPixbuf *capture_window_thumbnail(HikmahShell *sh, WnckWindow *w, int max_w, int max_h) {
    if (!w || wnck_window_is_minimized(w)) return NULL;

    GdkDisplay *gdpy = gdk_display_get_default();
    Display *xdpy = gdpy ? gdk_x11_display_get_xdisplay(gdpy) : NULL;
    Window client_xid = (Window)wnck_window_get_xid(w);
    if (!xdpy || !client_xid) return NULL;

    GdkPixbuf *result = NULL;
    gdk_x11_display_error_trap_push(gdpy);

    Window frame_xid = find_toplevel_frame(xdpy, client_xid);
    XWindowAttributes fattr, cattr;

    /* 1. Best: Composited top-level xfwm4 frame pixmap (works even for occluded windows!) */
    if (sh->has_xcomposite && XGetWindowAttributes(xdpy, frame_xid, &fattr) &&
        fattr.map_state == IsViewable && fattr.width > 16 && fattr.height > 16) {
        Pixmap pm = XCompositeNameWindowPixmap(xdpy, frame_xid);
        XSync(xdpy, False);
        if (pm != 0) {
            result = try_grab_drawable(xdpy, pm, fattr.width, fattr.height, max_w, max_h);
            XFreePixmap(xdpy, pm);
        }
    }

    /* 2. Fallback: Composited client window pixmap */
    if (!result && sh->has_xcomposite && frame_xid != client_xid &&
        XGetWindowAttributes(xdpy, client_xid, &cattr) &&
        cattr.map_state == IsViewable && cattr.width > 16 && cattr.height > 16) {
        Pixmap pm = XCompositeNameWindowPixmap(xdpy, client_xid);
        XSync(xdpy, False);
        if (pm != 0) {
            result = try_grab_drawable(xdpy, pm, cattr.width, cattr.height, max_w, max_h);
            XFreePixmap(xdpy, pm);
        }
    }

    /* 3. Direct XGetImage on visible client window (guaranteed pixel capture when visible) */
    if (!result && XGetWindowAttributes(xdpy, client_xid, &cattr) &&
        cattr.map_state == IsViewable && cattr.width > 16 && cattr.height > 16) {
        result = try_grab_drawable(xdpy, client_xid, cattr.width, cattr.height, max_w, max_h);
    }

    XSync(xdpy, False);
    gdk_x11_display_error_trap_pop_ignored(gdpy);
    return result;
}

/* ==================== ROCK-SOLID HOVER PREVIEW POPUP (ZERO VANISH!) ==================== */
static bool is_pointer_over_preview_or_anchor(HikmahShell *sh) {
    GdkDisplay *gdpy = gdk_display_get_default();
    GdkSeat *seat = gdpy ? gdk_display_get_default_seat(gdpy) : NULL;
    GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
    if (!ptr) return false;

    gint mx = 0, my = 0;
    gdk_device_get_position(ptr, NULL, &mx, &my);

    /* Inside preview popup (with 8px bottom bridge down into taskbar!) */
    if (sh->preview_win && gtk_widget_get_visible(sh->preview_win)) {
        if (mx >= sh->prev_x - 4 && mx <= sh->prev_x + sh->prev_w + 4 &&
            my >= sh->prev_y - 4 && my <= sh->prev_y + sh->prev_h + 12) {
            return true;
        }
    }

    /* Inside the hovered dock button */
    if (sh->pending_hover_btn && gtk_widget_get_window(sh->pending_hover_btn)) {
        GdkRectangle alloc;
        int ox = 0, oy = 0;
        gtk_widget_get_allocation(sh->pending_hover_btn, &alloc);
        gdk_window_get_origin(gtk_widget_get_window(sh->pending_hover_btn), &ox, &oy);
        int bx = ox + alloc.x;
        int by = oy + alloc.y;
        if (mx >= bx - 2 && mx <= bx + alloc.width + 2 &&
            my >= by - 8 && my <= by + alloc.height + 4) {
            return true;
        }
    }
    return false;
}

static void hide_preview_popup(HikmahShell *sh) {
    if (sh->preview_show_timer) { g_source_remove(sh->preview_show_timer); sh->preview_show_timer = 0; }
    if (sh->preview_hide_timer) { g_source_remove(sh->preview_hide_timer); sh->preview_hide_timer = 0; }
    if (sh->preview_win && gtk_widget_get_visible(sh->preview_win)) gtk_widget_hide(sh->preview_win);
    sh->preview_group_key[0] = 0;
    sh->pointer_in_preview = false;
}

static gboolean delayed_hide_preview_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->preview_hide_timer = 0;
    if (!is_pointer_over_preview_or_anchor(sh)) {
        hide_preview_popup(sh);
    } else {
        /* Keep watching gently until pointer actually leaves both preview and dock button */
        sh->preview_hide_timer = g_timeout_add(300, delayed_hide_preview_cb, sh);
    }
    return G_SOURCE_REMOVE;
}

static void schedule_hide_preview(HikmahShell *sh) {
    if (sh->preview_hide_timer) g_source_remove(sh->preview_hide_timer);
    sh->preview_hide_timer = g_timeout_add(260, delayed_hide_preview_cb, sh);
}

static gboolean on_prev_card_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    if (ev->button != 1) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    WnckWindow *win = (WnckWindow *)g_object_get_data(G_OBJECT(w), "wnck-win");
    guint32 ts = ev->time ? ev->time : gtk_get_current_event_time();
    hide_preview_popup(sh);
    if (win) {
        if (wnck_window_is_minimized(win)) wnck_window_unminimize(win, ts);
        wnck_window_activate(win, ts);
    }
    return TRUE;
}

static gboolean on_prev_close_press(GtkWidget *btn, GdkEventButton *ev, gpointer data) {
    if (ev->button != 1) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    WnckWindow *win = (WnckWindow *)g_object_get_data(G_OBJECT(btn), "wnck-win");
    guint32 ts = ev->time ? ev->time : gtk_get_current_event_time();
    if (win) wnck_window_close(win, ts);
    hide_preview_popup(sh);
    return TRUE;
}

static TaskGroup *find_group_by_key(HikmahShell *sh, const char *key) {
    for (int i = 0; i < sh->group_count; i++) {
        if (strcasecmp(sh->groups[i].key, key) == 0) return &sh->groups[i];
    }
    return NULL;
}

static void show_preview_for_group(HikmahShell *sh, const char *key, GtkWidget *anchor_btn) {
    if (sh->drag_active) return;
    TaskGroup *g = find_group_by_key(sh, key);
    if (!g || g->win_count <= 0) { hide_preview_popup(sh); return; }

    GList *ch = gtk_container_get_children(GTK_CONTAINER(sh->preview_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    int show_cnt = g->win_count > 5 ? 5 : g->win_count;
    const int card_w = 216;
    const int card_h = 160;
    const int thumb_w = 200;
    const int thumb_h = 122;

    for (int i = 0; i < show_cnt; i++) {
        WnckWindow *w = g->wins[i];
        const char *title = wnck_window_get_name(w);
        if (!title || !title[0]) title = g->display_name;

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "prev-card");
        gtk_widget_set_size_request(card, card_w, card_h);

        /* Header row: icon + title (clickable) + flush-right Close '×' */
        GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *hdr_click = gtk_event_box_new();
        gtk_widget_add_events(hdr_click, GDK_BUTTON_PRESS_MASK);
        g_object_set_data(G_OBJECT(hdr_click), "wnck-win", w);
        g_signal_connect(hdr_click, "button-press-event", G_CALLBACK(on_prev_card_press), sh);

        GtkWidget *hdr_left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GdkPixbuf *mini = wnck_window_get_mini_icon(w);
        GtkWidget *ic = mini ? gtk_image_new_from_pixbuf(mini) : hikmah_make_icon(g->icon_name, 16);
        GtkWidget *lbl = gtk_label_new(title);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 21);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "prev-title");
        gtk_box_pack_start(GTK_BOX(hdr_left), ic, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(hdr_left), lbl, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(hdr_click), hdr_left);

        GtkWidget *cls = gtk_button_new_with_label("×");
        gtk_button_set_relief(GTK_BUTTON(cls), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(cls, FALSE);
        gtk_widget_add_events(cls, GDK_BUTTON_PRESS_MASK);
        gtk_style_context_add_class(gtk_widget_get_style_context(cls), "prev-close");
        g_object_set_data(G_OBJECT(cls), "wnck-win", w);
        g_signal_connect(cls, "button-press-event", G_CALLBACK(on_prev_close_press), sh);

        gtk_box_pack_start(GTK_BOX(hdr), hdr_click, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(hdr), cls, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(card), hdr, FALSE, FALSE, 0);

        /* Clickable live thumbnail area using GtkEventBox (100% instant click delivery!) */
        GtkWidget *tev = gtk_event_box_new();
        gtk_widget_add_events(tev, GDK_BUTTON_PRESS_MASK);
        gtk_widget_set_size_request(tev, thumb_w, thumb_h);
        gtk_style_context_add_class(gtk_widget_get_style_context(tev), "prev-thumb-box");

        GdkPixbuf *thumb = capture_window_thumbnail(sh, w, thumb_w - 4, thumb_h - 4);
        if (thumb) {
            GtkWidget *timg = gtk_image_new_from_pixbuf(thumb);
            g_object_unref(thumb);
            gtk_widget_set_halign(timg, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(timg, GTK_ALIGN_CENTER);
            gtk_container_add(GTK_CONTAINER(tev), timg);
        } else {
            GtkWidget *fb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
            gtk_widget_set_halign(fb, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(fb, GTK_ALIGN_CENTER);
            GdkPixbuf *big = wnck_window_get_icon(w);
            GtkWidget *fimg = big ? gtk_image_new_from_pixbuf(big) : hikmah_make_icon(g->icon_name, 40);
            GtkWidget *flbl = gtk_label_new(wnck_window_is_minimized(w) ? "Minimized" : g->display_name);
            gtk_style_context_add_class(gtk_widget_get_style_context(flbl), "prev-thumb-fb");
            gtk_box_pack_start(GTK_BOX(fb), fimg, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(fb), flbl, FALSE, FALSE, 0);
            gtk_container_add(GTK_CONTAINER(tev), fb);
        }

        g_object_set_data(G_OBJECT(tev), "wnck-win", w);
        g_signal_connect(tev, "button-press-event", G_CALLBACK(on_prev_card_press), sh);
        gtk_box_pack_start(GTK_BOX(card), tev, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(sh->preview_box), card, FALSE, FALSE, 0);
    }

    int bh = hikmah_effective_bar_h(sh);
    int pw = show_cnt * card_w + (show_cnt - 1) * 6 + 14;
    int ph = card_h + 14;
    int px = sh->mon_x + 4;
    if (anchor_btn && gtk_widget_get_window(anchor_btn)) {
        GdkRectangle alloc;
        int ox = 0, oy = 0;
        gtk_widget_get_allocation(anchor_btn, &alloc);
        gdk_window_get_origin(gtk_widget_get_window(anchor_btn), &ox, &oy);
        px = ox + alloc.x + (alloc.width / 2) - (pw / 2);
    }
    if (px < sh->mon_x + 4) px = sh->mon_x + 4;
    if (px + pw > sh->mon_x + sh->mon_w - 4) px = sh->mon_x + sh->mon_w - pw - 4;

    /* Sit flush directly on top edge of taskbar so mouse enters with ZERO gap! */
    int py = sh->mon_y + sh->mon_h - bh - ph;
    sh->prev_x = px; sh->prev_y = py; sh->prev_w = pw; sh->prev_h = ph;
    snprintf(sh->preview_group_key, sizeof(sh->preview_group_key), "%.127s", key);

    gtk_widget_set_size_request(sh->preview_win, pw, ph);
    gtk_window_resize(GTK_WINDOW(sh->preview_win), pw, ph);
    gtk_window_move(GTK_WINDOW(sh->preview_win), px, py);
    gtk_widget_show_all(sh->preview_win);
}

static gboolean delayed_show_preview_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->preview_show_timer = 0;
    if (!sh->drag_active && sh->pointer_in_dock_btn && sh->pending_hover_key[0] && sh->pending_hover_btn) {
        show_preview_for_group(sh, sh->pending_hover_key, sh->pending_hover_btn);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_prev_enter(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w; (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    sh->pointer_in_preview = true;
    if (sh->preview_hide_timer) { g_source_remove(sh->preview_hide_timer); sh->preview_hide_timer = 0; }
    return FALSE;
}

static gboolean on_prev_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w;
    if (ev->detail == GDK_NOTIFY_INFERIOR) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    sh->pointer_in_preview = false;
    schedule_hide_preview(sh);
    return FALSE;
}

/* ==================== SMOOTH 60 FPS LIVE-SLIDE DRAG ANIMATION ==================== */
static void ensure_in_order(HikmahShell *sh, const char *key) {
    for (int i = 0; i < sh->group_order_count; i++) {
        if (strcasecmp(sh->group_order[i], key) == 0) return;
    }
    if (sh->group_order_count < MAX_GROUPS) {
        snprintf(sh->group_order[sh->group_order_count++], 128, "%.127s", key);
    }
}

#define DOCK_SLOT_GAP 4

static void dock_recalc_targets(HikmahShell *sh) {
    int x = 0;
    for (int i = 0; i < sh->dock_slot_count; i++) {
        sh->dock_slots[i].target_x = (double)x;
        x += sh->dock_slots[i].width + DOCK_SLOT_GAP;
    }
    int bh = hikmah_effective_bar_h(sh);
    int btn_h = (bh > 10) ? (bh - 6) : 34;
    if (sh->dock_box) {
        gtk_widget_set_size_request(sh->dock_box, x > 2 ? x : 2, btn_h);
    }
}

static gboolean dock_anim_tick_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (!sh->dock_box) { sh->dock_anim_timer = 0; return G_SOURCE_REMOVE; }

    bool moving = false;
    for (int i = 0; i < sh->dock_slot_count; i++) {
        if (sh->drag_active && i == sh->drag_slot_idx) continue;
        DockAnimSlot *s = &sh->dock_slots[i];
        if (!s->btn) continue;
        double diff = s->target_x - s->cur_x;
        if (fabs(diff) < 0.6) {
            if (s->cur_x != s->target_x) {
                s->cur_x = s->target_x;
                gtk_fixed_move(GTK_FIXED(sh->dock_box), s->btn, (int)lround(s->cur_x), 0);
            }
        } else {
            /* Smooth exponential glide (60 FPS, zero teleporting!) */
            s->cur_x += diff * 0.28;
            gtk_fixed_move(GTK_FIXED(sh->dock_box), s->btn, (int)lround(s->cur_x), 0);
            moving = true;
        }
    }

    if (!moving && !sh->drag_active) {
        sh->dock_anim_timer = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void dock_ensure_anim_running(HikmahShell *sh) {
    if (!sh->dock_anim_timer) {
        sh->dock_anim_timer = g_timeout_add(16, dock_anim_tick_cb, sh);
    }
}

static void sync_group_order_from_dock_widgets(HikmahShell *sh) {
    char new_order[MAX_GROUPS][128];
    int no = 0;
    for (int i = 0; i < sh->dock_slot_count && no < MAX_GROUPS; i++) {
        if (sh->dock_slots[i].key[0]) {
            snprintf(new_order[no++], 128, "%.127s", sh->dock_slots[i].key);
        }
    }
    for (int i = 0; i < sh->group_order_count && no < MAX_GROUPS; i++) {
        bool exists = false;
        for (int j = 0; j < no; j++) if (strcasecmp(new_order[j], sh->group_order[i]) == 0) exists = true;
        if (!exists) snprintf(new_order[no++], 128, "%.127s", sh->group_order[i]);
    }
    sh->group_order_count = no;
    for (int i = 0; i < no; i++) strcpy(sh->group_order[i], new_order[i]);

    char new_pins[MAX_PINS][128];
    int np = 0;
    for (int i = 0; i < sh->group_order_count && np < MAX_PINS; i++) {
        if (hikmah_is_taskbar_pinned(sh, sh->group_order[i])) {
            strcpy(new_pins[np++], sh->group_order[i]);
        }
    }
    sh->tb_pin_count = np;
    for (int i = 0; i < np; i++) strcpy(sh->tb_pins[i], new_pins[i]);
}

static gboolean on_dock_btn_motion(GtkWidget *btn, GdkEventMotion *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (!sh->drag_pressed || sh->drag_btn != btn || sh->locked) return FALSE;

    if (!sh->drag_active && fabs(ev->x_root - sh->drag_start_x) > 5.0) {
        sh->drag_active = true;
        hide_preview_popup(sh);
        gtk_style_context_add_class(gtk_widget_get_style_context(btn), "dragging");
        dock_ensure_anim_running(sh);
    }

    if (sh->drag_active && sh->drag_slot_idx >= 0 && sh->drag_slot_idx < sh->dock_slot_count) {
        DockAnimSlot *ds = &sh->dock_slots[sh->drag_slot_idx];
        int total_w = 0;
        for (int i = 0; i < sh->dock_slot_count; i++) total_w += sh->dock_slots[i].width + DOCK_SLOT_GAP;
        double max_x = (double)(total_w - ds->width - DOCK_SLOT_GAP);
        if (max_x < 0.0) max_x = 0.0;

        double raw_nx = sh->drag_orig_slot_x + (ev->x_root - sh->drag_start_x);
        double vis_x = raw_nx;
        if (vis_x < 0.0) vis_x = 0.0;
        if (vis_x > max_x) vis_x = max_x;
        ds->cur_x = vis_x;
        gtk_fixed_move(GTK_FIXED(sh->dock_box), btn, (int)lround(vis_x), 0);

        while (sh->drag_slot_idx > 0) {
            int L = sh->drag_slot_idx - 1;
            double l_thresh = sh->dock_slots[L].target_x + ((double)sh->dock_slots[L].width * 0.45);
            if (raw_nx < l_thresh) {
                DockAnimSlot tmp = sh->dock_slots[L];
                sh->dock_slots[L] = sh->dock_slots[sh->drag_slot_idx];
                sh->dock_slots[sh->drag_slot_idx] = tmp;
                sh->drag_slot_idx = L;
                dock_recalc_targets(sh);
                sync_group_order_from_dock_widgets(sh);
                dock_ensure_anim_running(sh);
            } else {
                break;
            }
        }
        while (sh->drag_slot_idx + 1 < sh->dock_slot_count) {
            int R = sh->drag_slot_idx + 1;
            double drag_right = raw_nx + (double)sh->dock_slots[sh->drag_slot_idx].width;
            double r_thresh = sh->dock_slots[R].target_x + ((double)sh->dock_slots[R].width * 0.55);
            if (drag_right > r_thresh) {
                DockAnimSlot tmp = sh->dock_slots[R];
                sh->dock_slots[R] = sh->dock_slots[sh->drag_slot_idx];
                sh->dock_slots[sh->drag_slot_idx] = tmp;
                sh->drag_slot_idx = R;
                dock_recalc_targets(sh);
                sync_group_order_from_dock_widgets(sh);
                dock_ensure_anim_running(sh);
            } else {
                break;
            }
        }
    }
    return FALSE;
}

static gboolean on_dock_btn_release(GtkWidget *btn, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->button != 1) return FALSE;

    if (sh->drag_active && sh->drag_btn == btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(btn), "dragging");
        sync_group_order_from_dock_widgets(sh);
        save_pins(sh);
        sh->drag_just_finished = true;
    }
    sh->drag_pressed = false;
    sh->drag_active = false;
    sh->drag_btn = NULL;
    sh->drag_slot_idx = -1;
    /* Let released icon glide smoothly into its final target slot! */
    dock_ensure_anim_running(sh);
    return FALSE;
}

/* ==================== DOCK BUTTON CLICK, HOVER & CONTEXT MENU ==================== */
static gboolean on_dock_btn_enter(GtkWidget *btn, GdkEventCrossing *ev, gpointer data) {
    (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->drag_active) return FALSE;
    const char *key = (const char *)g_object_get_data(G_OBJECT(btn), "grp-key");
    if (!key) return FALSE;
    TaskGroup *g = find_group_by_key(sh, key);
    if (!g || g->win_count <= 0) return FALSE;

    sh->pointer_in_dock_btn = true;
    snprintf(sh->pending_hover_key, sizeof(sh->pending_hover_key), "%.127s", key);
    sh->pending_hover_btn = btn;
    if (sh->preview_hide_timer) { g_source_remove(sh->preview_hide_timer); sh->preview_hide_timer = 0; }
    if (sh->preview_show_timer) g_source_remove(sh->preview_show_timer);
    sh->preview_show_timer = g_timeout_add(160, delayed_show_preview_cb, sh);
    return FALSE;
}

static gboolean on_dock_btn_leave(GtkWidget *btn, GdkEventCrossing *ev, gpointer data) {
    (void)btn;
    if (ev->detail == GDK_NOTIFY_INFERIOR) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    sh->pointer_in_dock_btn = false;
    if (sh->preview_show_timer) { g_source_remove(sh->preview_show_timer); sh->preview_show_timer = 0; }
    schedule_hide_preview(sh);
    return FALSE;
}

static void on_dock_btn_clicked(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->drag_just_finished) { sh->drag_just_finished = false; return; }
    const char *key = (const char *)g_object_get_data(G_OBJECT(btn), "grp-key");
    if (!key) return;

    TaskGroup *g = find_group_by_key(sh, key);
    if (!g) return;

    if (g->win_count == 0) {
        hikmah_hide_popups_except(sh, NULL);
        if (g->exec_cmd[0]) {
            hikmah_startmenu_record_launch(sh, g->key);
            hikmah_spawn_detached(g->exec_cmd);
        }
        return;
    }

    guint32 ts = gtk_get_current_event_time();
    if (g->win_count == 1) {
        hikmah_hide_popups_except(sh, NULL);
        WnckWindow *w = g->wins[0];
        WnckWindow *act = wnck_screen_get_active_window(sh->wnck_screen);
        if (w == act && !wnck_window_is_minimized(w)) {
            wnck_window_minimize(w);
        } else {
            if (wnck_window_is_minimized(w)) wnck_window_unminimize(w, ts);
            wnck_window_activate(w, ts);
        }
        return;
    }

    hikmah_hide_popups_except(sh, "prev");
    sh->pending_hover_btn = btn;
    snprintf(sh->pending_hover_key, sizeof(sh->pending_hover_key), "%.127s", key);
    show_preview_for_group(sh, key, btn);
}

static void on_ctx_switch_win(GtkWidget *mi, gpointer data) {
    (void)data;
    WnckWindow *w = (WnckWindow *)g_object_get_data(G_OBJECT(mi), "wnck-win");
    if (!w) return;
    guint32 ts = gtk_get_current_event_time();
    if (wnck_window_is_minimized(w)) wnck_window_unminimize(w, ts);
    wnck_window_activate(w, ts);
}

static void on_ctx_new_window(GtkWidget *mi, gpointer data) {
    (void)data;
    const char *cmd = (const char *)g_object_get_data(G_OBJECT(mi), "exec-cmd");
    if (cmd && cmd[0]) hikmah_spawn_detached(cmd);
}

static void on_ctx_pin_toggle(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *key = (const char *)g_object_get_data(G_OBJECT(mi), "grp-key");
    if (key) hikmah_toggle_taskbar_pin(sh, key);
}

static void on_ctx_close_all(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *key = (const char *)g_object_get_data(G_OBJECT(mi), "grp-key");
    TaskGroup *g = key ? find_group_by_key(sh, key) : NULL;
    if (!g) return;
    guint32 ts = gtk_get_current_event_time();
    for (int i = 0; i < g->win_count; i++) wnck_window_close(g->wins[i], ts);
}

static void on_ctx_end_task(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *key = (const char *)g_object_get_data(G_OBJECT(mi), "grp-key");
    TaskGroup *g = key ? find_group_by_key(sh, key) : NULL;
    if (!g) return;

    pid_t self_pid = getpid();
    int killed_pids[MAX_GROUP_WINS];
    int kp = 0;
    for (int i = 0; i < g->win_count; i++) {
        int pid = wnck_window_get_pid(g->wins[i]);
        if (pid <= 1 || (pid_t)pid == self_pid) {
            wnck_window_close(g->wins[i], gtk_get_current_event_time());
            continue;
        }
        bool seen = false;
        for (int j = 0; j < kp; j++) if (killed_pids[j] == pid) seen = true;
        if (!seen && kp < MAX_GROUP_WINS) {
            killed_pids[kp++] = pid;
            kill((pid_t)pid, SIGTERM);
        }
    }
    for (int j = 0; j < kp; j++) {
        char cmd[96];
        snprintf(cmd, sizeof(cmd), "sleep 0.4; kill -9 %d 2>/dev/null || true", killed_pids[j]);
        hikmah_spawn_detached(cmd);
    }
}

static gboolean on_dock_btn_press(GtkWidget *btn, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *key = (const char *)g_object_get_data(G_OBJECT(btn), "grp-key");
    if (!key) return FALSE;

    if (ev->button == 1) {
        sh->drag_pressed = true;
        sh->drag_active = false;
        sh->drag_just_finished = false;
        sh->drag_start_x = ev->x_root;
        sh->drag_btn = btn;
        sh->drag_slot_idx = -1;
        sh->drag_orig_slot_x = 0.0;
        for (int i = 0; i < sh->dock_slot_count; i++) {
            if (sh->dock_slots[i].btn == btn) {
                sh->drag_slot_idx = i;
                sh->drag_orig_slot_x = sh->dock_slots[i].cur_x;
                break;
            }
        }
        snprintf(sh->drag_key, sizeof(sh->drag_key), "%.127s", key);
        return FALSE;
    }
    if (ev->button != 3) return FALSE;

    TaskGroup *g = find_group_by_key(sh, key);
    if (!g) return FALSE;

    hide_preview_popup(sh);
    GtkWidget *menu = gtk_menu_new();

    if (g->win_count > 0) {
        for (int i = 0; i < g->win_count; i++) {
            const char *wn = wnck_window_get_name(g->wins[i]);
            char lbl[96];
            snprintf(lbl, sizeof(lbl), "•  %.72s", (wn && wn[0]) ? wn : g->display_name);
            GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
            g_object_set_data(G_OBJECT(mi), "wnck-win", g->wins[i]);
            g_signal_connect(mi, "activate", G_CALLBACK(on_ctx_switch_win), sh);
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
        }
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    }

    if (g->exec_cmd[0]) {
        char new_lbl[160];
        snprintf(new_lbl, sizeof(new_lbl), "%s (New Window)", g->display_name);
        GtkWidget *mi_new = gtk_menu_item_new_with_label(new_lbl);
        g_object_set_data_full(G_OBJECT(mi_new), "exec-cmd", g_strdup(g->exec_cmd), g_free);
        g_signal_connect(mi_new, "activate", G_CALLBACK(on_ctx_new_window), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_new);
    }

    GtkWidget *mi_pin = gtk_menu_item_new_with_label(g->pinned ? "Unpin from Taskbar" : "Pin to Taskbar");
    g_object_set_data_full(G_OBJECT(mi_pin), "grp-key", g_strdup(g->key), g_free);
    g_signal_connect(mi_pin, "activate", G_CALLBACK(on_ctx_pin_toggle), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_pin);

    if (g->win_count > 0) {
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

        GtkWidget *mi_ca = gtk_menu_item_new_with_label(g->win_count > 1 ? "Close All Windows" : "Close Window");
        g_object_set_data_full(G_OBJECT(mi_ca), "grp-key", g_strdup(g->key), g_free);
        g_signal_connect(mi_ca, "activate", G_CALLBACK(on_ctx_close_all), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_ca);

        GtkWidget *mi_et = gtk_menu_item_new_with_label("End Task (Kill Process)");
        g_object_set_data_full(G_OBJECT(mi_et), "grp-key", g_strdup(g->key), g_free);
        g_signal_connect(mi_et, "activate", G_CALLBACK(on_ctx_end_task), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_et);
    }

    g_signal_connect(menu, "deactivate", G_CALLBACK(on_generic_menu_deactivate), NULL);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
    return TRUE;
}

/* ==================== TASKBAR OVERFLOW ARROW & POPUP WINDOW ==================== */
static void place_overflow_flush(HikmahShell *sh, int aw, int ah) {
    int bh = hikmah_effective_bar_h(sh);
    int ox = sh->mon_x + sh->mon_w - aw - 8;
    if (sh->overflow_btn && gtk_widget_get_window(sh->overflow_btn)) {
        GdkRectangle alloc;
        int wx = 0, wy = 0;
        gtk_widget_get_allocation(sh->overflow_btn, &alloc);
        gdk_window_get_origin(gtk_widget_get_window(sh->overflow_btn), &wx, &wy);
        ox = wx + alloc.x + (alloc.width / 2) - (aw / 2);
    }
    if (ox < sh->mon_x + 4) ox = sh->mon_x + 4;
    if (ox + aw > sh->mon_x + sh->mon_w - 4) ox = sh->mon_x + sh->mon_w - aw - 4;
    int oy = sh->mon_y + sh->mon_h - bh - ah;
    if (oy < sh->mon_y) oy = sh->mon_y;
    gtk_window_move(GTK_WINDOW(sh->overflow_win), ox, oy);
}

static void on_ov_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->overflow_win)) return;
    if (alloc->width != sh->ov_last_w || alloc->height != sh->ov_last_h) {
        sh->ov_last_w = alloc->width;
        sh->ov_last_h = alloc->height;
        place_overflow_flush(sh, alloc->width, alloc->height);
    }
}

static gboolean ov_post_show_idle(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->overflow_win && gtk_widget_get_visible(sh->overflow_win)) {
        int aw = 0, ah = 0;
        gtk_window_get_size(GTK_WINDOW(sh->overflow_win), &aw, &ah);
        if (aw > 0 && ah > 0) place_overflow_flush(sh, aw, ah);
    }
    return G_SOURCE_REMOVE;
}

static void hide_overflow_popup(HikmahShell *sh) {
    if (sh->overflow_focus_hide_timer) {
        g_source_remove(sh->overflow_focus_hide_timer);
        sh->overflow_focus_hide_timer = 0;
    }
    sh->overflow_ctx_open = false;
    sh->ov_last_w = 0;
    sh->ov_last_h = 0;
    if (sh->overflow_win && gtk_widget_get_visible(sh->overflow_win)) {
        gtk_widget_hide(sh->overflow_win);
        sh->last_overflow_close_us = g_get_monotonic_time();
    }
    if (sh->overflow_btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->overflow_btn), "active");
    }
}

static gboolean ov_check_inactive_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->overflow_focus_hide_timer = 0;
    if (sh->overflow_ctx_open || !sh->overflow_win || !gtk_widget_get_visible(sh->overflow_win))
        return G_SOURCE_REMOVE;
    if ((g_get_monotonic_time() - sh->overflow_opened_us) < 260000) return G_SOURCE_REMOVE;
    if (!gtk_window_is_active(GTK_WINDOW(sh->overflow_win)) &&
        !gtk_window_has_toplevel_focus(GTK_WINDOW(sh->overflow_win))) {
        hide_overflow_popup(sh);
    }
    return G_SOURCE_REMOVE;
}

static void on_ov_notify_is_active(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)obj; (void)pspec;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->overflow_ctx_open || !gtk_widget_get_visible(sh->overflow_win)) return;
    if (!gtk_window_is_active(GTK_WINDOW(sh->overflow_win))) {
        if (sh->overflow_focus_hide_timer) g_source_remove(sh->overflow_focus_hide_timer);
        sh->overflow_focus_hide_timer = g_timeout_add(110, ov_check_inactive_cb, sh);
    } else if (sh->overflow_focus_hide_timer) {
        g_source_remove(sh->overflow_focus_hide_timer);
        sh->overflow_focus_hide_timer = 0;
    }
}

static gboolean on_ov_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    if (ev->keyval == GDK_KEY_Escape) { hide_overflow_popup((HikmahShell *)data); return TRUE; }
    return FALSE;
}

static void on_ov_ctx_deactivate(GtkWidget *menu, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->overflow_ctx_open = false;
    hikmah_destroy_menu_deferred(menu);
    if (sh->overflow_win && gtk_widget_get_visible(sh->overflow_win)) {
        gtk_window_present_with_time(GTK_WINDOW(sh->overflow_win), GDK_CURRENT_TIME);
    }
}

static void on_ov_item_clicked(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *key = (const char *)g_object_get_data(G_OBJECT(btn), "grp-key");
    hide_overflow_popup(sh);
    if (!key) return;

    TaskGroup *g = find_group_by_key(sh, key);
    if (!g) return;
    if (g->win_count == 0) {
        if (g->exec_cmd[0]) {
            hikmah_startmenu_record_launch(sh, g->key);
            hikmah_spawn_detached(g->exec_cmd);
        }
        return;
    }
    guint32 ts = gtk_get_current_event_time();
    WnckWindow *w = g->wins[0];
    WnckWindow *act = wnck_screen_get_active_window(sh->wnck_screen);
    if (g->win_count == 1 && w == act && !wnck_window_is_minimized(w)) {
        wnck_window_minimize(w);
    } else {
        /* Pick first non-active window if multiple, or unminimize/activate */
        if (g->win_count > 1 && w == act) w = g->wins[1];
        if (wnck_window_is_minimized(w)) wnck_window_unminimize(w, ts);
        wnck_window_activate(w, ts);
    }
}

static gboolean on_ov_item_rclick(GtkWidget *btn, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->button != 3) return FALSE;
    const char *key = (const char *)g_object_get_data(G_OBJECT(btn), "grp-key");
    TaskGroup *g = key ? find_group_by_key(sh, key) : NULL;
    if (!g) return FALSE;

    GtkWidget *menu = gtk_menu_new();
    if (g->win_count > 0) {
        for (int i = 0; i < g->win_count; i++) {
            const char *wn = wnck_window_get_name(g->wins[i]);
            char lbl[96];
            snprintf(lbl, sizeof(lbl), "•  %.72s", (wn && wn[0]) ? wn : g->display_name);
            GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
            g_object_set_data(G_OBJECT(mi), "wnck-win", g->wins[i]);
            g_signal_connect(mi, "activate", G_CALLBACK(on_ctx_switch_win), sh);
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
        }
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    }
    if (g->exec_cmd[0]) {
        char new_lbl[160];
        snprintf(new_lbl, sizeof(new_lbl), "%s (New Window)", g->display_name);
        GtkWidget *mi_new = gtk_menu_item_new_with_label(new_lbl);
        g_object_set_data_full(G_OBJECT(mi_new), "exec-cmd", g_strdup(g->exec_cmd), g_free);
        g_signal_connect(mi_new, "activate", G_CALLBACK(on_ctx_new_window), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_new);
    }
    GtkWidget *mi_pin = gtk_menu_item_new_with_label(g->pinned ? "Unpin from Taskbar" : "Pin to Taskbar");
    g_object_set_data_full(G_OBJECT(mi_pin), "grp-key", g_strdup(g->key), g_free);
    g_signal_connect(mi_pin, "activate", G_CALLBACK(on_ctx_pin_toggle), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_pin);

    if (g->win_count > 0) {
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        GtkWidget *mi_ca = gtk_menu_item_new_with_label(g->win_count > 1 ? "Close All Windows" : "Close Window");
        g_object_set_data_full(G_OBJECT(mi_ca), "grp-key", g_strdup(g->key), g_free);
        g_signal_connect(mi_ca, "activate", G_CALLBACK(on_ctx_close_all), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_ca);

        GtkWidget *mi_et = gtk_menu_item_new_with_label("End Task (Kill Process)");
        g_object_set_data_full(G_OBJECT(mi_et), "grp-key", g_strdup(g->key), g_free);
        g_signal_connect(mi_et, "activate", G_CALLBACK(on_ctx_end_task), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_et);
    }

    sh->overflow_ctx_open = true;
    g_signal_connect(menu, "deactivate", G_CALLBACK(on_ov_ctx_deactivate), sh);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
    return TRUE;
}

static void populate_overflow_popup(HikmahShell *sh) {
    if (!sh->overflow_box) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(sh->overflow_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    int ov_cnt = sh->group_count - sh->overflow_start_idx;
    if (ov_cnt <= 0) {
        hide_overflow_popup(sh);
        return;
    }

    char hbuf[48];
    snprintf(hbuf, sizeof(hbuf), "More Apps (%d)", ov_cnt);
    if (sh->overflow_hdr_lbl) gtk_label_set_text(GTK_LABEL(sh->overflow_hdr_lbl), hbuf);

    for (int i = sh->overflow_start_idx; i < sh->group_count; i++) {
        TaskGroup *g = &sh->groups[i];
        GtkWidget *btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(btn, FALSE);
        GtkStyleContext *sc = gtk_widget_get_style_context(btn);
        gtk_style_context_add_class(sc, "ov-row-btn");
        if (g->win_count > 0) {
            gtk_style_context_add_class(sc, g->has_active ? "active" : "running");
        }

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *ic = NULL;
        if (hikmah_find_app_by_id(sh, g->key) != NULL) {
            ic = hikmah_make_icon(g->icon_name, 20);
        } else if (g->win_count > 0) {
            GdkPixbuf *wpb = wnck_window_get_icon(g->wins[0]);
            if (wpb) {
                GdkPixbuf *sp = gdk_pixbuf_scale_simple(wpb, 20, 20, GDK_INTERP_BILINEAR);
                ic = gtk_image_new_from_pixbuf(sp ? sp : wpb);
                if (sp) g_object_unref(sp);
            }
        }
        if (!ic) ic = hikmah_make_icon(g->icon_name, 20);

        GtkWidget *lbl = gtk_label_new(g->display_name);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);

        if (g->win_count > 1) {
            char cb[16];
            snprintf(cb, sizeof(cb), "(%d)", g->win_count);
            GtkWidget *cl = gtk_label_new(cb);
            gtk_style_context_add_class(gtk_widget_get_style_context(cl), "dock-count");
            gtk_box_pack_end(GTK_BOX(row), cl, FALSE, FALSE, 0);
        }
        gtk_container_add(GTK_CONTAINER(btn), row);

        g_object_set_data_full(G_OBJECT(btn), "grp-key", g_strdup(g->key), g_free);
        g_signal_connect(btn, "clicked",            G_CALLBACK(on_ov_item_clicked), sh);
        g_signal_connect(btn, "button-press-event", G_CALLBACK(on_ov_item_rclick), sh);
        gtk_box_pack_start(GTK_BOX(sh->overflow_box), btn, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(sh->overflow_box);
}

static void on_overflow_btn_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    if (gtk_widget_get_visible(sh->overflow_win)) {
        hide_overflow_popup(sh);
        return;
    }
    if ((g_get_monotonic_time() - sh->last_overflow_close_us) < 220000) return;
    if (sh->overflow_start_idx >= sh->group_count) return;

    hikmah_hide_popups_except(sh, "overflow");
    sh->overflow_opened_us = g_get_monotonic_time();
    populate_overflow_popup(sh);

    int ov_cnt = sh->group_count - sh->overflow_start_idx;
    int ow = 236;
    int oh = ov_cnt * 36 + 44;
    if (oh > 360) oh = 360;
    if (oh < 84)  oh = 84;

    sh->ov_last_w = 0;
    sh->ov_last_h = 0;
    gtk_widget_set_size_request(sh->overflow_win, ow, oh);
    gtk_window_resize(GTK_WINDOW(sh->overflow_win), ow, oh);
    place_overflow_flush(sh, ow, oh);
    gtk_widget_show_all(sh->overflow_win);
    g_idle_add(ov_post_show_idle, sh);
    gtk_window_present_with_time(GTK_WINDOW(sh->overflow_win), GDK_CURRENT_TIME);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->overflow_btn), "active");
}

static void build_overflow_popup(HikmahShell *sh) {
    sh->overflow_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->overflow_win, "hikmah-overflow-popup");
    gtk_window_set_decorated(GTK_WINDOW(sh->overflow_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->overflow_win), GDK_WINDOW_TYPE_HINT_NORMAL);
    gtk_window_set_gravity(GTK_WINDOW(sh->overflow_win), GDK_GRAVITY_NORTH_WEST);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->overflow_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->overflow_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->overflow_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->overflow_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->overflow_win));

    g_signal_connect(sh->overflow_win, "notify::is-active", G_CALLBACK(on_ov_notify_is_active), sh);
    g_signal_connect(sh->overflow_win, "key-press-event",   G_CALLBACK(on_ov_key), sh);
    g_signal_connect(sh->overflow_win, "size-allocate",     G_CALLBACK(on_ov_size_allocate), sh);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_set_border_width(GTK_CONTAINER(root), 6);
    gtk_container_add(GTK_CONTAINER(sh->overflow_win), root);

    sh->overflow_hdr_lbl = gtk_label_new("More Apps");
    gtk_label_set_xalign(GTK_LABEL(sh->overflow_hdr_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->overflow_hdr_lbl), "ov-hdr");
    gtk_box_pack_start(GTK_BOX(root), sh->overflow_hdr_lbl, FALSE, FALSE, 0);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_style_context_add_class(gtk_widget_get_style_context(scroll), "ov-list-pane");
    sh->overflow_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_container_add(GTK_CONTAINER(scroll), sh->overflow_box);
    gtk_box_pack_start(GTK_BOX(root), scroll, TRUE, TRUE, 0);
}

static void hikmah_rebuild_dock_now(HikmahShell *sh) {
    if (!sh->dock_box || sh->drag_active) return;

    if (sh->preview_show_timer) { g_source_remove(sh->preview_show_timer); sh->preview_show_timer = 0; }
    sh->pending_hover_btn = NULL;
    sh->pending_hover_key[0] = 0;

    TaskGroup temp[MAX_GROUPS];
    int tcnt = 0;

    for (int i = 0; i < sh->tb_pin_count && tcnt < MAX_GROUPS; i++) {
        TaskGroup *g = &temp[tcnt++];
        memset(g, 0, sizeof(*g));
        snprintf(g->key, sizeof(g->key), "%.127s", sh->tb_pins[i]);
        g->pinned = true;
        g->all_minimized = true;
        const AppEntry *ae = hikmah_find_app_by_id(sh, g->key);
        if (ae) {
            snprintf(g->display_name, sizeof(g->display_name), "%.127s", ae->name);
            snprintf(g->exec_cmd,     sizeof(g->exec_cmd),     "%.511s", ae->exec);
            snprintf(g->icon_name,    sizeof(g->icon_name),    "%.127s", ae->icon);
        } else if (strcasecmp(g->key, "thunar") == 0) {
            snprintf(g->display_name, sizeof(g->display_name), "Thunar File Manager");
            snprintf(g->exec_cmd,     sizeof(g->exec_cmd),     "/usr/bin/thunar");
            snprintf(g->icon_name,    sizeof(g->icon_name),    "system-file-manager");
        } else {
            snprintf(g->display_name, sizeof(g->display_name), "%.127s", g->key);
            snprintf(g->exec_cmd,     sizeof(g->exec_cmd),     "%.127s", g->key);
            snprintf(g->icon_name,    sizeof(g->icon_name),    "%.127s", g->key);
        }
        ensure_in_order(sh, g->key);
    }

    WnckWindow *active = sh->wnck_screen ? wnck_screen_get_active_window(sh->wnck_screen) : NULL;
    GList *wins = sh->wnck_screen ? wnck_screen_get_windows(sh->wnck_screen) : NULL;

    for (GList *l = wins; l != NULL; l = l->next) {
        WnckWindow *w = (WnckWindow *)l->data;
        if (wnck_window_is_skip_tasklist(w)) continue;
        WnckWindowType wt = wnck_window_get_window_type(w);
        if (wt == WNCK_WINDOW_DESKTOP || wt == WNCK_WINDOW_DOCK) continue;

        const AppEntry *ae = match_window_to_app(sh, w);
        char gkey[128] = "";
        if (ae) {
            snprintf(gkey, sizeof(gkey), "%.127s", ae->id);
        } else {
            const char *cls = wnck_window_get_class_group_name(w);
            if (!cls || !cls[0]) cls = wnck_window_get_class_instance_name(w);
            if (!cls || !cls[0]) cls = "window";
            str_tolower_copy(gkey, sizeof(gkey), cls);
        }

        TaskGroup *g = NULL;
        for (int i = 0; i < tcnt; i++) {
            if (strcasecmp(temp[i].key, gkey) == 0) { g = &temp[i]; break; }
        }
        if (!g && tcnt < MAX_GROUPS) {
            g = &temp[tcnt++];
            memset(g, 0, sizeof(*g));
            snprintf(g->key, sizeof(g->key), "%.127s", gkey);
            g->pinned = hikmah_is_taskbar_pinned(sh, gkey);
            g->all_minimized = true;
            if (ae) {
                snprintf(g->display_name, sizeof(g->display_name), "%.127s", ae->name);
                snprintf(g->exec_cmd,     sizeof(g->exec_cmd),     "%.511s", ae->exec);
                snprintf(g->icon_name,    sizeof(g->icon_name),    "%.127s", ae->icon);
            } else {
                const char *wn = wnck_window_get_name(w);
                snprintf(g->display_name, sizeof(g->display_name), "%.127s", (wn && wn[0]) ? wn : gkey);
                snprintf(g->exec_cmd, sizeof(g->exec_cmd), "%.127s", gkey);
                snprintf(g->icon_name, sizeof(g->icon_name), "%.127s", gkey);
            }
            ensure_in_order(sh, g->key);
        }

        if (g && g->win_count < MAX_GROUP_WINS) {
            g->wins[g->win_count++] = w;
            if (!wnck_window_is_minimized(w)) g->all_minimized = false;
            if (w == active && !wnck_window_is_minimized(w)) g->has_active = true;
        }
    }

    sh->group_count = 0;
    for (int oi = 0; oi < sh->group_order_count && sh->group_count < MAX_GROUPS; oi++) {
        for (int ti = 0; ti < tcnt; ti++) {
            if (strcasecmp(temp[ti].key, sh->group_order[oi]) == 0) {
                sh->groups[sh->group_count++] = temp[ti];
                break;
            }
        }
    }

    char prev_keys[MAX_GROUPS][128];
    double prev_xs[MAX_GROUPS];
    int prev_cnt = sh->dock_slot_count;
    for (int i = 0; i < prev_cnt; i++) {
        snprintf(prev_keys[i], 128, "%.127s", sh->dock_slots[i].key);
        prev_xs[i] = sh->dock_slots[i].cur_x;
    }
    sh->dock_slot_count = 0;

    GList *old = gtk_container_get_children(GTK_CONTAINER(sh->dock_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    /* Compute how many compact dock icons fit cleanly before showing Overflow Arrow (▴) */
    int start_w = sh->start_btn ? gtk_widget_get_allocated_width(sh->start_btn) : 0;
    if (start_w < 24) start_w = sh->bar_h + 6;
    int tray_w = sh->tray_box ? gtk_widget_get_allocated_width(sh->tray_box) : 0;
    if (tray_w < 60) tray_w = 124;
    int avail_w = sh->mon_w - start_w - tray_w - 14;
    if (avail_w < 80) avail_w = 80;

    int base_slot = (sh->icon_px + 16) + DOCK_SLOT_GAP;
    int total_need = 0;
    for (int i = 0; i < sh->group_count; i++) {
        total_need += (sh->groups[i].win_count > 1) ? (base_slot + 11) : base_slot;
    }

    int visible_count = sh->group_count;
    if (total_need > avail_w) {
        int lim = avail_w - 34; /* Reserve space for the ▴ overflow arrow button */
        int used = 0;
        visible_count = 0;
        for (int i = 0; i < sh->group_count; i++) {
            int sw = (sh->groups[i].win_count > 1) ? (base_slot + 11) : base_slot;
            if (visible_count > 0 && (used + sw) > lim) break;
            used += sw;
            visible_count++;
        }
    }
    sh->overflow_start_idx = visible_count;

    if (sh->overflow_btn) {
        int extra = sh->group_count - visible_count;
        if (extra > 0) {
            char tip[48];
            snprintf(tip, sizeof(tip), "%d more app%s", extra, extra == 1 ? "" : "s");
            gtk_widget_set_tooltip_text(sh->overflow_btn, tip);
            gtk_widget_show(sh->overflow_btn);
            if (sh->overflow_win && gtk_widget_get_visible(sh->overflow_win)) {
                populate_overflow_popup(sh);
            }
        } else {
            gtk_widget_hide(sh->overflow_btn);
            hide_overflow_popup(sh);
        }
    }

    int run_x = 0;
    int cur_bh = hikmah_effective_bar_h(sh);
    int btn_h = (cur_bh > 10) ? (cur_bh - 6) : 34;
    bool need_anim = false;
    for (int i = 0; i < visible_count; i++) {
        TaskGroup *g = &sh->groups[i];
        GtkWidget *btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(btn, FALSE);
        /* Only show tooltip for non-running pinned icons (running icons use Live Hover Preview!) */
        if (g->win_count == 0) {
            gtk_widget_set_tooltip_text(btn, g->display_name);
        }
        gtk_widget_add_events(btn,
            GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK |
            GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);

        GtkStyleContext *sc = gtk_widget_get_style_context(btn);
        gtk_style_context_add_class(sc, "dock-btn");
        if (g->win_count > 0) {
            if (g->has_active) gtk_style_context_add_class(sc, "active");
            else if (g->all_minimized) gtk_style_context_add_class(sc, "minimized");
            else gtk_style_context_add_class(sc, "running");
            if (g->win_count > 1) gtk_style_context_add_class(sc, "multi");
        }

        GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
        gtk_widget_set_halign(content, GTK_ALIGN_CENTER);

        GtkWidget *ic = NULL;
        if (hikmah_find_app_by_id(sh, g->key) != NULL) {
            ic = hikmah_make_icon(g->icon_name, sh->icon_px);
        } else if (g->win_count > 0) {
            GdkPixbuf *wpb = wnck_window_get_icon(g->wins[0]);
            if (wpb) {
                GdkPixbuf *sc_pb = gdk_pixbuf_scale_simple(wpb, sh->icon_px, sh->icon_px, GDK_INTERP_BILINEAR);
                ic = gtk_image_new_from_pixbuf(sc_pb ? sc_pb : wpb);
                if (sc_pb) g_object_unref(sc_pb);
            }
        }
        if (!ic) ic = hikmah_make_icon(g->icon_name, sh->icon_px);
        gtk_box_pack_start(GTK_BOX(content), ic, FALSE, FALSE, 0);

        if (g->win_count > 1) {
            char cbuf[16];
            snprintf(cbuf, sizeof(cbuf), "%d", g->win_count);
            GtkWidget *clbl = gtk_label_new(cbuf);
            gtk_style_context_add_class(gtk_widget_get_style_context(clbl), "dock-count");
            gtk_box_pack_start(GTK_BOX(content), clbl, FALSE, FALSE, 0);
        }
        gtk_container_add(GTK_CONTAINER(btn), content);

        g_object_set_data_full(G_OBJECT(btn), "grp-key", g_strdup(g->key), g_free);
        g_signal_connect(btn, "clicked",              G_CALLBACK(on_dock_btn_clicked), sh);
        g_signal_connect(btn, "button-press-event",   G_CALLBACK(on_dock_btn_press), sh);
        g_signal_connect(btn, "motion-notify-event",  G_CALLBACK(on_dock_btn_motion), sh);
        g_signal_connect(btn, "button-release-event", G_CALLBACK(on_dock_btn_release), sh);
        g_signal_connect(btn, "enter-notify-event",   G_CALLBACK(on_dock_btn_enter), sh);
        g_signal_connect(btn, "leave-notify-event",   G_CALLBACK(on_dock_btn_leave), sh);

        gtk_widget_show_all(btn);
        int min_w = 0, nat_w = 0;
        gtk_widget_get_preferred_width(btn, &min_w, &nat_w);
        int base_w = (g->win_count > 1) ? (sh->icon_px + 28) : (sh->icon_px + 16);
        int btn_w = (nat_w > base_w) ? nat_w : base_w;
        gtk_widget_set_size_request(btn, btn_w, btn_h);

        double start_x = (double)run_x;
        for (int pk = 0; pk < prev_cnt; pk++) {
            if (strcasecmp(prev_keys[pk], g->key) == 0) {
                start_x = prev_xs[pk];
                break;
            }
        }
        if (fabs(start_x - (double)run_x) > 0.6) need_anim = true;

        DockAnimSlot *sl = &sh->dock_slots[sh->dock_slot_count++];
        memset(sl, 0, sizeof(*sl));
        snprintf(sl->key, sizeof(sl->key), "%.127s", g->key);
        sl->btn = btn;
        sl->cur_x = start_x;
        sl->target_x = (double)run_x;
        sl->width = btn_w;

        gtk_fixed_put(GTK_FIXED(sh->dock_box), btn, (int)lround(start_x), 0);
        run_x += btn_w + DOCK_SLOT_GAP;
    }

    gtk_widget_set_size_request(sh->dock_box, run_x > 2 ? run_x : 2, btn_h);
    gtk_widget_show_all(sh->dock_box);
    if (need_anim) dock_ensure_anim_running(sh);
}

static gboolean rebuild_dock_idle_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->rebuild_idle_id = 0;
    hikmah_rebuild_dock_now(sh);
    return G_SOURCE_REMOVE;
}

void hikmah_schedule_rebuild_dock(HikmahShell *sh) {
    if (sh->rebuild_idle_id == 0) {
        sh->rebuild_idle_id = g_idle_add(rebuild_dock_idle_cb, sh);
    }
}

/* ==================== FLUSH CALENDAR + NOTIFICATION CENTER ==================== */
static void place_cal_flush(HikmahShell *sh, int aw, int ah) {
    int bh = hikmah_effective_bar_h(sh);
    int cx = sh->mon_x + sh->mon_w - aw;
    int cy = sh->mon_y + sh->mon_h - bh - ah;
    if (cx < sh->mon_x) cx = sh->mon_x;
    if (cy < sh->mon_y) cy = sh->mon_y;
    gtk_window_move(GTK_WINDOW(sh->cal_win), cx, cy);
}

static void on_cal_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->cal_win)) return;
    if (alloc->width != sh->cal_last_placed_w || alloc->height != sh->cal_last_placed_h) {
        sh->cal_last_placed_w = alloc->width;
        sh->cal_last_placed_h = alloc->height;
        place_cal_flush(sh, alloc->width, alloc->height);
    }
}

static gboolean cal_post_show_place_idle(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cal_win && gtk_widget_get_visible(sh->cal_win)) {
        int aw = 0, ah = 0;
        gtk_window_get_size(GTK_WINDOW(sh->cal_win), &aw, &ah);
        if (aw > 0 && ah > 0) place_cal_flush(sh, aw, ah);
    }
    return G_SOURCE_REMOVE;
}

static void update_notif_badge(HikmahShell *sh) {
    if (!sh->notif_badge_lbl) return;
    if (sh->notif_count > 0 && !sh->dnd_enabled) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", sh->notif_count);
        gtk_label_set_text(GTK_LABEL(sh->notif_badge_lbl), buf);
        gtk_widget_show_all(sh->notif_badge_lbl);
    } else {
        gtk_widget_hide(sh->notif_badge_lbl);
    }
}

static void on_notif_dismiss(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    guint32 nid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(btn), "nid"));
    for (int i = 0; i < sh->notif_count; i++) {
        if (sh->notifs[i].id == nid) {
            for (int j = i; j + 1 < sh->notif_count; j++) sh->notifs[j] = sh->notifs[j + 1];
            sh->notif_count--;
            break;
        }
    }
    rebuild_notif_list_ui(sh);
    if (sh->dnd_enabled) toast_hide_all(sh);
    update_notif_badge(sh);
}

static void on_notif_clear_all(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    sh->notif_count = 0;
    rebuild_notif_list_ui(sh);
    if (sh->dnd_enabled) toast_hide_all(sh);
    update_notif_badge(sh);
}

static gboolean on_dnd_state_set(GtkSwitch *sw, gboolean state, gpointer data) {
    (void)sw;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_updating_ui) return FALSE;
    sh->dnd_enabled = (state != FALSE);
    hikmah_save_config(sh);
    update_notif_badge(sh);
    hikmah_cc_refresh_all(sh);
    return FALSE;
}

static void rebuild_notif_list_ui(HikmahShell *sh) {
    if (!sh->notif_list_box) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(sh->notif_list_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    if (sh->notif_count == 0) {
        GtkWidget *empty = gtk_label_new("No Notifications");
        gtk_style_context_add_class(gtk_widget_get_style_context(empty), "notif-body");
        gtk_widget_set_halign(empty, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(sh->notif_list_box), empty, TRUE, TRUE, 24);
    } else {
        for (int i = sh->notif_count - 1; i >= 0; i--) {
            NotifItem *ni = &sh->notifs[i];
            GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
            gtk_style_context_add_class(gtk_widget_get_style_context(card), "notif-card");

            GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
            char htxt[180];
            snprintf(htxt, sizeof(htxt), "%s  •  %s", ni->app_name[0] ? ni->app_name : "System", ni->time_str);
            GtkWidget *hlbl = gtk_label_new(htxt);
            gtk_label_set_xalign(GTK_LABEL(hlbl), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(hlbl), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(hlbl), "notif-hdr");

            GtkWidget *xbtn = gtk_button_new_with_label("×");
            gtk_button_set_relief(GTK_BUTTON(xbtn), GTK_RELIEF_NONE);
            gtk_widget_set_can_focus(xbtn, FALSE);
            gtk_style_context_add_class(gtk_widget_get_style_context(xbtn), "prev-close");
            g_object_set_data(G_OBJECT(xbtn), "nid", GUINT_TO_POINTER(ni->id));
            g_signal_connect(xbtn, "clicked", G_CALLBACK(on_notif_dismiss), sh);

            gtk_box_pack_start(GTK_BOX(top), hlbl, TRUE, TRUE, 0);
            gtk_box_pack_end(GTK_BOX(top), xbtn, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(card), top, FALSE, FALSE, 0);

            if (ni->summary[0]) {
                GtkWidget *slbl = gtk_label_new(ni->summary);
                gtk_label_set_xalign(GTK_LABEL(slbl), 0.0f);
                gtk_label_set_line_wrap(GTK_LABEL(slbl), TRUE);
                gtk_style_context_add_class(gtk_widget_get_style_context(slbl), "notif-hdr");
                gtk_box_pack_start(GTK_BOX(card), slbl, FALSE, FALSE, 0);
            }
            if (ni->body[0]) {
                GtkWidget *blbl = gtk_label_new(ni->body);
                gtk_label_set_xalign(GTK_LABEL(blbl), 0.0f);
                gtk_label_set_line_wrap(GTK_LABEL(blbl), TRUE);
                gtk_style_context_add_class(gtk_widget_get_style_context(blbl), "notif-body");
                gtk_box_pack_start(GTK_BOX(card), blbl, FALSE, FALSE, 0);
            }
            gtk_box_pack_start(GTK_BOX(sh->notif_list_box), card, FALSE, FALSE, 0);
        }
    }
    gtk_widget_show_all(sh->notif_list_box);
}


/* ==================== ANDROID-STYLE COMPACT 4-CARD TOAST STACK ==================== */
static void toast_place_flush(HikmahShell *sh, int aw, int ah) {
    int bh = hikmah_effective_bar_h(sh);
    int tx = sh->mon_x + sh->mon_w - aw - 8;
    int ty = sh->mon_y + sh->mon_h - bh - ah - 6;
    if (tx < sh->mon_x + 4) tx = sh->mon_x + 4;
    if (ty < sh->mon_y + 4) ty = sh->mon_y + 4;
    gtk_window_move(GTK_WINDOW(sh->toast_win), tx, ty);
}

static void on_toast_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (!sh->toast_win || !gtk_widget_get_visible(sh->toast_win)) return;
    if (alloc->width != sh->toast_last_w || alloc->height != sh->toast_last_h) {
        sh->toast_last_w = alloc->width;
        sh->toast_last_h = alloc->height;
        toast_place_flush(sh, alloc->width, alloc->height);
    }
}

static gboolean toast_post_show_idle(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->toast_win && gtk_widget_get_visible(sh->toast_win)) {
        int aw = 0, ah = 0;
        gtk_window_get_size(GTK_WINDOW(sh->toast_win), &aw, &ah);
        if (aw > 0 && ah > 0) toast_place_flush(sh, aw, ah);
    }
    return G_SOURCE_REMOVE;
}

static void toast_rebuild_ui(HikmahShell *sh);

static void toast_dismiss_index(HikmahShell *sh, int idx) {
    if (idx < 0 || idx >= sh->toast_count) return;
    if (sh->toasts[idx].expire_timer) {
        g_source_remove(sh->toasts[idx].expire_timer);
        sh->toasts[idx].expire_timer = 0;
    }
    for (int j = idx; j + 1 < sh->toast_count; j++) sh->toasts[j] = sh->toasts[j + 1];
    sh->toast_count--;
    toast_rebuild_ui(sh);
}

static void toast_dismiss_by_id(HikmahShell *sh, guint32 nid) {
    for (int i = 0; i < sh->toast_count; i++) {
        if (sh->toasts[i].id == nid) {
            toast_dismiss_index(sh, i);
            return;
        }
    }
}

static void toast_hide_all(HikmahShell *sh) {
    for (int i = 0; i < sh->toast_count; i++) {
        if (sh->toasts[i].expire_timer) {
            g_source_remove(sh->toasts[i].expire_timer);
            sh->toasts[i].expire_timer = 0;
        }
    }
    sh->toast_count = 0;
    sh->toast_last_w = 0;
    sh->toast_last_h = 0;
    if (sh->toast_win && gtk_widget_get_visible(sh->toast_win)) {
        gtk_widget_hide(sh->toast_win);
    }
}

typedef struct {
    HikmahShell *sh;
    guint32 nid;
} ToastExpireCtx;

static gboolean toast_expire_cb(gpointer data) {
    ToastExpireCtx *ctx = (ToastExpireCtx *)data;
    HikmahShell *sh = ctx->sh;
    guint32 nid = ctx->nid;
    g_free(ctx);
    for (int i = 0; i < sh->toast_count; i++) {
        if (sh->toasts[i].id == nid) {
            sh->toasts[i].expire_timer = 0;
            toast_dismiss_index(sh, i);
            break;
        }
    }
    return G_SOURCE_REMOVE;
}

static void toast_open_target(HikmahShell *sh, const char *app_name) {
    /* 1. Try activating a matching open window for the notifying app */
    if (sh->wnck_screen && app_name && app_name[0] &&
        strcasecmp(app_name, "notify-send") != 0 &&
        strcasecmp(app_name, "Hikmah OS") != 0 &&
        strcasecmp(app_name, "System") != 0) {
        GList *wins = wnck_screen_get_windows(sh->wnck_screen);
        for (GList *l = wins; l != NULL; l = l->next) {
            WnckWindow *w = (WnckWindow *)l->data;
            if (wnck_window_is_skip_tasklist(w)) continue;
            const char *cls  = wnck_window_get_class_group_name(w);
            const char *inst = wnck_window_get_class_instance_name(w);
            const char *wn   = wnck_window_get_name(w);
            if ((cls  && strcasestr(cls, app_name))  ||
                (inst && strcasestr(inst, app_name)) ||
                (wn   && strcasestr(wn, app_name))) {
                guint32 ts = gtk_get_current_event_time();
                if (wnck_window_is_minimized(w)) wnck_window_unminimize(w, ts);
                wnck_window_activate(w, ts);
                return;
            }
        }
    }
    /* 2. Otherwise open Notification Center so user sees full notification details */
    if (sh->cal_win && !gtk_widget_get_visible(sh->cal_win)) {
        on_clock_clicked(NULL, sh);
    }
}

static gboolean on_toast_press(GtkWidget *card, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    guint32 nid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(card), "toast-nid"));

    if (ev->button == 3) {
        /* Right-click: HIDE toast only (do NOT open anything; kept in Notification Center!) */
        toast_dismiss_by_id(sh, nid);
        return TRUE;
    }
    if (ev->button == 1) {
        for (int i = 0; i < sh->toast_count; i++) {
            if (sh->toasts[i].id == nid) {
                sh->toasts[i].swiping = true;
                sh->toasts[i].swipe_start_x = ev->x_root;
                break;
            }
        }
        return TRUE;
    }
    return FALSE;
}

static gboolean on_toast_motion(GtkWidget *card, GdkEventMotion *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    guint32 nid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(card), "toast-nid"));
    for (int i = 0; i < sh->toast_count; i++) {
        if (sh->toasts[i].id == nid && sh->toasts[i].swiping) {
            if ((ev->x_root - sh->toasts[i].swipe_start_x) > 42.0) {
                /* Swiped right -> dismiss cleanly without opening! */
                sh->toasts[i].swiping = false;
                toast_dismiss_index(sh, i);
                return TRUE;
            }
            break;
        }
    }
    return FALSE;
}

static gboolean on_toast_release(GtkWidget *card, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->button != 1) return FALSE;
    guint32 nid = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(card), "toast-nid"));
    char app_copy[96] = "";
    bool found = false;
    for (int i = 0; i < sh->toast_count; i++) {
        if (sh->toasts[i].id == nid) {
            found = sh->toasts[i].swiping;
            sh->toasts[i].swiping = false;
            snprintf(app_copy, sizeof(app_copy), "%.95s", sh->toasts[i].app_name);
            break;
        }
    }
    if (found) {
        /* Left-click: HIDE toast AND OPEN app / full Notification Center! */
        toast_dismiss_by_id(sh, nid);
        toast_open_target(sh, app_copy);
        return TRUE;
    }
    return FALSE;
}

static void toast_rebuild_ui(HikmahShell *sh) {
    if (!sh->toast_box || !sh->toast_win) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(sh->toast_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    if (sh->toast_count <= 0) {
        sh->toast_last_w = 0;
        sh->toast_last_h = 0;
        gtk_widget_hide(sh->toast_win);
        return;
    }

    /* Order: index 0 (oldest visible) at TOP -> index toast_count-1 (newest) at BOTTOM above taskbar! */
    for (int i = 0; i < sh->toast_count; i++) {
        ToastItem *ti = &sh->toasts[i];
        GtkWidget *ev = gtk_event_box_new();
        gtk_widget_add_events(ev, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
        gtk_style_context_add_class(gtk_widget_get_style_context(ev), "toast-card");
        gtk_widget_set_size_request(ev, 304, -1);

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_set_margin_start(row, 10);
        gtk_widget_set_margin_end(row, 12);
        gtk_widget_set_margin_top(row, 8);
        gtk_widget_set_margin_bottom(row, 8);
        const char *ic_name = ti->app_icon[0] ? ti->app_icon : "preferences-system-notifications-symbolic";
        GtkWidget *ic = hikmah_make_icon(ic_name, 18);
        gtk_widget_set_valign(ic, GTK_ALIGN_CENTER);

        GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *albl = gtk_label_new(ti->app_name[0] ? ti->app_name : "Notification");
        gtk_label_set_xalign(GTK_LABEL(albl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(albl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(albl), "toast-app");

        GtkWidget *tlbl = gtk_label_new(ti->time_str);
        gtk_style_context_add_class(gtk_widget_get_style_context(tlbl), "toast-time");
        gtk_box_pack_start(GTK_BOX(top), albl, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(top), tlbl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(col), top, FALSE, FALSE, 0);

        if (ti->summary[0]) {
            GtkWidget *sl = gtk_label_new(ti->summary);
            gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(sl), 34);
            gtk_style_context_add_class(gtk_widget_get_style_context(sl), "toast-sum");
            gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
        }
        if (ti->body[0]) {
            GtkWidget *bl = gtk_label_new(ti->body);
            gtk_label_set_xalign(GTK_LABEL(bl), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(bl), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(bl), 36);
            gtk_style_context_add_class(gtk_widget_get_style_context(bl), "toast-body");
            gtk_box_pack_start(GTK_BOX(col), bl, FALSE, FALSE, 0);
        }

        gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(ev), row);

        g_object_set_data(G_OBJECT(ev), "toast-nid", GUINT_TO_POINTER(ti->id));
        g_signal_connect(ev, "button-press-event",   G_CALLBACK(on_toast_press),   sh);
        g_signal_connect(ev, "motion-notify-event",  G_CALLBACK(on_toast_motion),  sh);
        g_signal_connect(ev, "button-release-event", G_CALLBACK(on_toast_release), sh);

        gtk_box_pack_start(GTK_BOX(sh->toast_box), ev, FALSE, FALSE, 0);
    }

    sh->toast_last_w = 0;
    sh->toast_last_h = 0;
    gtk_window_resize(GTK_WINDOW(sh->toast_win), 304, 1);
    gtk_widget_show_all(sh->toast_win);
    int aw = 304, ah = 64;
    gtk_window_get_size(GTK_WINDOW(sh->toast_win), &aw, &ah);
    toast_place_flush(sh, aw, ah);
    g_idle_add(toast_post_show_idle, sh);
}

static void toast_push(HikmahShell *sh, guint32 nid, const char *app_name, const char *app_icon,
                       const char *summary, const char *body, const char *time_str, gint32 timeout_ms) {
    if (sh->dnd_enabled) return;
    /* If Notification Center is already open, user is viewing it live — no duplicate toast */
    if (sh->cal_win && gtk_widget_get_visible(sh->cal_win)) return;

    int ms = 5500;
    if (timeout_ms >= 2000 && timeout_ms <= 12000) ms = timeout_ms;

    /* Replace existing toast if same ID */
    int slot = -1;
    for (int i = 0; i < sh->toast_count; i++) {
        if (sh->toasts[i].id == nid) {
            if (sh->toasts[i].expire_timer) {
                g_source_remove(sh->toasts[i].expire_timer);
                sh->toasts[i].expire_timer = 0;
            }
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        if (sh->toast_count >= MAX_TOASTS) {
            /* Max 4 visible: oldest at index 0 vanishes off top, older shift up, newest enters bottom! */
            if (sh->toasts[0].expire_timer) {
                g_source_remove(sh->toasts[0].expire_timer);
                sh->toasts[0].expire_timer = 0;
            }
            memmove(&sh->toasts[0], &sh->toasts[1], sizeof(ToastItem) * (MAX_TOASTS - 1));
            sh->toast_count = MAX_TOASTS - 1;
        }
        slot = sh->toast_count++;
    }

    ToastItem *ti = &sh->toasts[slot];
    memset(ti, 0, sizeof(*ti));
    ti->id = nid;
    snprintf(ti->app_name, sizeof(ti->app_name), "%.95s",  (app_name && app_name[0]) ? app_name : "System");
    snprintf(ti->app_icon, sizeof(ti->app_icon), "%.127s", (app_icon && app_icon[0]) ? app_icon : "");
    snprintf(ti->summary,  sizeof(ti->summary),  "%.159s", summary  ? summary  : "");
    snprintf(ti->body,     sizeof(ti->body),     "%.319s", body     ? body     : "");
    snprintf(ti->time_str, sizeof(ti->time_str), "%.15s",  time_str ? time_str : "");

    ToastExpireCtx *ctx = g_new0(ToastExpireCtx, 1);
    ctx->sh = sh;
    ctx->nid = nid;
    ti->expire_timer = g_timeout_add((guint)ms, toast_expire_cb, ctx);

    toast_rebuild_ui(sh);
}

static void build_toast_window(HikmahShell *sh) {
    sh->toast_win = gtk_window_new(GTK_WINDOW_POPUP);
    gtk_widget_set_name(sh->toast_win, "hikmah-toast-win");
    {
        GdkScreen *scr = gdk_screen_get_default();
        GdkVisual *vis = scr ? gdk_screen_get_rgba_visual(scr) : NULL;
        if (vis) {
            gtk_widget_set_visual(sh->toast_win, vis);
            gtk_widget_set_app_paintable(sh->toast_win, TRUE);
        }
    }
    gtk_window_set_decorated(GTK_WINDOW(sh->toast_win), FALSE);
    gtk_window_set_gravity(GTK_WINDOW(sh->toast_win), GDK_GRAVITY_NORTH_WEST);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->toast_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->toast_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->toast_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->toast_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->toast_win));
    g_signal_connect(sh->toast_win, "size-allocate", G_CALLBACK(on_toast_size_allocate), sh);

    sh->toast_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_container_add(GTK_CONTAINER(sh->toast_win), sh->toast_box);
}

static const gchar NOTIF_INTROSPECT_XML[] =
    "<node>"
    "  <interface name='org.freedesktop.Notifications'>"
    "    <method name='GetCapabilities'><arg type='as' name='caps' direction='out'/></method>"
    "    <method name='Notify'>"
    "      <arg type='s' name='app_name' direction='in'/>"
    "      <arg type='u' name='replaces_id' direction='in'/>"
    "      <arg type='s' name='app_icon' direction='in'/>"
    "      <arg type='s' name='summary' direction='in'/>"
    "      <arg type='s' name='body' direction='in'/>"
    "      <arg type='as' name='actions' direction='in'/>"
    "      <arg type='a{sv}' name='hints' direction='in'/>"
    "      <arg type='i' name='expire_timeout' direction='in'/>"
    "      <arg type='u' name='id' direction='out'/>"
    "    </method>"
    "    <method name='CloseNotification'><arg type='u' name='id' direction='in'/></method>"
    "    <method name='GetServerInformation'>"
    "      <arg type='s' name='name' direction='out'/>"
    "      <arg type='s' name='vendor' direction='out'/>"
    "      <arg type='s' name='version' direction='out'/>"
    "      <arg type='s' name='spec_version' direction='out'/>"
    "    </method>"
    "  </interface>"
    "</node>";

static void handle_notif_method(GDBusConnection *conn, const gchar *sender, const gchar *obj_path,
                                const gchar *iface, const gchar *method, GVariant *params,
                                GDBusMethodInvocation *inv, gpointer user_data) {
    (void)conn; (void)sender; (void)obj_path; (void)iface;
    HikmahShell *sh = (HikmahShell *)user_data;

    if (strcmp(method, "GetCapabilities") == 0) {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("as"));
        g_variant_builder_add(&b, "s", "body");
        g_dbus_method_invocation_return_value(inv, g_variant_new("(as)", &b));
    } else if (strcmp(method, "GetServerInformation") == 0) {
        g_dbus_method_invocation_return_value(inv,
            g_variant_new("(ssss)", "Hikmah Notification Center", "Hikmah OS", "2.0", "1.2"));
    } else if (strcmp(method, "Notify") == 0) {
        const gchar *app_name = "", *app_icon = "", *summary = "", *body = "";
        guint32 replaces_id = 0;
        gint32 timeout = -1;
        GVariant *actions = NULL, *hints = NULL;
        g_variant_get(params, "(&su&s&s&s@as@a{sv}i)",
                      &app_name, &replaces_id, &app_icon, &summary, &body, &actions, &hints, &timeout);
        if (actions) g_variant_unref(actions);
        if (hints) g_variant_unref(hints);

        guint32 nid = (replaces_id > 0) ? replaces_id : (++sh->next_notif_id);
        if (sh->notif_count >= MAX_NOTIFS) {
            memmove(&sh->notifs[0], &sh->notifs[1], sizeof(NotifItem) * (MAX_NOTIFS - 1));
            sh->notif_count = MAX_NOTIFS - 1;
        }
        NotifItem *ni = &sh->notifs[sh->notif_count++];
        memset(ni, 0, sizeof(*ni));
        ni->id = nid;
        snprintf(ni->app_name, sizeof(ni->app_name), "%.95s", app_name ? app_name : "Hikmah OS");
        snprintf(ni->summary,  sizeof(ni->summary),  "%.159s", summary ? summary : "");
        snprintf(ni->body,     sizeof(ni->body),     "%.319s", body ? body : "");
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (tm) strftime(ni->time_str, sizeof(ni->time_str), "%I:%M %p", tm);

        rebuild_notif_list_ui(sh);
        update_notif_badge(sh);
        toast_push(sh, nid, ni->app_name, app_icon, ni->summary, ni->body, ni->time_str, timeout);
        g_dbus_method_invocation_return_value(inv, g_variant_new("(u)", nid));
    } else if (strcmp(method, "CloseNotification") == 0) {
        g_dbus_method_invocation_return_value(inv, NULL);
    }
}

static const GDBusInterfaceVTable NOTIF_VTABLE = { handle_notif_method, NULL, NULL, { 0 } };

static void on_dbus_acquired(GDBusConnection *conn, const gchar *name, gpointer data) {
    (void)name;
    GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(NOTIF_INTROSPECT_XML, NULL);
    if (info && info->interfaces && info->interfaces[0]) {
        g_dbus_connection_register_object(conn, "/org/freedesktop/Notifications",
                                          info->interfaces[0], &NOTIF_VTABLE, data, NULL, NULL);
    }
    if (info) g_dbus_node_info_unref(info);
}

static void hide_calendar_flyout(HikmahShell *sh) {
    if (sh->cal_focus_hide_timer) {
        g_source_remove(sh->cal_focus_hide_timer);
        sh->cal_focus_hide_timer = 0;
    }
    sh->cal_last_placed_w = 0;
    sh->cal_last_placed_h = 0;
    if (sh->cal_win && gtk_widget_get_visible(sh->cal_win)) {
        gtk_widget_hide(sh->cal_win);
        sh->last_cal_close_us = g_get_monotonic_time();
    }
}

static gboolean cal_focus_hide_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->cal_focus_hide_timer = 0;
    if ((g_get_monotonic_time() - sh->cal_opened_us) < 260000) return G_SOURCE_REMOVE;
    if (sh->cal_win && gtk_widget_get_visible(sh->cal_win) &&
        !gtk_window_is_active(GTK_WINDOW(sh->cal_win)) &&
        !gtk_window_has_toplevel_focus(GTK_WINDOW(sh->cal_win))) {
        hide_calendar_flyout(sh);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_cal_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer data) {
    (void)w; (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cal_focus_hide_timer) g_source_remove(sh->cal_focus_hide_timer);
    sh->cal_focus_hide_timer = g_timeout_add(80, cal_focus_hide_cb, sh);
    return FALSE;
}

static gboolean on_cal_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    if (ev->keyval == GDK_KEY_Escape) { hide_calendar_flyout((HikmahShell *)data); return TRUE; }
    return FALSE;
}

static void on_clock_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    if (gtk_widget_get_visible(sh->cal_win)) { hide_calendar_flyout(sh); return; }
    if ((g_get_monotonic_time() - sh->last_cal_close_us) < 220000) return;

    toast_hide_all(sh);
    hikmah_hide_popups_except(sh, "cal");
    rebuild_notif_list_ui(sh);

    int cw = 520, ch = 296;
    if (cw > sh->mon_w - 8) cw = sh->mon_w - 8;
    sh->cal_opened_us = g_get_monotonic_time();
    sh->cal_last_placed_w = 0;
    sh->cal_last_placed_h = 0;

    gtk_widget_set_size_request(sh->cal_win, cw, ch);
    gtk_window_resize(GTK_WINDOW(sh->cal_win), cw, ch);
    place_cal_flush(sh, cw, ch);
    gtk_widget_show_all(sh->cal_win);
    g_idle_add(cal_post_show_place_idle, sh);
    gtk_window_present_with_time(GTK_WINDOW(sh->cal_win), gtk_get_current_event_time());
}

static gboolean update_clock_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (!tm) return G_SOURCE_CONTINUE;

    char tbuf[32], dbuf[32], big_t[32], big_d[64];
    strftime(tbuf, sizeof(tbuf), "%I:%M %p", tm);
    if (tbuf[0] == '0') memmove(tbuf, tbuf + 1, strlen(tbuf));
    strftime(dbuf, sizeof(dbuf), "%d-%m-%Y", tm);
    strftime(big_t, sizeof(big_t), "%I:%M:%S %p", tm);
    if (big_t[0] == '0') memmove(big_t, big_t + 1, strlen(big_t));
    strftime(big_d, sizeof(big_d), "%A, %d %B %Y", tm);

    gtk_label_set_text(GTK_LABEL(sh->clk_time_lbl), tbuf);
    gtk_label_set_text(GTK_LABEL(sh->clk_date_lbl), dbuf);
    if (sh->cal_big_time) gtk_label_set_text(GTK_LABEL(sh->cal_big_time), big_t);
    if (sh->cal_big_date) gtk_label_set_text(GTK_LABEL(sh->cal_big_date), big_d);
    return G_SOURCE_CONTINUE;
}

/* ==================== PEEK DESKTOP STRIP ==================== */
static gboolean peek_hover_timeout_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->peek_hover_timer = 0;
    if (sh->enable_hover_peek && sh->wnck_screen && !wnck_screen_get_showing_desktop(sh->wnck_screen)) {
        sh->peek_hover_active = true;
        wnck_screen_toggle_showing_desktop(sh->wnck_screen, TRUE);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_peek_enter(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w; (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->enable_hover_peek) {
        if (sh->peek_hover_timer) g_source_remove(sh->peek_hover_timer);
        sh->peek_hover_timer = g_timeout_add(400, peek_hover_timeout_cb, sh);
    }
    return FALSE;
}

static gboolean on_peek_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w; (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->peek_hover_timer) { g_source_remove(sh->peek_hover_timer); sh->peek_hover_timer = 0; }
    if (sh->peek_hover_active && sh->wnck_screen) {
        sh->peek_hover_active = false;
        wnck_screen_toggle_showing_desktop(sh->wnck_screen, FALSE);
    }
    return FALSE;
}

static void on_peek_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->peek_hover_timer) { g_source_remove(sh->peek_hover_timer); sh->peek_hover_timer = 0; }
    hikmah_hide_popups_except(sh, NULL);
    if (!sh->wnck_screen) return;

    if (sh->peek_hover_active) sh->peek_hover_active = false;
    else {
        gboolean showing = wnck_screen_get_showing_desktop(sh->wnck_screen);
        wnck_screen_toggle_showing_desktop(sh->wnck_screen, !showing);
    }
}

/* ==================== USER PROFILE & TASKBAR SETTINGS ==================== */
static void on_profile_destroyed(GtkWidget *w, gpointer data) {
    (void)w;
    ((HikmahShell *)data)->profile_win = NULL;
}

void hikmah_open_user_profile(HikmahShell *sh) {
    if (sh->profile_win) { gtk_window_present(GTK_WINDOW(sh->profile_win)); return; }
    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    sh->profile_win = win;
    gtk_widget_set_name(win, "hikmah-profile-win");
    gtk_window_set_title(GTK_WINDOW(win), "User Account");
    gtk_window_set_default_size(GTK_WINDOW(win), 340, 210);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    g_signal_connect(win, "destroy", G_CALLBACK(on_profile_destroyed), sh);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(root), 16);
    gtk_container_add(GTK_CONTAINER(win), root);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    char init_c[2] = { (char)toupper((unsigned char)sh->user_name[0]), 0 };
    GtkWidget *av = gtk_label_new(init_c);
    gtk_widget_set_name(av, "sm-user-avatar");
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *nl = gtk_label_new(sh->user_name);
    gtk_label_set_xalign(GTK_LABEL(nl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(nl), "set-section");
    char osbuf[96];
    snprintf(osbuf, sizeof(osbuf), "User • %s", sh->os_pretty);
    GtkWidget *sl = gtk_label_new(osbuf);
    gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
    gtk_box_pack_start(GTK_BOX(col), nl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), av, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), col, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), hdr, FALSE, FALSE, 0);

    char hinfo[640];
    snprintf(hinfo, sizeof(hinfo), "Home Directory: %s\nPrivacy Mode: Private (chmod 700)", sh->home_dir);
    GtkWidget *il = gtk_label_new(hinfo);
    gtk_label_set_xalign(GTK_LABEL(il), 0.0f);
    gtk_box_pack_start(GTK_BOX(root), il, FALSE, FALSE, 4);

    GtkWidget *pbtn = gtk_button_new_with_label("Change Password (via Markaz)");
    gtk_style_context_add_class(gtk_widget_get_style_context(pbtn), "set-btn");
    g_signal_connect_swapped(pbtn, "clicked", G_CALLBACK(hikmah_spawn_detached),
                             "/usr/bin/markaz -T 'Change Password' -e 'passwd; echo \"Done. Press Enter...\"; read'");
    gtk_box_pack_end(GTK_BOX(root), pbtn, FALSE, FALSE, 0);
    gtk_widget_show_all(win);
}

static void on_set_dark(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    sh->dark_theme = true;
    hikmah_save_config(sh);
    hikmah_apply_theme_css(sh);
}

static void on_set_light(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    sh->dark_theme = false;
    hikmah_save_config(sh);
    hikmah_apply_theme_css(sh);
}

static void on_set_swatch(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *hex = (const char *)g_object_get_data(G_OBJECT(btn), "swatch-hex");
    if (!hex) return;
    if (strcmp(hex, "auto") == 0) sh->use_custom_color = false;
    else {
        sh->use_custom_color = true;
        snprintf(sh->custom_color, sizeof(sh->custom_color), "%.15s", hex);
    }
    hikmah_save_config(sh);
    hikmah_apply_theme_css(sh);
}

static void on_set_color_chosen(GtkColorChooser *cc, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    GdkRGBA c;
    gtk_color_chooser_get_rgba(cc, &c);
    sh->use_custom_color = true;
    snprintf(sh->custom_color, sizeof(sh->custom_color), "#%02x%02x%02x",
             (int)(c.red * 255.0 + 0.5), (int)(c.green * 255.0 + 0.5), (int)(c.blue * 255.0 + 0.5));
    hikmah_save_config(sh);
    hikmah_apply_theme_css(sh);
}

static void on_set_lock_toggled(GtkToggleButton *tb, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->locked = (gtk_toggle_button_get_active(tb) != FALSE);
    hikmah_save_config(sh);
}

static void on_set_peek_toggled(GtkToggleButton *tb, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->enable_hover_peek = (gtk_toggle_button_get_active(tb) != FALSE);
    hikmah_save_config(sh);
}

static void on_settings_destroyed(GtkWidget *w, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    sh->settings_win = NULL;
    sh->set_dark_btn = NULL;
    sh->set_light_btn = NULL;
}

void hikmah_open_taskbar_settings(HikmahShell *sh) {
    if (sh->settings_win) { gtk_window_present(GTK_WINDOW(sh->settings_win)); return; }
    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    sh->settings_win = win;
    gtk_widget_set_name(win, "hikmah-tb-settings");
    gtk_window_set_title(GTK_WINDOW(win), "Taskbar Settings");
    gtk_window_set_default_size(GTK_WINDOW(win), 430, 320);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    g_signal_connect(win, "destroy", G_CALLBACK(on_settings_destroyed), sh);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(root), 16);
    gtk_container_add(GTK_CONTAINER(win), root);

    GtkWidget *l1 = gtk_label_new("Taskbar & Start Menu Theme");
    gtk_label_set_xalign(GTK_LABEL(l1), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l1), "set-section");
    gtk_box_pack_start(GTK_BOX(root), l1, FALSE, FALSE, 0);

    GtkWidget *trow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    sh->set_dark_btn  = gtk_button_new_with_label("Dark Theme");
    sh->set_light_btn = gtk_button_new_with_label("Light Theme");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->set_dark_btn),  "set-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->set_light_btn), "set-btn");
    g_signal_connect(sh->set_dark_btn,  "clicked", G_CALLBACK(on_set_dark),  sh);
    g_signal_connect(sh->set_light_btn, "clicked", G_CALLBACK(on_set_light), sh);
    gtk_box_pack_start(GTK_BOX(trow), sh->set_dark_btn,  TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(trow), sh->set_light_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), trow, FALSE, FALSE, 0);

    GtkWidget *l2 = gtk_label_new("Taskbar & Start Menu Color");
    gtk_label_set_xalign(GTK_LABEL(l2), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l2), "set-section");
    gtk_box_pack_start(GTK_BOX(root), l2, FALSE, FALSE, 0);

    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *presets[6][2] = {
        { "Auto",     "auto"    },
        { "Slate",    "#161b22" },
        { "Ocean",    "#0f2942" },
        { "Emerald",  "#112b26" },
        { "Charcoal", "#1f1f24" },
        { "Frost",    "#e4ebf4" }
    };
    for (int i = 0; i < 6; i++) {
        GtkWidget *sb = gtk_button_new_with_label(presets[i][0]);
        gtk_style_context_add_class(gtk_widget_get_style_context(sb), "set-btn");
        g_object_set_data(G_OBJECT(sb), "swatch-hex", (gpointer)presets[i][1]);
        g_signal_connect(sb, "clicked", G_CALLBACK(on_set_swatch), sh);
        gtk_box_pack_start(GTK_BOX(srow), sb, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(root), srow, FALSE, FALSE, 0);

    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *clbl = gtk_label_new("Pick Custom Color:");
    gtk_label_set_xalign(GTK_LABEL(clbl), 0.0f);
    GdkRGBA init_c = { 0.09, 0.11, 0.13, 1.0 };
    gdk_rgba_parse(&init_c, sh->custom_color);
    GtkWidget *cbtn = gtk_color_button_new_with_rgba(&init_c);
    g_signal_connect(cbtn, "color-set", G_CALLBACK(on_set_color_chosen), sh);
    gtk_box_pack_start(GTK_BOX(crow), clbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(crow), cbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), crow, FALSE, FALSE, 0);

    GtkWidget *l3 = gtk_label_new("Behavior");
    gtk_label_set_xalign(GTK_LABEL(l3), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l3), "set-section");
    gtk_box_pack_start(GTK_BOX(root), l3, FALSE, FALSE, 0);

    GtkWidget *chk_lock = gtk_check_button_new_with_label("Lock taskbar (disable live drag-reordering)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_lock), sh->locked);
    g_signal_connect(chk_lock, "toggled", G_CALLBACK(on_set_lock_toggled), sh);
    gtk_box_pack_start(GTK_BOX(root), chk_lock, FALSE, FALSE, 0);

    GtkWidget *chk_peek = gtk_check_button_new_with_label("Enable Peek Desktop on right-edge hover");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chk_peek), sh->enable_hover_peek);
    g_signal_connect(chk_peek, "toggled", G_CALLBACK(on_set_peek_toggled), sh);
    gtk_box_pack_start(GTK_BOX(root), chk_peek, FALSE, FALSE, 0);

    update_settings_theme_buttons(sh);
    gtk_widget_show_all(win);
}

/* ==================== EMPTY TASKBAR RIGHT-CLICK MENU ==================== */
static void on_tb_ctx_settings(GtkWidget *m, gpointer data) {
    (void)m;
    if (access("/usr/bin/hikmah-settings", X_OK) == 0) hikmah_spawn_detached("/usr/bin/hikmah-settings taskbar");
    else hikmah_open_taskbar_settings((HikmahShell *)data);
}

static void on_tb_ctx_lock(GtkWidget *m, gpointer data) {
    (void)m;
    HikmahShell *sh = (HikmahShell *)data;
    sh->locked = !sh->locked;
    hikmah_save_config(sh);
}

static void on_tb_ctx_show_desk(GtkWidget *m, gpointer data) {
    (void)m;
    on_peek_clicked(NULL, data);
}

static void on_tb_ctx_markaz(GtkWidget *m, gpointer data) {
    (void)m; (void)data;
    hikmah_spawn_detached(hikmah_terminal_cmd());
}

static gboolean on_empty_bar_rclick(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->button != 3) return FALSE;
    hikmah_hide_popups_except(sh, NULL);

    GtkWidget *menu = gtk_menu_new();
    GtkWidget *m_set = gtk_menu_item_new_with_label("Taskbar Settings...");
    GtkWidget *m_dsk = gtk_menu_item_new_with_label("Show Desktop");
    GtkWidget *m_lck = gtk_check_menu_item_new_with_label("Lock Taskbar");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(m_lck), sh->locked);
    GtkWidget *m_mrk = gtk_menu_item_new_with_label(access("/usr/bin/markaz", X_OK) == 0 ? "Open Markaz Terminal" : "Open Terminal");

    g_signal_connect(m_set, "activate", G_CALLBACK(on_tb_ctx_settings), sh);
    g_signal_connect(m_dsk, "activate", G_CALLBACK(on_tb_ctx_show_desk), sh);
    g_signal_connect(m_lck, "activate", G_CALLBACK(on_tb_ctx_lock), sh);
    g_signal_connect(m_mrk, "activate", G_CALLBACK(on_tb_ctx_markaz), sh);

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_set);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_dsk);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_lck);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_mrk);

    g_signal_connect(menu, "deactivate", G_CALLBACK(on_generic_menu_deactivate), NULL);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
    return TRUE;
}

/* ==================== WNCK & UI CONSTRUCTION ==================== */
static void on_wnck_win_changed(WnckWindow *w, gpointer data) {
    (void)w;
    hikmah_schedule_rebuild_dock((HikmahShell *)data);
}

static void on_wnck_state_changed(WnckWindow *w, guint m, guint s, gpointer data) {
    (void)w; (void)m; (void)s;
    hikmah_schedule_rebuild_dock((HikmahShell *)data);
}

static void on_wnck_opened(WnckScreen *scr, WnckWindow *w, gpointer data) {
    (void)scr;
    HikmahShell *sh = (HikmahShell *)data;
    g_signal_connect(w, "name-changed",  G_CALLBACK(on_wnck_win_changed), sh);
    g_signal_connect(w, "icon-changed",  G_CALLBACK(on_wnck_win_changed), sh);
    g_signal_connect(w, "state-changed", G_CALLBACK(on_wnck_state_changed), sh);
    hikmah_schedule_rebuild_dock(sh);
}

static void on_wnck_closed(WnckScreen *scr, WnckWindow *w, gpointer data) {
    (void)scr; (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    hide_preview_popup(sh);
    hikmah_schedule_rebuild_dock(sh);
}

static void on_wnck_active(WnckScreen *scr, WnckWindow *prev, gpointer data) {
    (void)scr; (void)prev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->tray_popup_win && gtk_widget_get_visible(sh->tray_popup_win) &&
        (g_get_monotonic_time() - sh->tray_opened_us) > 350000) {
        hide_tray_popup(sh);
    }
    hikmah_schedule_rebuild_dock(sh);
}

static void on_start_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    hikmah_startmenu_toggle((HikmahShell *)data);
}

static void on_bar_realize(GtkWidget *w, gpointer data) {
    (void)w;
    position_taskbar((HikmahShell *)data);
}

static void on_screen_resized(GdkScreen *scr, gpointer data) {
    (void)scr;
    HikmahShell *sh = (HikmahShell *)data;
    sh->actual_bar_h = 0;
    position_taskbar(sh);
    hikmah_schedule_rebuild_dock(sh);
}

static gboolean on_sigusr1(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    load_config(sh);
    hikmah_apply_theme_css(sh);
    return G_SOURCE_CONTINUE;
}

static gboolean on_sigusr2(gpointer data) {
    hikmah_startmenu_toggle((HikmahShell *)data);
    return G_SOURCE_CONTINUE;
}

static void build_preview_popup(HikmahShell *sh) {
    sh->preview_win = gtk_window_new(GTK_WINDOW_POPUP);
    gtk_widget_set_name(sh->preview_win, "hikmah-preview-popup");
    gtk_window_set_decorated(GTK_WINDOW(sh->preview_win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->preview_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->preview_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->preview_win), TRUE);
    gtk_widget_add_events(sh->preview_win, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(sh->preview_win, "enter-notify-event", G_CALLBACK(on_prev_enter), sh);
    g_signal_connect(sh->preview_win, "leave-notify-event", G_CALLBACK(on_prev_leave), sh);

    sh->preview_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(sh->preview_box), 6);
    gtk_container_add(GTK_CONTAINER(sh->preview_win), sh->preview_box);
}

static void on_cal_notify_is_active(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)obj; (void)pspec;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->cal_win)) return;
    if (!gtk_window_is_active(GTK_WINDOW(sh->cal_win))) {
        if (sh->cal_focus_hide_timer) g_source_remove(sh->cal_focus_hide_timer);
        sh->cal_focus_hide_timer = g_timeout_add(110, cal_focus_hide_cb, sh);
    } else if (sh->cal_focus_hide_timer) {
        g_source_remove(sh->cal_focus_hide_timer);
        sh->cal_focus_hide_timer = 0;
    }
}

/* ==================== HIDDEN STATUS TRAY (UP ARROW — PERSISTENT XEMBED + SCROLL) ==================== */
static void place_tray_popup_flush(HikmahShell *sh, int aw, int ah) {
    int bh = hikmah_effective_bar_h(sh);
    int tx = sh->mon_x + sh->mon_w - aw - 8;
    if (sh->tray_arrow_btn && gtk_widget_get_window(sh->tray_arrow_btn)) {
        GdkRectangle alloc;
        int wx = 0, wy = 0;
        gtk_widget_get_allocation(sh->tray_arrow_btn, &alloc);
        gdk_window_get_origin(gtk_widget_get_window(sh->tray_arrow_btn), &wx, &wy);
        tx = wx + alloc.x + (alloc.width / 2) - (aw / 2);
    }
    if (tx < sh->mon_x + 4) tx = sh->mon_x + 4;
    if (tx + aw > sh->mon_x + sh->mon_w - 4) tx = sh->mon_x + sh->mon_w - aw - 4;
    int ty = sh->mon_y + sh->mon_h - bh - ah;
    if (ty < sh->mon_y) ty = sh->mon_y;
    gtk_window_move(GTK_WINDOW(sh->tray_popup_win), tx, ty);
}

static void on_tray_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->tray_popup_win)) return;
    if (alloc->width != sh->tray_last_w || alloc->height != sh->tray_last_h) {
        sh->tray_last_w = alloc->width;
        sh->tray_last_h = alloc->height;
        place_tray_popup_flush(sh, alloc->width, alloc->height);
    }
}

static gboolean tray_post_show_idle(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->tray_popup_win && gtk_widget_get_visible(sh->tray_popup_win)) {
        int aw = 0, ah = 0;
        gtk_window_get_size(GTK_WINDOW(sh->tray_popup_win), &aw, &ah);
        if (aw > 0 && ah > 0) place_tray_popup_flush(sh, aw, ah);
    }
    return G_SOURCE_REMOVE;
}

static void hide_tray_popup(HikmahShell *sh) {
    if (sh->tray_focus_hide_timer) {
        g_source_remove(sh->tray_focus_hide_timer);
        sh->tray_focus_hide_timer = 0;
    }
    sh->tray_last_w = 0;
    sh->tray_last_h = 0;
    if (sh->tray_popup_win && gtk_widget_get_visible(sh->tray_popup_win)) {
        gtk_widget_hide(sh->tray_popup_win);
        sh->last_tray_close_us = g_get_monotonic_time();
    }
    if (sh->tray_arrow_btn) {
        gtk_button_set_label(GTK_BUTTON(sh->tray_arrow_btn), "▴");
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->tray_arrow_btn), "active");
    }
}

static bool is_pointer_near_tray_or_menu(HikmahShell *sh) {
    if (!sh->tray_popup_win || !gtk_widget_get_visible(sh->tray_popup_win)) return false;
    GdkWindow *gw = gtk_widget_get_window(sh->tray_popup_win);
    GdkDisplay *gdpy = gdk_display_get_default();
    GdkSeat *seat = gdpy ? gdk_display_get_default_seat(gdpy) : NULL;
    GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
    if (!gw || !ptr) return false;

    gint mx = 0, my = 0, wx = 0, wy = 0, ww = 0, wh = 0;
    gdk_device_get_position(ptr, NULL, &mx, &my);
    gdk_window_get_origin(gw, &wx, &wy);
    gtk_window_get_size(GTK_WINDOW(sh->tray_popup_win), &ww, &wh);

    /* Keep tray open while pointer is inside tray OR using a tray app's right-click context menu! */
    if (mx >= wx - 220 && mx <= wx + ww + 220 && my >= wy - 280 && my <= wy + wh + 48) {
        return true;
    }
    return false;
}

static gboolean tray_check_inactive_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->tray_focus_hide_timer = 0;
    if (!sh->tray_popup_win || !gtk_widget_get_visible(sh->tray_popup_win)) return G_SOURCE_REMOVE;
    if ((g_get_monotonic_time() - sh->tray_opened_us) < 300000) return G_SOURCE_REMOVE;

    if (!gtk_window_is_active(GTK_WINDOW(sh->tray_popup_win)) &&
        !gtk_window_has_toplevel_focus(GTK_WINDOW(sh->tray_popup_win))) {
        if (is_pointer_near_tray_or_menu(sh)) {
            sh->tray_focus_hide_timer = g_timeout_add(350, tray_check_inactive_cb, sh);
            return G_SOURCE_REMOVE;
        }
        hide_tray_popup(sh);
    }
    return G_SOURCE_REMOVE;
}

static void on_tray_notify_is_active(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)obj; (void)pspec;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->tray_popup_win)) return;
    if (!gtk_window_is_active(GTK_WINDOW(sh->tray_popup_win))) {
        if (sh->tray_focus_hide_timer) g_source_remove(sh->tray_focus_hide_timer);
        sh->tray_focus_hide_timer = g_timeout_add(160, tray_check_inactive_cb, sh);
    } else if (sh->tray_focus_hide_timer) {
        g_source_remove(sh->tray_focus_hide_timer);
        sh->tray_focus_hide_timer = 0;
    }
}

static gboolean on_tray_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    if (ev->keyval == GDK_KEY_Escape) { hide_tray_popup((HikmahShell *)data); return TRUE; }
    return FALSE;
}

static void xtray_relayout(HikmahShell *sh) {
    if (!sh->tray_grid || !sh->tray_popup_win) return;

    int cnt = sh->xtray_count;
    if (cnt <= 0) {
        gtk_widget_show(sh->tray_empty_lbl);
        gtk_widget_hide(sh->tray_scroll);
        int gw = 166, gh = 40;
        gtk_widget_set_size_request(sh->tray_popup_win, gw, gh);
        gtk_window_resize(GTK_WINDOW(sh->tray_popup_win), gw, gh);
        if (gtk_widget_get_visible(sh->tray_popup_win)) place_tray_popup_flush(sh, gw, gh);
        return;
    }

    gtk_widget_hide(sh->tray_empty_lbl);
    gtk_widget_show(sh->tray_scroll);
    gtk_widget_show(sh->tray_grid);

    /* Reflow existing persistent cells in-place (NEVER destroys/recreates GtkSockets!) */
    int cols = (cnt < 5) ? cnt : 5;
    int rows = (cnt + cols - 1) / cols;
    int vis_rows = (rows > 4) ? 4 : rows;

    for (int i = 0; i < cnt; i++) {
        if (sh->xtray_cells[i]) {
            gtk_container_child_set(GTK_CONTAINER(sh->tray_grid), sh->xtray_cells[i],
                                    "left-attach", i % cols, "top-attach", i / cols, NULL);
            gtk_widget_show_all(sh->xtray_cells[i]);
        }
    }

    int cell_px = 38, gap = 4, pad = 14;
    int scroll_extra = (rows > 4) ? 10 : 0;
    int gw = cols * cell_px + (cols - 1) * gap + pad + scroll_extra;
    int gh = vis_rows * cell_px + (vis_rows - 1) * gap + pad;

    gtk_widget_set_size_request(sh->tray_scroll, gw - 12, gh - 12);
    gtk_widget_set_size_request(sh->tray_popup_win, gw, gh);
    gtk_window_resize(GTK_WINDOW(sh->tray_popup_win), gw, gh);
    if (gtk_widget_get_visible(sh->tray_popup_win)) place_tray_popup_flush(sh, gw, gh);
}

static gboolean on_xsocket_plug_removed(GtkWidget *sock, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->tray_shutting_down) return FALSE;

    for (int i = 0; i < sh->xtray_count; i++) {
        if (sh->xtray_socks[i] == sock) {
            GtkWidget *cell = sh->xtray_cells[i];
            for (int j = i; j + 1 < sh->xtray_count; j++) {
                sh->xtray_clients[j] = sh->xtray_clients[j + 1];
                sh->xtray_cells[j]   = sh->xtray_cells[j + 1];
                sh->xtray_socks[j]   = sh->xtray_socks[j + 1];
            }
            sh->xtray_count--;
            if (cell) gtk_widget_destroy(cell);
            break;
        }
    }
    xtray_relayout(sh);
    return FALSE;
}

static void xtray_prune_dead(HikmahShell *sh) {
    GdkDisplay *gdpy = gdk_display_get_default();
    Display *xdpy = gdpy ? gdk_x11_display_get_xdisplay(gdpy) : NULL;
    if (!xdpy) return;

    for (int i = sh->xtray_count - 1; i >= 0; i--) {
        XWindowAttributes attr;
        gdk_x11_display_error_trap_push(gdpy);
        int ok = XGetWindowAttributes(xdpy, sh->xtray_clients[i], &attr);
        XSync(xdpy, False);
        gdk_x11_display_error_trap_pop_ignored(gdpy);
        if (!ok) {
            GtkWidget *cell = sh->xtray_cells[i];
            for (int j = i; j + 1 < sh->xtray_count; j++) {
                sh->xtray_clients[j] = sh->xtray_clients[j + 1];
                sh->xtray_cells[j]   = sh->xtray_cells[j + 1];
                sh->xtray_socks[j]   = sh->xtray_socks[j + 1];
            }
            sh->xtray_count--;
            if (cell) gtk_widget_destroy(cell);
        }
    }
}

static void xtray_add_client(HikmahShell *sh, Window icon_win) {
    if (!icon_win || !sh->tray_grid || !sh->tray_popup_win) return;

    for (int i = 0; i < sh->xtray_count; i++) {
        if (sh->xtray_clients[i] == icon_win) return;
    }
    xtray_prune_dead(sh);
    if (sh->xtray_count >= 64) return;

    if (!gtk_widget_get_realized(sh->tray_popup_win)) {
        gtk_widget_realize(sh->tray_popup_win);
    }

    int idx = sh->xtray_count++;
    GtkWidget *sock = gtk_socket_new();
    gtk_widget_set_size_request(sock, 24, 24);
    gtk_widget_set_halign(sock, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(sock, GTK_ALIGN_CENTER);
    g_signal_connect(sock, "plug-removed", G_CALLBACK(on_xsocket_plug_removed), sh);

    GtkWidget *cell = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(cell), "tray-cell");
    gtk_box_pack_start(GTK_BOX(cell), sock, TRUE, TRUE, 0);
    gtk_grid_attach(GTK_GRID(sh->tray_grid), cell, idx % 5, idx / 5, 1, 1);

    sh->xtray_clients[idx] = icon_win;
    sh->xtray_cells[idx]   = cell;
    sh->xtray_socks[idx]   = sock;

    gtk_widget_show_all(cell);
    /* Embed ONCE for the lifetime of the tray icon — zero duplication! */
    gtk_socket_add_id(GTK_SOCKET(sock), icon_win);
    xtray_relayout(sh);
}

static void on_tray_arrow_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    if (gtk_widget_get_visible(sh->tray_popup_win)) {
        hide_tray_popup(sh);
        return;
    }
    if ((g_get_monotonic_time() - sh->last_tray_close_us) < 220000) return;

    hikmah_hide_popups_except(sh, "tray");
    sh->tray_opened_us = g_get_monotonic_time();
    sh->tray_last_w = 0;
    sh->tray_last_h = 0;
    xtray_prune_dead(sh);
    xtray_relayout(sh);

    gtk_widget_show(sh->tray_popup_win);
    int aw = 0, ah = 0;
    gtk_window_get_size(GTK_WINDOW(sh->tray_popup_win), &aw, &ah);
    if (aw > 0 && ah > 0) place_tray_popup_flush(sh, aw, ah);
    g_idle_add(tray_post_show_idle, sh);
    gtk_window_present_with_time(GTK_WINDOW(sh->tray_popup_win), GDK_CURRENT_TIME);
    gtk_button_set_label(GTK_BUTTON(sh->tray_arrow_btn), "▾");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->tray_arrow_btn), "active");
}

static void build_tray_popup(HikmahShell *sh) {
    sh->tray_popup_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->tray_popup_win, "hikmah-tray-popup");
    gtk_window_set_decorated(GTK_WINDOW(sh->tray_popup_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->tray_popup_win), GDK_WINDOW_TYPE_HINT_NORMAL);
    gtk_window_set_gravity(GTK_WINDOW(sh->tray_popup_win), GDK_GRAVITY_NORTH_WEST);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->tray_popup_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->tray_popup_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->tray_popup_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->tray_popup_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->tray_popup_win));

    g_signal_connect(sh->tray_popup_win, "notify::is-active", G_CALLBACK(on_tray_notify_is_active), sh);
    g_signal_connect(sh->tray_popup_win, "key-press-event",   G_CALLBACK(on_tray_key), sh);
    g_signal_connect(sh->tray_popup_win, "size-allocate",     G_CALLBACK(on_tray_size_allocate), sh);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(box), 6);
    gtk_container_add(GTK_CONTAINER(sh->tray_popup_win), box);

    sh->tray_empty_lbl = gtk_label_new("No background apps");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->tray_empty_lbl), "tray-empty");
    gtk_widget_set_halign(sh->tray_empty_lbl, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(box), sh->tray_empty_lbl, TRUE, TRUE, 0);

    sh->tray_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sh->tray_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    sh->tray_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(sh->tray_grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(sh->tray_grid), 4);
    gtk_container_add(GTK_CONTAINER(sh->tray_scroll), sh->tray_grid);
    gtk_box_pack_start(GTK_BOX(box), sh->tray_scroll, TRUE, TRUE, 0);
    gtk_widget_show(box);
    gtk_widget_realize(sh->tray_popup_win);
}

static void setup_x11_system_tray_owner(HikmahShell *sh) {
    GdkWindow *gw = gtk_widget_get_window(sh->bar_win);
    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gw || !gdpy) return;
    Display *xdpy = gdk_x11_display_get_xdisplay(gdpy);
    Window owner = gdk_x11_window_get_xid(gw);
    if (!xdpy || !owner) return;

    gdk_x11_display_error_trap_push(gdpy);
    char sname[64];
    snprintf(sname, sizeof(sname), "_NET_SYSTEM_TRAY_S%d", DefaultScreen(xdpy));
    sh->atom_tray_sel    = XInternAtom(xdpy, sname, False);
    sh->atom_tray_opcode = XInternAtom(xdpy, "_NET_SYSTEM_TRAY_OPCODE", False);
    Atom atom_mgr        = XInternAtom(xdpy, "MANAGER", False);

    XSetSelectionOwner(xdpy, sh->atom_tray_sel, owner, CurrentTime);
    if (XGetSelectionOwner(xdpy, sh->atom_tray_sel) == owner) {
        XEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.xclient.type = ClientMessage;
        ev.xclient.window = DefaultRootWindow(xdpy);
        ev.xclient.message_type = atom_mgr;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = CurrentTime;
        ev.xclient.data.l[1] = (long)sh->atom_tray_sel;
        ev.xclient.data.l[2] = (long)owner;
        XSendEvent(xdpy, DefaultRootWindow(xdpy), False, StructureNotifyMask, &ev);
    }
    XSync(xdpy, False);
    gdk_x11_display_error_trap_pop_ignored(gdpy);
}

static void build_calendar_flyout(HikmahShell *sh) {
    sh->cal_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->cal_win, "hikmah-cal-flyout");
    gtk_window_set_decorated(GTK_WINDOW(sh->cal_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->cal_win), GDK_WINDOW_TYPE_HINT_NORMAL);
    gtk_window_set_gravity(GTK_WINDOW(sh->cal_win), GDK_GRAVITY_NORTH_WEST);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->cal_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->cal_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->cal_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->cal_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->cal_win));
    (void)on_cal_focus_out;
    g_signal_connect(sh->cal_win, "notify::is-active", G_CALLBACK(on_cal_notify_is_active), sh);
    g_signal_connect(sh->cal_win, "key-press-event", G_CALLBACK(on_cal_key), sh);
    g_signal_connect(sh->cal_win, "size-allocate",   G_CALLBACK(on_cal_size_allocate), sh);

    GtkWidget *split = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(split), 10);
    gtk_container_add(GTK_CONTAINER(sh->cal_win), split);

    GtkWidget *nleft = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_size_request(nleft, 236, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(nleft), "notif-pane");

    GtkWidget *nhdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *ntitle = gtk_label_new("Notifications");
    gtk_label_set_xalign(GTK_LABEL(ntitle), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(ntitle), "notif-hdr");
    GtkWidget *clr_btn = gtk_button_new_with_label("Clear All");
    gtk_style_context_add_class(gtk_widget_get_style_context(clr_btn), "set-btn");
    gtk_widget_set_can_focus(clr_btn, FALSE);
    g_signal_connect(clr_btn, "clicked", G_CALLBACK(on_notif_clear_all), sh);
    gtk_box_pack_start(GTK_BOX(nhdr), ntitle, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(nhdr), clr_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nleft), nhdr, FALSE, FALSE, 0);

    GtkWidget *nscroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(nscroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    sh->notif_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(GTK_CONTAINER(nscroll), sh->notif_list_box);
    gtk_box_pack_start(GTK_BOX(nleft), nscroll, TRUE, TRUE, 0);

    GtkWidget *dnd_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *dnd_lbl = gtk_label_new("Do Not Disturb");
    gtk_label_set_xalign(GTK_LABEL(dnd_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(dnd_lbl), "notif-body");
    sh->dnd_switch = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sh->dnd_switch), sh->dnd_enabled);
    g_signal_connect(sh->dnd_switch, "state-set", G_CALLBACK(on_dnd_state_set), sh);
    gtk_box_pack_start(GTK_BOX(dnd_row), dnd_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(dnd_row), sh->dnd_switch, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(nleft), dnd_row, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(split), nleft, TRUE, TRUE, 0);

    GtkWidget *cright = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    sh->cal_big_time = gtk_label_new("12:00:00 PM");
    gtk_label_set_xalign(GTK_LABEL(sh->cal_big_time), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cal_big_time), "cal-big-time");

    sh->cal_big_date = gtk_label_new("Saturday, 12 December 2026");
    gtk_label_set_xalign(GTK_LABEL(sh->cal_big_date), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cal_big_date), "cal-big-date");

    GtkWidget *cal = gtk_calendar_new();
    gtk_box_pack_start(GTK_BOX(cright), sh->cal_big_time, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cright), sh->cal_big_date, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(cright), cal, TRUE, TRUE, 0);

    gtk_box_pack_end(GTK_BOX(split), cright, FALSE, FALSE, 0);
}

static void build_taskbar_window(HikmahShell *sh) {
    sh->bar_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->bar_win, "hikmah-taskbar");
    gtk_window_set_title(GTK_WINDOW(sh->bar_win), "Hikmah Taskbar");
    gtk_window_set_decorated(GTK_WINDOW(sh->bar_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->bar_win), GDK_WINDOW_TYPE_HINT_DOCK);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->bar_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->bar_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->bar_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->bar_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->bar_win));

    g_signal_connect(sh->bar_win, "realize",       G_CALLBACK(on_bar_realize), sh);
    g_signal_connect(sh->bar_win, "size-allocate", G_CALLBACK(on_bar_size_allocate), sh);
    g_signal_connect(sh->bar_win, "destroy",       G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *evbox = gtk_event_box_new();
    gtk_widget_add_events(evbox, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(evbox, "button-press-event", G_CALLBACK(on_empty_bar_rclick), sh);
    gtk_container_add(GTK_CONTAINER(sh->bar_win), evbox);

    sh->bar_root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_add(GTK_CONTAINER(evbox), sh->bar_root);

    sh->start_btn = gtk_button_new();
    gtk_widget_set_name(sh->start_btn, "start-btn");
    gtk_button_set_relief(GTK_BUTTON(sh->start_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->start_btn, FALSE);
    gtk_widget_set_tooltip_text(sh->start_btn, "Hikmah Start (Super)");
    gtk_button_set_image(GTK_BUTTON(sh->start_btn), hikmah_make_icon(START_ICON_PATH, sh->icon_px));
    g_signal_connect(sh->start_btn, "clicked", G_CALLBACK(on_start_clicked), sh);
    gtk_box_pack_start(GTK_BOX(sh->bar_root), sh->start_btn, FALSE, FALSE, 0);

    sh->dock_box = gtk_fixed_new();
    gtk_widget_set_valign(sh->dock_box, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(sh->bar_root), sh->dock_box, FALSE, FALSE, 4);

    sh->overflow_btn = gtk_button_new_with_label("▴");
    gtk_widget_set_name(sh->overflow_btn, "overflow-btn");
    gtk_button_set_relief(GTK_BUTTON(sh->overflow_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->overflow_btn, FALSE);
    gtk_widget_set_no_show_all(sh->overflow_btn, TRUE);
    g_signal_connect(sh->overflow_btn, "clicked", G_CALLBACK(on_overflow_btn_clicked), sh);
    gtk_box_pack_start(GTK_BOX(sh->bar_root), sh->overflow_btn, FALSE, FALSE, 1);

    GtkWidget *tray = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    sh->tray_box = tray;
    gtk_box_pack_end(GTK_BOX(sh->bar_root), tray, FALSE, FALSE, 0);

    /* 1. Hidden Background Apps Status Tray '<' Arrow */
    sh->tray_arrow_btn = gtk_button_new_with_label("▴");
    gtk_widget_set_name(sh->tray_arrow_btn, "tray-arrow-btn");
    gtk_button_set_relief(GTK_BUTTON(sh->tray_arrow_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->tray_arrow_btn, FALSE);
    gtk_widget_set_tooltip_text(sh->tray_arrow_btn, "Hidden Background Apps");
    g_signal_connect(sh->tray_arrow_btn, "clicked", G_CALLBACK(on_tray_arrow_clicked), sh);
    gtk_box_pack_start(GTK_BOX(tray), sh->tray_arrow_btn, FALSE, FALSE, 0);

    /* 2. Unified Control Center Pill (Bluetooth / Eth+Wi-Fi / Airplane / Volume / Battery) */
    gtk_box_pack_start(GTK_BOX(tray), hikmah_cc_build_pill(sh), FALSE, FALSE, 0);

    /* 3. Clock & Date (Notification Center + Calendar) */
    GtkWidget *clk_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(clk_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(clk_btn, FALSE);
    gtk_widget_set_tooltip_text(clk_btn, "Calendar & Notifications");
    gtk_style_context_add_class(gtk_widget_get_style_context(clk_btn), "tray-clock-btn");

    GtkWidget *clk_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_widget_set_valign(clk_row, GTK_ALIGN_CENTER);

    sh->notif_badge_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->notif_badge_lbl), "notif-dot");
    gtk_widget_set_valign(sh->notif_badge_lbl, GTK_ALIGN_CENTER);

    GtkWidget *clk_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(clk_col, GTK_ALIGN_CENTER);
    sh->clk_time_lbl = gtk_label_new("12:00 PM");
    sh->clk_date_lbl = gtk_label_new("12-12-2026");
    gtk_label_set_xalign(GTK_LABEL(sh->clk_time_lbl), 0.5f);
    gtk_label_set_xalign(GTK_LABEL(sh->clk_date_lbl), 0.5f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->clk_time_lbl), "clk-time");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->clk_date_lbl), "clk-date");
    gtk_box_pack_start(GTK_BOX(clk_col), sh->clk_time_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(clk_col), sh->clk_date_lbl, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(clk_row), clk_col, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(clk_row), sh->notif_badge_lbl, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(clk_btn), clk_row);
    g_signal_connect(clk_btn, "clicked", G_CALLBACK(on_clock_clicked), sh);
    gtk_box_pack_start(GTK_BOX(tray), clk_btn, FALSE, FALSE, 0);

    sh->peek_btn = gtk_button_new();
    gtk_widget_set_name(sh->peek_btn, "peek-desktop");
    gtk_button_set_relief(GTK_BUTTON(sh->peek_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->peek_btn, FALSE);
    gtk_widget_set_tooltip_text(sh->peek_btn, "Peek / Show Desktop");
    gtk_widget_add_events(sh->peek_btn, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(sh->peek_btn, "clicked",            G_CALLBACK(on_peek_clicked), sh);
    g_signal_connect(sh->peek_btn, "enter-notify-event", G_CALLBACK(on_peek_enter), sh);
    g_signal_connect(sh->peek_btn, "leave-notify-event", G_CALLBACK(on_peek_leave), sh);
    gtk_box_pack_end(GTK_BOX(tray), sh->peek_btn, FALSE, FALSE, 0);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    wnck_set_client_type(WNCK_CLIENT_TYPE_PAGER);

    HikmahShell sh;
    memset(&sh, 0, sizeof(sh));
    sh.next_notif_id = 1;

    const char *un = g_get_user_name();
    const char *hd = g_get_home_dir();
    snprintf(sh.user_name, sizeof(sh.user_name), "%s", (un && un[0]) ? un : "admin");
    snprintf(sh.home_dir,  sizeof(sh.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(sh.os_pretty, sizeof(sh.os_pretty), "Hikmah OS 2.0");
    {
        FILE *osf = fopen("/etc/os-release", "r");
        if (osf) {
            char line[256];
            while (fgets(line, sizeof(line), osf)) {
                if (strncmp(line, "PRETTY_NAME=", 12) == 0) {
                    char *v = line + 12;
                    v[strcspn(v, "\r\n")] = 0;
                    if (v[0] == '"') v++;
                    size_t l = strlen(v);
                    if (l > 0 && v[l - 1] == '"') v[l - 1] = 0;
                    if (v[0]) snprintf(sh.os_pretty, sizeof(sh.os_pretty), "%.26s", v);
                    break;
                }
            }
            fclose(osf);
        }
    }

    Display *xdpy = gdk_x11_display_get_xdisplay(gdk_display_get_default());
    int ev_base = 0, err_base = 0;
    sh.has_xcomposite = (xdpy && XCompositeQueryExtension(xdpy, &ev_base, &err_base));

    load_config(&sh);
    hikmah_load_applications(&sh);
    load_pins(&sh);
    update_responsive_metrics(&sh);
    hikmah_apply_theme_css(&sh);

#if defined(HIKMAH_STANDALONE_SM)
    (void)build_taskbar_window; (void)build_overflow_popup; (void)build_preview_popup;
    (void)build_calendar_flyout; (void)build_toast_window; (void)build_tray_popup;
    (void)on_screen_resized; (void)on_wnck_opened; (void)on_wnck_closed; (void)on_wnck_active;
    (void)on_wnck_win_changed; (void)on_wnck_state_changed; (void)hikmah_rebuild_dock_now;
    (void)on_dbus_acquired; (void)update_clock_cb; (void)position_taskbar; (void)setup_x11_system_tray_owner;
    hikmah_startmenu_init(&sh);
    setup_global_super_key(&sh);
    g_unix_signal_add(SIGUSR1, on_sigusr1, &sh);
    g_unix_signal_add(SIGUSR2, on_sigusr2, &sh);
    if (argc <= 1 || strcmp(argv[1], "--daemon") != 0) {
        hikmah_startmenu_toggle(&sh);
    }
    gtk_main();
    return 0;
#elif defined(HIKMAH_STANDALONE_CC)
    (void)build_taskbar_window; (void)build_overflow_popup; (void)build_preview_popup;
    (void)build_calendar_flyout; (void)build_toast_window; (void)build_tray_popup;
    (void)setup_global_super_key; (void)on_screen_resized; (void)on_wnck_opened;
    (void)on_wnck_closed; (void)on_wnck_active; (void)on_wnck_win_changed;
    (void)on_wnck_state_changed; (void)hikmah_rebuild_dock_now; (void)on_dbus_acquired;
    (void)update_clock_cb; (void)position_taskbar; (void)setup_x11_system_tray_owner;
    (void)on_sigusr2;
    hikmah_cc_init(&sh);
    g_unix_signal_add(SIGUSR1, on_sigusr1, &sh);
    hikmah_cc_toggle(&sh);
    gtk_main();
    return 0;
#else
    build_taskbar_window(&sh);
    build_overflow_popup(&sh);
    build_preview_popup(&sh);
    build_calendar_flyout(&sh);
    build_toast_window(&sh);
    build_tray_popup(&sh);
    hikmah_cc_init(&sh);
    hikmah_startmenu_init(&sh);
    setup_global_super_key(&sh);

    GdkScreen *scr = gdk_screen_get_default();
    if (scr) g_signal_connect(scr, "size-changed", G_CALLBACK(on_screen_resized), &sh);

    sh.wnck_screen = wnck_screen_get_default();
    if (sh.wnck_screen) {
        wnck_screen_force_update(sh.wnck_screen);
        g_signal_connect(sh.wnck_screen, "window-opened", G_CALLBACK(on_wnck_opened), &sh);
        g_signal_connect(sh.wnck_screen, "window-closed", G_CALLBACK(on_wnck_closed), &sh);
        g_signal_connect(sh.wnck_screen, "active-window-changed", G_CALLBACK(on_wnck_active), &sh);

        GList *existing = wnck_screen_get_windows(sh.wnck_screen);
        for (GList *l = existing; l != NULL; l = l->next) {
            WnckWindow *w = (WnckWindow *)l->data;
            g_signal_connect(w, "name-changed",  G_CALLBACK(on_wnck_win_changed), &sh);
            g_signal_connect(w, "icon-changed",  G_CALLBACK(on_wnck_win_changed), &sh);
            g_signal_connect(w, "state-changed", G_CALLBACK(on_wnck_state_changed), &sh);
        }
        hikmah_rebuild_dock_now(&sh);
    }

    sh.dbus_owner_id = g_bus_own_name(
        G_BUS_TYPE_SESSION,
        "org.freedesktop.Notifications",
        G_BUS_NAME_OWNER_FLAGS_REPLACE,
        on_dbus_acquired,
        NULL, NULL, &sh, NULL
    );

    update_clock_cb(&sh);
    update_notif_badge(&sh);
    g_timeout_add_seconds(1, update_clock_cb, &sh);

    g_unix_signal_add(SIGUSR1, on_sigusr1, &sh);
    g_unix_signal_add(SIGUSR2, on_sigusr2, &sh);

    gtk_widget_show_all(sh.bar_win);
    update_notif_badge(&sh);
    position_taskbar(&sh);
    setup_x11_system_tray_owner(&sh);
    hikmah_cc_refresh_all(&sh);

    gtk_main();
    sh.tray_shutting_down = true;
    if (sh.dbus_owner_id) g_bus_unown_name(sh.dbus_owner_id);
    return 0;
#endif
}
