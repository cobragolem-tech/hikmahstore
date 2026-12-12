/*
 * Hikmah Control — GNOME Adwaita-Styled Native Settings Center for Hikmah OS 2.0 (Zahida)
 *
 * Authentic GNOME Settings look & feel (rounded Adwaita cards, sidebar navigation,
 * pill switches, #242424/#303030 dark & #fafafa/#ffffff light, #3584e4 GNOME blue)
 * wired 100% natively to Hikmah OS 2.0's X11/xfwm4/xfdesktop/hikmah-taskbar stack!
 *
 * Usage:
 *   hikmah-control [appearance|taskbar|displays|network|users|datetime|about]
 */

#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define START_ICON_PATH "/usr/share/hikmah/icons/hikmah-start.png"

typedef struct {
    bool dark_theme;
    bool use_custom_color;
    char custom_color[16];
    bool locked;
    bool enable_hover_peek;
    bool dnd_enabled;
    /* Status Tray (<) toggleable quick indicators */
    bool tray_show_net;
    bool tray_show_vol;
    bool tray_show_pwr;
    bool tray_show_settings;
    bool tray_show_markaz;

    char home_dir[512];
    char user_name[64];

    GtkCssProvider *css_provider;
    GtkWidget *win;
    GtkWidget *stack;
    GtkWidget *sidebar;
    GtkWidget *dark_card_btn;
    GtkWidget *light_card_btn;
    GtkWidget *res_combo;
    GtkWidget *net_status_lbl;
    GtkWidget *net_ip_lbl;
    GtkWidget *time_live_lbl;
    GtkWidget *tz_combo;
    GtkWidget *wall_lbl;
} HikmahControl;

static void spawn_bg(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[4] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static void run_cmd_capture(const char *cmd, char *out, size_t out_sz) {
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

static void ensure_cfg_dir(HikmahControl *hc) {
    char d1[600], d2[640];
    snprintf(d1, sizeof(d1), "%s/.config", hc->home_dir);
    snprintf(d2, sizeof(d2), "%s/.config/hikmah", hc->home_dir);
    mkdir(d1, 0700);
    mkdir(d2, 0700);
}

static void load_config(HikmahControl *hc) {
    hc->dark_theme = true;
    hc->use_custom_color = false;
    snprintf(hc->custom_color, sizeof(hc->custom_color), "#242424");
    hc->locked = false;
    hc->enable_hover_peek = true;
    hc->dnd_enabled = false;
    hc->tray_show_net = true;
    hc->tray_show_vol = false;
    hc->tray_show_pwr = false;
    hc->tray_show_settings = false;
    hc->tray_show_markaz = false;

    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", hc->home_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "THEME=", 6) == 0) hc->dark_theme = (strcasecmp(line + 6, "light") != 0);
        else if (strncmp(line, "USE_CUSTOM_COLOR=", 17) == 0) hc->use_custom_color = (atoi(line + 17) != 0);
        else if (strncmp(line, "CUSTOM_COLOR=", 13) == 0 && line[13] == '#') snprintf(hc->custom_color, sizeof(hc->custom_color), "%.15s", line + 13);
        else if (strncmp(line, "LOCKED=", 7) == 0) hc->locked = (atoi(line + 7) != 0);
        else if (strncmp(line, "HOVER_PEEK=", 11) == 0) hc->enable_hover_peek = (atoi(line + 11) != 0);
        else if (strncmp(line, "DND=", 4) == 0) hc->dnd_enabled = (atoi(line + 4) != 0);
        else if (strncmp(line, "TRAY_NET=", 9) == 0) hc->tray_show_net = (atoi(line + 9) != 0);
        else if (strncmp(line, "TRAY_VOL=", 9) == 0) hc->tray_show_vol = (atoi(line + 9) != 0);
        else if (strncmp(line, "TRAY_PWR=", 9) == 0) hc->tray_show_pwr = (atoi(line + 9) != 0);
        else if (strncmp(line, "TRAY_SET=", 9) == 0) hc->tray_show_settings = (atoi(line + 9) != 0);
        else if (strncmp(line, "TRAY_MRK=", 9) == 0) hc->tray_show_markaz = (atoi(line + 9) != 0);
    }
    fclose(f);
}

static void save_and_sync_shell(HikmahControl *hc) {
    ensure_cfg_dir(hc);
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", hc->home_dir);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "THEME=%s\n", hc->dark_theme ? "dark" : "light");
        fprintf(f, "USE_CUSTOM_COLOR=%d\n", hc->use_custom_color ? 1 : 0);
        fprintf(f, "CUSTOM_COLOR=%s\n", hc->custom_color);
        fprintf(f, "LOCKED=%d\n", hc->locked ? 1 : 0);
        fprintf(f, "HOVER_PEEK=%d\n", hc->enable_hover_peek ? 1 : 0);
        fprintf(f, "DND=%d\n", hc->dnd_enabled ? 1 : 0);
        fprintf(f, "TRAY_NET=%d\n", hc->tray_show_net ? 1 : 0);
        fprintf(f, "TRAY_VOL=%d\n", hc->tray_show_vol ? 1 : 0);
        fprintf(f, "TRAY_PWR=%d\n", hc->tray_show_pwr ? 1 : 0);
        fprintf(f, "TRAY_SET=%d\n", hc->tray_show_settings ? 1 : 0);
        fprintf(f, "TRAY_MRK=%d\n", hc->tray_show_markaz ? 1 : 0);
        fclose(f);
    }

    /* Also sync system-wide GTK3 Adwaita dark/light preference for all apps (Thunar, etc.)! */
    char gdir[640], gini[680];
    snprintf(gdir, sizeof(gdir), "%s/.config/gtk-3.0", hc->home_dir);
    mkdir(gdir, 0700);
    snprintf(gini, sizeof(gini), "%s/settings.ini", gdir);
    FILE *gf = fopen(gini, "w");
    if (gf) {
        fprintf(gf,
            "[Settings]\n"
            "gtk-theme-name=Adwaita\n"
            "gtk-icon-theme-name=Adwaita\n"
            "gtk-font-name=DejaVu Sans 10\n"
            "gtk-application-prefer-dark-theme=%d\n"
            "gtk-cursor-theme-size=24\n",
            hc->dark_theme ? 1 : 0);
        fclose(gf);
    }

    /* Notify live hikmah-taskbar to reload theme, color, and status tray instantly! */
    spawn_bg("pkill -USR1 hikmah-taskbar 2>/dev/null || true");
}

/* ==================== AUTHENTIC GNOME ADWAITA (LIBADWAITA) CSS ==================== */
static void apply_gnome_css(HikmahControl *hc) {
    bool dk = hc->dark_theme;
    GtkSettings *gs = gtk_settings_get_default();
    if (gs) g_object_set(G_OBJECT(gs), "gtk-application-prefer-dark-theme", dk ? TRUE : FALSE, NULL);

    const char *win_bg   = dk ? "#242424" : "#fafafa";
    const char *side_bg  = dk ? "#2d2d2d" : "#ebebeb";
    const char *card_bg  = dk ? "#333333" : "#ffffff";
    const char *btn_bg   = dk ? "#3f3f3f" : "#eaeaea";
    const char *btn_hov  = dk ? "#4b4b4b" : "#dcdcdc";
    const char *bdr      = dk ? "rgba(255,255,255,0.09)" : "rgba(0,0,0,0.09)";
    const char *fg       = dk ? "#ffffff" : "#242424";
    const char *fg_sub   = dk ? "#a8a8a8" : "#5e5e5e";
    const char *accent   = "#3584e4";

    gchar *css = g_strdup_printf(
        "#hikmah-control-win { background-color: %s; color: %s; background-image: none; }\n"
        "#hikmah-control-win button { background-image: none; text-shadow: none; -gtk-icon-shadow: none; outline: none; }\n"
        "#hc-header { background-color: %s; border-bottom: 1px solid %s; color: %s; background-image: none; box-shadow: none; }\n"
        "#hc-sidebar-wrap { background-color: %s; border-right: 1px solid %s; }\n"
        "#hc-sidebar { background-color: transparent; padding: 6px; }\n"
        "#hc-sidebar row { border-radius: 8px; padding: 8px 10px; margin: 2px 0; color: %s; }\n"
        "#hc-sidebar row:hover { background-color: %s; }\n"
        "#hc-sidebar row:selected { background-color: %s; color: #ffffff; font-weight: 600; }\n"
        ".hc-page-title { font-size: 20px; font-weight: 700; color: %s; margin-bottom: 4px; }\n"
        ".hc-group-title { font-size: 12px; font-weight: 700; color: %s; margin-top: 8px; margin-bottom: 4px; }\n"
        ".hc-card { background-color: %s; border: 1px solid %s; border-radius: 12px; padding: 12px 14px; }\n"
        ".hc-row-title { font-size: 13px; font-weight: 600; color: %s; }\n"
        ".hc-row-sub { font-size: 11px; color: %s; }\n"
        ".hc-sep { background-color: %s; min-height: 1px; margin: 8px 0; }\n"
        ".hc-pill-btn { padding: 7px 14px; border-radius: 8px; background-color: %s; border: 1px solid %s; color: %s; font-weight: 600; box-shadow: none; }\n"
        ".hc-pill-btn:hover { background-color: %s; }\n"
        ".hc-pill-btn.suggested { background-color: %s; border-color: %s; color: #ffffff; }\n"
        ".hc-theme-card { padding: 14px 16px; border-radius: 12px; background-color: %s; border: 2px solid %s; color: %s; font-weight: 700; box-shadow: none; }\n"
        ".hc-theme-card.selected { border-color: %s; background-color: %s; }\n"
        ".hc-about-title { font-size: 22px; font-weight: 800; color: %s; }\n",
        win_bg, fg,
        side_bg, bdr, fg,
        side_bg, bdr,
        fg, btn_bg, accent,
        fg, fg_sub,
        card_bg, bdr,
        fg, fg_sub,
        bdr,
        btn_bg, bdr, fg, btn_hov,
        accent, accent,
        btn_bg, bdr, fg,
        accent, dk ? "#2a3b52" : "#dbeafe",
        fg
    );

    if (!hc->css_provider) {
        hc->css_provider = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(hc->css_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
            );
        }
    }
    gtk_css_provider_load_from_data(hc->css_provider, css, -1, NULL);
    g_free(css);

    if (hc->dark_card_btn && hc->light_card_btn) {
        GtkStyleContext *dsc = gtk_widget_get_style_context(hc->dark_card_btn);
        GtkStyleContext *lsc = gtk_widget_get_style_context(hc->light_card_btn);
        if (hc->dark_theme) {
            gtk_style_context_add_class(dsc, "selected");
            gtk_style_context_remove_class(lsc, "selected");
        } else {
            gtk_style_context_remove_class(dsc, "selected");
            gtk_style_context_add_class(lsc, "selected");
        }
    }
}

/* ==================== UI HELPERS ==================== */
static GtkWidget *make_group_title(const char *txt) {
    GtkWidget *l = gtk_label_new(txt);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "hc-group-title");
    return l;
}

static GtkWidget *make_card(void) {
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "hc-card");
    return b;
}

static GtkWidget *make_row_text(const char *title, const char *sub) {
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *t = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(t), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(t), "hc-row-title");
    gtk_box_pack_start(GTK_BOX(col), t, FALSE, FALSE, 0);
    if (sub && sub[0]) {
        GtkWidget *s = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(s), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(s), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(s), "hc-row-sub");
        gtk_box_pack_start(GTK_BOX(col), s, FALSE, FALSE, 0);
    }
    return col;
}

static GtkWidget *make_switch_row(const char *title, const char *sub, bool active, GCallback cb, gpointer data) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(row), make_row_text(title, sub), TRUE, TRUE, 0);
    GtkWidget *sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), active ? TRUE : FALSE);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "state-set", cb, data);
    gtk_box_pack_end(GTK_BOX(row), sw, FALSE, FALSE, 0);
    return row;
}

static void add_card_sep(GtkWidget *card) {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "hc-sep");
    gtk_box_pack_start(GTK_BOX(card), sep, FALSE, FALSE, 0);
}

static GtkWidget *wrap_page_scroll(const char *page_title, GtkWidget **out_inner) {
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(inner), 22);
    gtk_container_add(GTK_CONTAINER(sc), inner);

    GtkWidget *hdr = gtk_label_new(page_title);
    gtk_label_set_xalign(GTK_LABEL(hdr), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "hc-page-title");
    gtk_box_pack_start(GTK_BOX(inner), hdr, FALSE, FALSE, 0);

    *out_inner = inner;
    return sc;
}

/* ==================== PAGE 1: APPEARANCE & WALLPAPER ==================== */
static void on_theme_dark(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahControl *hc = (HikmahControl *)data;
    hc->dark_theme = true;
    save_and_sync_shell(hc);
    apply_gnome_css(hc);
}

static void on_theme_light(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahControl *hc = (HikmahControl *)data;
    hc->dark_theme = false;
    save_and_sync_shell(hc);
    apply_gnome_css(hc);
}

static void on_swatch_click(GtkWidget *b, gpointer data) {
    HikmahControl *hc = (HikmahControl *)data;
    const char *hex = (const char *)g_object_get_data(G_OBJECT(b), "hex");
    if (!hex) return;
    if (strcmp(hex, "auto") == 0) hc->use_custom_color = false;
    else {
        hc->use_custom_color = true;
        snprintf(hc->custom_color, sizeof(hc->custom_color), "%.15s", hex);
    }
    save_and_sync_shell(hc);
}

static void on_color_set(GtkColorChooser *cc, gpointer data) {
    HikmahControl *hc = (HikmahControl *)data;
    GdkRGBA c;
    gtk_color_chooser_get_rgba(cc, &c);
    hc->use_custom_color = true;
    snprintf(hc->custom_color, sizeof(hc->custom_color), "#%02x%02x%02x",
             (int)(c.red * 255.0 + 0.5), (int)(c.green * 255.0 + 0.5), (int)(c.blue * 255.0 + 0.5));
    save_and_sync_shell(hc);
}

static void apply_wallpaper_path(HikmahControl *hc, const char *img_path) {
    if (!img_path || !img_path[0]) return;
    gchar *q = g_shell_quote(img_path);
    gchar *cmd = g_strdup_printf(
        "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
        "for m in \"monitor${OUT}\" monitorVirtual-1 monitor0; do "
        "  xfconf-query -c xfce4-desktop -p \"/backdrop/screen0/$m/workspace0/image-style\" -n -t int -s 5 2>/dev/null || true; "
        "  xfconf-query -c xfce4-desktop -p \"/backdrop/screen0/$m/workspace0/last-image\" -n -t string -s %s 2>/dev/null || true; "
        "done; xfdesktop --reload 2>/dev/null || true", q);
    spawn_bg(cmd);
    g_free(cmd);
    g_free(q);
    if (hc->wall_lbl) gtk_label_set_text(GTK_LABEL(hc->wall_lbl), img_path);
}

static void on_pick_wallpaper(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahControl *hc = (HikmahControl *)data;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Choose Wallpaper Image", GTK_WINDOW(hc->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Apply", GTK_RESPONSE_ACCEPT, NULL);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fname) {
            apply_wallpaper_path(hc, fname);
            g_free(fname);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_reset_wallpaper(GtkWidget *b, gpointer data) {
    (void)b;
    apply_wallpaper_path((HikmahControl *)data, "/usr/share/hikmah/wallpapers/hikmah-dark.png");
}

static GtkWidget *build_appearance_page(HikmahControl *hc) {
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("Appearance", &inner);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Style"), FALSE, FALSE, 0);
    GtkWidget *card1 = make_card();
    GtkWidget *trow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    hc->dark_card_btn  = gtk_button_new_with_label("Dark (GNOME Adwaita)");
    hc->light_card_btn = gtk_button_new_with_label("Light (GNOME Adwaita)");
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->dark_card_btn),  "hc-theme-card");
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->light_card_btn), "hc-theme-card");
    g_signal_connect(hc->dark_card_btn,  "clicked", G_CALLBACK(on_theme_dark),  hc);
    g_signal_connect(hc->light_card_btn, "clicked", G_CALLBACK(on_theme_light), hc);
    gtk_box_pack_start(GTK_BOX(trow), hc->dark_card_btn,  TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(trow), hc->light_card_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(card1), trow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Taskbar & Start Menu Accent Color"), FALSE, FALSE, 0);
    GtkWidget *card2 = make_card();
    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *presets[6][2] = {
        { "Auto",     "auto"    },
        { "Adwaita",  "#242424" },
        { "Slate",    "#161b22" },
        { "Ocean",    "#0f2942" },
        { "Emerald",  "#112b26" },
        { "Frost",    "#e4ebf4" }
    };
    for (int i = 0; i < 6; i++) {
        GtkWidget *sb = gtk_button_new_with_label(presets[i][0]);
        gtk_style_context_add_class(gtk_widget_get_style_context(sb), "hc-pill-btn");
        g_object_set_data(G_OBJECT(sb), "hex", (gpointer)presets[i][1]);
        g_signal_connect(sb, "clicked", G_CALLBACK(on_swatch_click), hc);
        gtk_box_pack_start(GTK_BOX(srow), sb, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(card2), srow, FALSE, FALSE, 0);
    add_card_sep(card2);

    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(crow), make_row_text("Custom Shell Color", "Applies live to Taskbar, Start Menu & Popups"), TRUE, TRUE, 0);
    GdkRGBA init_c = { 0.14, 0.14, 0.14, 1.0 };
    gdk_rgba_parse(&init_c, hc->custom_color);
    GtkWidget *cbtn = gtk_color_button_new_with_rgba(&init_c);
    g_signal_connect(cbtn, "color-set", G_CALLBACK(on_color_set), hc);
    gtk_box_pack_end(GTK_BOX(crow), cbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card2), crow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card2, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Background Wallpaper"), FALSE, FALSE, 0);
    GtkWidget *card3 = make_card();
    GtkWidget *wrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hc->wall_lbl = gtk_label_new("/usr/share/hikmah/wallpapers/hikmah-dark.png");
    gtk_label_set_xalign(GTK_LABEL(hc->wall_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hc->wall_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->wall_lbl), "hc-row-sub");
    GtkWidget *wb = gtk_button_new_with_label("Choose Image...");
    GtkWidget *wr = gtk_button_new_with_label("Default");
    gtk_style_context_add_class(gtk_widget_get_style_context(wb), "hc-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(wr), "hc-pill-btn");
    g_signal_connect(wb, "clicked", G_CALLBACK(on_pick_wallpaper), hc);
    g_signal_connect(wr, "clicked", G_CALLBACK(on_reset_wallpaper), hc);
    gtk_box_pack_start(GTK_BOX(wrow), hc->wall_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(wrow), wb, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(wrow), wr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card3), wrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card3, FALSE, FALSE, 0);

    return page;
}

/* ==================== PAGE 2: TASKBAR & STATUS TRAY (<) ==================== */
static gboolean on_sw_lock(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->locked = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_peek(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->enable_hover_peek = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_dnd(GtkSwitch *s, gboolean st, gpointer d)  { (void)s; HikmahControl *hc = d; hc->dnd_enabled = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_tnet(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->tray_show_net = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_tvol(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->tray_show_vol = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_tpwr(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->tray_show_pwr = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_tset(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->tray_show_settings = st; save_and_sync_shell(hc); return FALSE; }
static gboolean on_sw_tmrk(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahControl *hc = d; hc->tray_show_markaz = st; save_and_sync_shell(hc); return FALSE; }

static GtkWidget *build_taskbar_page(HikmahControl *hc) {
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("Taskbar & Status Tray", &inner);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Taskbar Behavior"), FALSE, FALSE, 0);
    GtkWidget *card1 = make_card();
    gtk_box_pack_start(GTK_BOX(card1), make_switch_row("Lock Taskbar", "Disable live drag-to-reorder on taskbar icons", hc->locked, G_CALLBACK(on_sw_lock), hc), FALSE, FALSE, 0);
    add_card_sep(card1);
    gtk_box_pack_start(GTK_BOX(card1), make_switch_row("Peek Desktop on Hover", "Hover over the far-right strip to preview desktop", hc->enable_hover_peek, G_CALLBACK(on_sw_peek), hc), FALSE, FALSE, 0);
    add_card_sep(card1);
    gtk_box_pack_start(GTK_BOX(card1), make_switch_row("Do Not Disturb", "Mute notification badge in the clock tray", hc->dnd_enabled, G_CALLBACK(on_sw_dnd), hc), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Hidden Status Tray (< Arrow Box — Auto 1x1 to 5x5)"), FALSE, FALSE, 0);
    GtkWidget *card2 = make_card();
    gtk_box_pack_start(GTK_BOX(card2), make_switch_row("Network Indicator", "Live wired/wireless connection icon inside < tray", hc->tray_show_net, G_CALLBACK(on_sw_tnet), hc), FALSE, FALSE, 0);
    add_card_sep(card2);
    gtk_box_pack_start(GTK_BOX(card2), make_switch_row("Audio / Volume Icon", "Quick sound status tile inside < tray", hc->tray_show_vol, G_CALLBACK(on_sw_tvol), hc), FALSE, FALSE, 0);
    add_card_sep(card2);
    gtk_box_pack_start(GTK_BOX(card2), make_switch_row("Power / Battery Icon", "Quick power menu tile inside < tray", hc->tray_show_pwr, G_CALLBACK(on_sw_tpwr), hc), FALSE, FALSE, 0);
    add_card_sep(card2);
    gtk_box_pack_start(GTK_BOX(card2), make_switch_row("Settings Shortcut Icon", "Open Hikmah Control directly from < tray", hc->tray_show_settings, G_CALLBACK(on_sw_tset), hc), FALSE, FALSE, 0);
    add_card_sep(card2);
    gtk_box_pack_start(GTK_BOX(card2), make_switch_row("Markaz Terminal Icon", "Quick terminal launcher tile inside < tray", hc->tray_show_markaz, G_CALLBACK(on_sw_tmrk), hc), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card2, FALSE, FALSE, 0);

    return page;
}

/* ==================== PAGE 3: DISPLAYS (xrandr) ==================== */
static void on_apply_res(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahControl *hc = (HikmahControl *)data;
    gchar *mode = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hc->res_combo));
    if (mode && mode[0]) {
        gchar *cmd = g_strdup_printf(
            "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
            "xrandr --output \"$OUT\" --mode %s 2>/dev/null || xrandr -s %s 2>/dev/null || true",
            mode, mode);
        spawn_bg(cmd);
        g_free(cmd);
    }
    g_free(mode);
}

static GtkWidget *build_displays_page(HikmahControl *hc) {
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("Displays", &inner);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Resolution"), FALSE, FALSE, 0);
    GtkWidget *card = make_card();
    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(rrow), make_row_text("Screen Resolution", "Taskbar auto-rescales cleanly when changed"), TRUE, TRUE, 0);

    hc->res_combo = gtk_combo_box_text_new();
    const char *modes[6] = { "1280x720", "1366x768", "1600x900", "1920x1080", "1024x768", "800x600" };
    for (int i = 0; i < 6; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hc->res_combo), modes[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hc->res_combo), 0);

    GtkWidget *abtn = gtk_button_new_with_label("Apply");
    gtk_style_context_add_class(gtk_widget_get_style_context(abtn), "hc-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(abtn), "suggested");
    g_signal_connect(abtn, "clicked", G_CALLBACK(on_apply_res), hc);

    gtk_box_pack_end(GTK_BOX(rrow), abtn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(rrow), hc->res_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), rrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card, FALSE, FALSE, 0);

    return page;
}

/* ==================== PAGE 4: NETWORK ==================== */
static void refresh_network_info(HikmahControl *hc) {
    char ipbuf[128], stbuf[64];
    run_cmd_capture("ip -4 -o addr show scope global 2>/dev/null | awk '{print $2 \": \" $4}' | head -n 1", ipbuf, sizeof(ipbuf));
    if (ipbuf[0]) {
        snprintf(stbuf, sizeof(stbuf), "Connected");
    } else {
        snprintf(stbuf, sizeof(stbuf), "Offline / No IPv4");
        snprintf(ipbuf, sizeof(ipbuf), "No active interface address");
    }
    if (hc->net_status_lbl) gtk_label_set_text(GTK_LABEL(hc->net_status_lbl), stbuf);
    if (hc->net_ip_lbl) gtk_label_set_text(GTK_LABEL(hc->net_ip_lbl), ipbuf);
}

static void on_net_refresh(GtkWidget *b, gpointer d) { (void)b; refresh_network_info((HikmahControl *)d); }
static void on_net_dhcp(GtkWidget *b, gpointer d) {
    (void)b;
    spawn_bg("/usr/bin/markaz -T 'Network DHCP Renew' -e 'sudo dhclient -v eth0; ip -4 addr; echo \"Press Enter...\"; read'");
    refresh_network_info((HikmahControl *)d);
}
static void on_net_ping(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    spawn_bg("/usr/bin/markaz -T 'Internet Test' -e 'ping -c 4 1.1.1.1; echo \"Press Enter...\"; read'");
}

static GtkWidget *build_network_page(HikmahControl *hc) {
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("Network", &inner);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Wired Connection"), FALSE, FALSE, 0);
    GtkWidget *card = make_card();

    GtkWidget *r1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r1), make_row_text("Status", "Live Linux network interface state"), TRUE, TRUE, 0);
    hc->net_status_lbl = gtk_label_new("Checking...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->net_status_lbl), "hc-row-title");
    gtk_box_pack_end(GTK_BOX(r1), hc->net_status_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), r1, FALSE, FALSE, 0);
    add_card_sep(card);

    GtkWidget *r2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r2), make_row_text("IPv4 Address", NULL), TRUE, TRUE, 0);
    hc->net_ip_lbl = gtk_label_new("...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->net_ip_lbl), "hc-row-sub");
    gtk_box_pack_end(GTK_BOX(r2), hc->net_ip_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), r2, FALSE, FALSE, 0);
    add_card_sep(card);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b_ref  = gtk_button_new_with_label("Refresh");
    GtkWidget *b_dhcp = gtk_button_new_with_label("Renew DHCP");
    GtkWidget *b_ping = gtk_button_new_with_label("Test Internet");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_ref),  "hc-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_dhcp), "hc-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_ping), "hc-pill-btn");
    g_signal_connect(b_ref,  "clicked", G_CALLBACK(on_net_refresh), hc);
    g_signal_connect(b_dhcp, "clicked", G_CALLBACK(on_net_dhcp),    hc);
    g_signal_connect(b_ping, "clicked", G_CALLBACK(on_net_ping),    hc);
    gtk_box_pack_start(GTK_BOX(brow), b_ref,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b_dhcp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b_ping, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card, FALSE, FALSE, 0);

    refresh_network_info(hc);
    return page;
}

/* ==================== PAGE 5: USERS ==================== */
static void on_change_pw(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    spawn_bg("/usr/bin/markaz -T 'Change Password' -e 'passwd; echo \"Press Enter...\"; read'");
}
static void on_add_user(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    spawn_bg("/usr/bin/markaz -T 'Add Private User' -e 'echo \"New user home will be locked chmod 700 automatically.\"; read -p \"Username: \" u; sudo adduser \"$u\"; echo \"Press Enter...\"; read'");
}

static GtkWidget *build_users_page(HikmahControl *hc) {
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("Users", &inner);

    gtk_box_pack_start(GTK_BOX(inner), make_group_title("Current Account"), FALSE, FALSE, 0);
    GtkWidget *card = make_card();
    char sub[640];
    snprintf(sub, sizeof(sub), "Home: %s  •  Privacy: Strict Private (chmod 700)", hc->home_dir);
    gtk_box_pack_start(GTK_BOX(card), make_row_text(hc->user_name, sub), FALSE, FALSE, 0);
    add_card_sep(card);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *bpw = gtk_button_new_with_label("Change Password");
    GtkWidget *badd = gtk_button_new_with_label("Add Private User");
    gtk_style_context_add_class(gtk_widget_get_style_context(bpw),  "hc-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(badd), "hc-pill-btn");
    g_signal_connect(bpw,  "clicked", G_CALLBACK(on_change_pw), hc);
    g_signal_connect(badd, "clicked", G_CALLBACK(on_add_user),  hc);
    gtk_box_pack_start(GTK_BOX(brow), bpw,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), badd, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card, FALSE, FALSE, 0);

    return page;
}

/* ==================== PAGE 6: DATE & TIME ==================== */
static gboolean update_dt_cb(gpointer data) {
    HikmahControl *hc = (HikmahControl *)data;
    if (!hc->time_live_lbl) return G_SOURCE_CONTINUE;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) {
        char buf[96];
        strftime(buf, sizeof(buf), "%A, %d %B %Y  •  %I:%M:%S %p", tm);
        gtk_label_set_text(GTK_LABEL(hc->time_live_lbl), buf);
    }
    return G_SOURCE_CONTINUE;
}

static void on_apply_tz(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahControl *hc = (HikmahControl *)data;
    gchar *tz = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hc->tz_combo));
    if (tz && tz[0]) {
        gchar *q = g_shell_quote(tz);
        gchar *cmd = g_strdup_printf(
            "/usr/bin/markaz -T 'Apply Timezone' -e 'sudo ln -sf /usr/share/zoneinfo/%s /etc/localtime && echo %s | sudo tee /etc/timezone >/dev/null && echo \"Timezone updated!\" && sleep 1'",
            tz, q);
        spawn_bg(cmd);
        g_free(cmd);
        g_free(q);
    }
    g_free(tz);
}

static GtkWidget *build_datetime_page(HikmahControl *hc) {
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("Date & Time", &inner);

    GtkWidget *card = make_card();
    hc->time_live_lbl = gtk_label_new("...");
    gtk_label_set_xalign(GTK_LABEL(hc->time_live_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->time_live_lbl), "hc-row-title");
    gtk_box_pack_start(GTK_BOX(card), hc->time_live_lbl, FALSE, FALSE, 0);
    add_card_sep(card);

    GtkWidget *tzrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(tzrow), make_row_text("Time Zone", "Default: Asia/Kolkata (IST)"), TRUE, TRUE, 0);
    hc->tz_combo = gtk_combo_box_text_new();
    const char *tzs[6] = { "Asia/Kolkata", "Asia/Dubai", "Asia/Riyadh", "UTC", "Europe/London", "America/New_York" };
    for (int i = 0; i < 6; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hc->tz_combo), tzs[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hc->tz_combo), 0);

    GtkWidget *ab = gtk_button_new_with_label("Apply");
    gtk_style_context_add_class(gtk_widget_get_style_context(ab), "hc-pill-btn");
    g_signal_connect(ab, "clicked", G_CALLBACK(on_apply_tz), hc);

    gtk_box_pack_end(GTK_BOX(tzrow), ab, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tzrow), hc->tz_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), tzrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), card, FALSE, FALSE, 0);

    update_dt_cb(hc);
    g_timeout_add_seconds(1, update_dt_cb, hc);
    return page;
}

/* ==================== PAGE 7: ABOUT HIKMAH OS ==================== */
static void add_about_row(GtkWidget *card, const char *k, const char *v, bool sep) {
    if (sep) add_card_sep(card);
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *kl = gtk_label_new(k);
    gtk_label_set_xalign(GTK_LABEL(kl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(kl), "hc-row-title");
    GtkWidget *vl = gtk_label_new(v);
    gtk_label_set_xalign(GTK_LABEL(vl), 1.0f);
    gtk_label_set_ellipsize(GTK_LABEL(vl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(vl), "hc-row-sub");
    gtk_box_pack_start(GTK_BOX(r), kl, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(r), vl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(card), r, FALSE, FALSE, 0);
}

static GtkWidget *build_about_page(HikmahControl *hc) {
    (void)hc;
    GtkWidget *inner = NULL;
    GtkWidget *page = wrap_page_scroll("About", &inner);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    if (access(START_ICON_PATH, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(START_ICON_PATH, 54, 54, TRUE, NULL);
        if (pb) {
            gtk_box_pack_start(GTK_BOX(top), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0);
            g_object_unref(pb);
        }
    }
    GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    GtkWidget *t1 = gtk_label_new("Hikmah OS 2.0 (Zahida)");
    gtk_label_set_xalign(GTK_LABEL(t1), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(t1), "hc-about-title");
    GtkWidget *t2 = gtk_label_new("Clean X11 Desktop • Hikmah Shell 2.5");
    gtk_label_set_xalign(GTK_LABEL(t2), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(t2), "hc-row-sub");
    gtk_box_pack_start(GTK_BOX(tcol), t1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tcol), t2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), tcol, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(inner), top, FALSE, FALSE, 4);

    struct utsname uts;
    memset(&uts, 0, sizeof(uts));
    uname(&uts);
    char cpu[160], ram[64];
    run_cmd_capture("awk -F: '/model name/{gsub(/^ +/,\"\",$2); print $2; exit}' /proc/cpuinfo", cpu, sizeof(cpu));
    run_cmd_capture("free -h | awk '/Mem:/{print $2}'", ram, sizeof(ram));

    GtkWidget *card = make_card();
    add_about_row(card, "Device Name",      uts.nodename[0] ? uts.nodename : "hikmah", false);
    add_about_row(card, "OS Name",          "Hikmah OS 2.0 (Zahida)", true);
    add_about_row(card, "Kernel",           uts.release[0] ? uts.release : "Linux", true);
    add_about_row(card, "Processor",        cpu[0] ? cpu : "x86_64", true);
    add_about_row(card, "Memory",           ram[0] ? ram : "2 GiB", true);
    add_about_row(card, "Windowing System", "X11 (Xorg + xfwm4 Compositor)", true);
    add_about_row(card, "App Store",        "github.com/cobragolem-tech/hikmahstore", true);
    gtk_box_pack_start(GTK_BOX(inner), card, FALSE, FALSE, 0);

    return page;
}

/* ==================== SIDEBAR NAVIGATION & MAIN ==================== */
static void on_sidebar_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    HikmahControl *hc = (HikmahControl *)data;
    if (!row) return;
    const char *pg = (const char *)g_object_get_data(G_OBJECT(row), "page-id");
    if (pg) gtk_stack_set_visible_child_name(GTK_STACK(hc->stack), pg);
}

static void add_nav_row(HikmahControl *hc, const char *page_id, const char *icon_name, const char *label) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *ic  = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(ic), 18);
    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);

    gtk_container_add(GTK_CONTAINER(hc->sidebar), row);
    GList *children = gtk_container_get_children(GTK_CONTAINER(hc->sidebar));
    GList *last = g_list_last(children);
    if (last && last->data) {
        g_object_set_data_full(G_OBJECT(last->data), "page-id", g_strdup(page_id), g_free);
    }
    g_list_free(children);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    HikmahControl hc;
    memset(&hc, 0, sizeof(hc));
    const char *un = g_get_user_name();
    const char *hd = g_get_home_dir();
    snprintf(hc.user_name, sizeof(hc.user_name), "%s", (un && un[0]) ? un : "admin");
    snprintf(hc.home_dir,  sizeof(hc.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");

    load_config(&hc);

    hc.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(hc.win, "hikmah-control-win");
    gtk_window_set_title(GTK_WINDOW(hc.win), "Settings");
    gtk_window_set_default_size(GTK_WINDOW(hc.win), 820, 540);
    gtk_window_set_icon_name(GTK_WINDOW(hc.win), "preferences-system");
    g_signal_connect(hc.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    /* GNOME-style HeaderBar */
    GtkWidget *hb = gtk_header_bar_new();
    gtk_widget_set_name(hb, "hc-header");
    gtk_header_bar_set_title(GTK_HEADER_BAR(hb), "Settings");
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(hb), "Hikmah OS 2.0 (Zahida)");
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(hb), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(hc.win), hb);

    GtkWidget *split = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_add(GTK_CONTAINER(hc.win), split);

    /* Left GNOME Sidebar */
    GtkWidget *side_wrap = gtk_scrolled_window_new(NULL, NULL);
    gtk_widget_set_name(side_wrap, "hc-sidebar-wrap");
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(side_wrap), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(side_wrap, 212, -1);

    hc.sidebar = gtk_list_box_new();
    gtk_widget_set_name(hc.sidebar, "hc-sidebar");
    g_signal_connect(hc.sidebar, "row-selected", G_CALLBACK(on_sidebar_selected), &hc);
    gtk_container_add(GTK_CONTAINER(side_wrap), hc.sidebar);
    gtk_box_pack_start(GTK_BOX(split), side_wrap, FALSE, FALSE, 0);

    /* Right Content Stack */
    hc.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hc.stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(hc.stack), 120);
    gtk_box_pack_start(GTK_BOX(split), hc.stack, TRUE, TRUE, 0);

    add_nav_row(&hc, "appearance", "preferences-desktop-theme",     "Appearance");
    add_nav_row(&hc, "taskbar",    "preferences-desktop",           "Taskbar & Tray");
    add_nav_row(&hc, "displays",   "video-display",                 "Displays");
    add_nav_row(&hc, "network",    "network-wired",                 "Network");
    add_nav_row(&hc, "users",      "system-users",                  "Users");
    add_nav_row(&hc, "datetime",   "preferences-system-time",       "Date & Time");
    add_nav_row(&hc, "about",      "help-about",                    "About");

    gtk_stack_add_named(GTK_STACK(hc.stack), build_appearance_page(&hc), "appearance");
    gtk_stack_add_named(GTK_STACK(hc.stack), build_taskbar_page(&hc),    "taskbar");
    gtk_stack_add_named(GTK_STACK(hc.stack), build_displays_page(&hc),   "displays");
    gtk_stack_add_named(GTK_STACK(hc.stack), build_network_page(&hc),    "network");
    gtk_stack_add_named(GTK_STACK(hc.stack), build_users_page(&hc),      "users");
    gtk_stack_add_named(GTK_STACK(hc.stack), build_datetime_page(&hc),   "datetime");
    gtk_stack_add_named(GTK_STACK(hc.stack), build_about_page(&hc),      "about");

    apply_gnome_css(&hc);

    /* Select requested page if passed as CLI arg (e.g. hikmah-control taskbar) */
    int init_row = 0;
    if (argc > 1) {
        const char *arg = argv[1];
        if (strcasecmp(arg, "taskbar") == 0)       init_row = 1;
        else if (strcasecmp(arg, "displays") == 0) init_row = 2;
        else if (strcasecmp(arg, "network") == 0)  init_row = 3;
        else if (strcasecmp(arg, "users") == 0)    init_row = 4;
        else if (strcasecmp(arg, "datetime") == 0) init_row = 5;
        else if (strcasecmp(arg, "about") == 0)    init_row = 6;
    }
    GtkListBoxRow *r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(hc.sidebar), init_row);
    if (r) gtk_list_box_select_row(GTK_LIST_BOX(hc.sidebar), r);

    gtk_widget_show_all(hc.win);
    gtk_main();
    return 0;
}
