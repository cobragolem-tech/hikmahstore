/*
 * Hikmah Settings v2.0 — Display, Wallpaper & Style, Themes (Icons & Cursors),
 *                         Desktop & Taskbar, Sounds & Notifications
 */

#include "hikmah-settings.h"

/* ==================== 1. SOUNDS ==================== */
static void on_vol_changed(GtkRange *r, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int v = (int)(gtk_range_get_value(r) + 0.5);
    char cmd[220], lbl[16];
    snprintf(cmd, sizeof(cmd),
        "pactl set-sink-volume @DEFAULT_SINK@ %d%% 2>/dev/null || "
        "amixer -q sset Master %d%% unmute 2>/dev/null || "
        "amixer -q sset PCM %d%% unmute 2>/dev/null || true", v, v, v);
    hs_spawn_bg(cmd);
    snprintf(lbl, sizeof(lbl), "%d%%", v);
    if (hs->vol_pct_lbl) gtk_label_set_text(GTK_LABEL(hs->vol_pct_lbl), lbl);
}

static void on_vol_mute(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("pactl set-sink-mute @DEFAULT_SINK@ toggle 2>/dev/null || amixer -q sset Master toggle 2>/dev/null || true");
}

static void on_mic_changed(GtkRange *r, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int v = (int)(gtk_range_get_value(r) + 0.5);
    char cmd[220], lbl[16];
    snprintf(cmd, sizeof(cmd),
        "pactl set-source-volume @DEFAULT_SOURCE@ %d%% 2>/dev/null || "
        "amixer -q sset Capture %d%% unmute 2>/dev/null || true", v, v);
    hs_spawn_bg(cmd);
    snprintf(lbl, sizeof(lbl), "%d%%", v);
    if (hs->mic_pct_lbl) gtk_label_set_text(GTK_LABEL(hs->mic_pct_lbl), lbl);
}

static void on_test_sound(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("speaker-test -t sine -f 440 -l 1 2>/dev/null || true");
}

GtkWidget *hs_build_sound_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Sounds", "Output Volume, Microphone Input & Audio Mixer", &inner);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Output (Speakers & Headphones)"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    GtkWidget *vrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(vrow), hs_make_row_text("Master Volume", NULL), FALSE, FALSE, 0);
    hs->vol_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(hs->vol_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(hs->vol_scale), 75.0);
    g_signal_connect(hs->vol_scale, "value-changed", G_CALLBACK(on_vol_changed), hs);
    hs->vol_pct_lbl = gtk_label_new("75%");
    gtk_box_pack_start(GTK_BOX(vrow), hs->vol_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(vrow), hs->vol_pct_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), vrow, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *bm = gtk_button_new_with_label("Mute / Unmute");
    GtkWidget *bt = gtk_button_new_with_label("Test Sound");
    gtk_style_context_add_class(gtk_widget_get_style_context(bm), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(bt), "hs-btn");
    g_signal_connect(bm, "clicked", G_CALLBACK(on_vol_mute),   hs);
    g_signal_connect(bt, "clicked", G_CALLBACK(on_test_sound), hs);
    gtk_box_pack_start(GTK_BOX(brow), bm, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), bt, FALSE, FALSE, 0);
    if (access("/usr/bin/pavucontrol", X_OK) == 0) {
        GtkWidget *bp = gtk_button_new_with_label("Open Volume Mixer");
        gtk_style_context_add_class(gtk_widget_get_style_context(bp), "hs-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(bp), "primary");
        g_signal_connect_swapped(bp, "clicked", G_CALLBACK(hs_spawn_bg), "/usr/bin/pavucontrol");
        gtk_box_pack_end(GTK_BOX(brow), bp, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Input (Microphone)"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    GtkWidget *mrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(mrow), hs_make_row_text("Microphone Level", NULL), FALSE, FALSE, 0);
    hs->mic_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(hs->mic_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(hs->mic_scale), 70.0);
    g_signal_connect(hs->mic_scale, "value-changed", G_CALLBACK(on_mic_changed), hs);
    hs->mic_pct_lbl = gtk_label_new("70%");
    gtk_box_pack_start(GTK_BOX(mrow), hs->mic_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(mrow), hs->mic_pct_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), mrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);
    return page;
}

/* ==================== 2. NOTIFICATIONS ==================== */
static gboolean on_notif_dnd_sw(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->dnd_enabled = st;
    hs_save_and_enforce(hs);
    return FALSE;
}

static void on_notif_test_btn(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("notify-send -a 'Settings' 'Hikmah Notification Test' 'Your Android-style floating toasts are working smoothly!' 2>/dev/null || true");
}

GtkWidget *hs_build_notifications_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Notifications", "Do Not Disturb, Floating Toasts & Clock Badges", &inner);

    GtkWidget *c1 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Do Not Disturb", "Silence floating Android notification toasts & taskbar badge", hs->dnd_enabled, G_CALLBACK(on_notif_dnd_sw), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    GtkWidget *trow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(trow), hs_make_row_text("Test Notification Toast", "Preview bottom-right floating notification banner"), TRUE, TRUE, 0);
    GtkWidget *tb = gtk_button_new_with_label("Send Test");
    gtk_style_context_add_class(gtk_widget_get_style_context(tb), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(tb), "primary");
    g_signal_connect(tb, "clicked", G_CALLBACK(on_notif_test_btn), hs);
    gtk_box_pack_end(GTK_BOX(trow), tb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), trow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);
    return page;
}

/* ==================== 3. DISPLAY (ONE UI LIGHT/DARK, BRIGHTNESS, FONT, TIMEOUT, SCREENSAVER) ==================== */
static void disp_go_main(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->disp_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->disp_stack), "main");
}

static void on_disp_light(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->dark_theme = false;
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
    hs_refresh_icon_and_cursor_lists(hs);
}

static void on_disp_dark(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->dark_theme = true;
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
    hs_refresh_icon_and_cursor_lists(hs);
}

static void on_disp_bright_changed(GtkRange *r, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui || !hs->has_brightness) return;
    int pct = (int)(gtk_range_get_value(r) + 0.5);
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;
    hs->brightness_pct = pct;
    char lbl[16];
    snprintf(lbl, sizeof(lbl), "%d%%", pct);
    if (hs->disp_bright_lbl) gtk_label_set_text(GTK_LABEL(hs->disp_bright_lbl), lbl);

    char cmd[256];
    snprintf(cmd, sizeof(cmd), "sudo -n brightnessctl set %d%% 2>/dev/null || brightnessctl set %d%% 2>/dev/null || true", pct, pct);
    hs_spawn_bg(cmd);
}

static gboolean on_disp_eye_comfort(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->eye_comfort_on = st;
    hs_spawn_bg(st
        ? "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); [ -n \"$OUT\" ] && xrandr --output \"$OUT\" --gamma 1.0:0.88:0.74 2>/dev/null || true"
        : "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); [ -n \"$OUT\" ] && xrandr --output \"$OUT\" --gamma 1.0:1.0:1.0 2>/dev/null || true");
    hs_save_and_enforce(hs);
    return FALSE;
}

static void on_disp_res_changed(GtkComboBox *cb, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui) return;
    gchar *mode = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (mode && strchr(mode, 'x')) {
        gchar *qm = g_shell_quote(mode);
        gchar *cmd = g_strdup_printf(
            "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
            "[ -n \"$OUT\" ] && xrandr --output \"$OUT\" --mode %s 2>/dev/null || true", qm);
        hs_spawn_bg(cmd);
        g_free(cmd); g_free(qm);
    }
    g_free(mode);
}

static void on_disp_zoom_changed(GtkComboBox *cb, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui) return;
    gchar *txt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (txt) {
        int pct = atoi(txt);
        if (pct >= 75 && pct <= 150) {
            hs->display_zoom_pct = pct;
            int dpi = (96 * pct) / 100;
            double factor = (double)pct / 100.0;
            char xr[640];
            snprintf(xr, sizeof(xr), "%s/.Xresources", hs->home_dir);
            FILE *xf = fopen(xr, "w");
            if (xf) { fprintf(xf, "Xft.dpi: %d\n", dpi); fclose(xf); }
            char cmd[512];
            snprintf(cmd, sizeof(cmd),
                "xfconf-query -c xsettings -p /Xft/DPI -n -t int -s %d 2>/dev/null || true; "
                "printf 'Xft.dpi: %d\n' | xrdb -merge 2>/dev/null || true; "
                "gsettings set org.gnome.desktop.interface text-scaling-factor %.2f 2>/dev/null || true; "
                "pkill -USR1 hikmah-taskbar 2>/dev/null || true", dpi, dpi, factor);
            hs_spawn_bg(cmd);
            hs_save_and_enforce(hs);
        }
        g_free(txt);
    }
}

static void font_sync_step_ui(HikmahSettings *hs) {
    const int steps[5] = { 8, 10, 11, 12, 14 };
    for (int i = 0; i < 5; i++) {
        if (!hs->font_step_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(hs->font_step_btns[i]);
        if (hs->font_size == steps[i]) gtk_style_context_add_class(sc, "primary");
        else gtk_style_context_remove_class(sc, "primary");
    }
    if (hs->font_cnt_lbl) {
        char b[24]; snprintf(b, sizeof(b), "%d pt", hs->font_size);
        gtk_label_set_text(GTK_LABEL(hs->font_cnt_lbl), b);
    }
}

static void apply_font_live(HikmahSettings *hs) {
    if (hs->font_size < 7) hs->font_size = 7;
    if (hs->font_size > 24) hs->font_size = 24;
    snprintf(hs->font_name, sizeof(hs->font_name), "%s %d",
             hs->font_family[0] ? hs->font_family : "DejaVu Sans", hs->font_size);
    if (hs->disp_font_sub) gtk_label_set_text(GTK_LABEL(hs->disp_font_sub), hs->font_name);
    font_sync_step_ui(hs);
    hs_save_and_enforce(hs);
}

static void on_font_fam_changed(GtkComboBox *cb, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui) return;
    gchar *fam = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (fam && fam[0]) {
        snprintf(hs->font_family, sizeof(hs->font_family), "%.95s", fam);
        apply_font_live(hs);
    }
    g_free(fam);
}

static void on_font_step_clicked(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->font_size = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "f-sz"));
    apply_font_live(hs);
}

static void on_font_cnt_delta(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int delta = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "f-delta"));
    hs->font_size += delta;
    apply_font_live(hs);
}

static const char *timeout_label_for_sec(int sec) {
    switch (sec) {
        case 15:   return "15 seconds";
        case 30:   return "30 seconds";
        case 60:   return "1 minute";
        case 120:  return "2 minutes";
        case 300:  return "5 minutes";
        case 600:  return "10 minutes";
        case 1800: return "30 minutes";
        default:   return "Never";
    }
}

static void on_timeout_radio_toggled(GtkToggleButton *rb, gpointer d) {
    if (!gtk_toggle_button_get_active(rb)) return;
    HikmahSettings *hs = (HikmahSettings *)d;
    int sec = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(rb), "to-sec"));
    hs->screen_timeout_sec = sec;
    if (hs->disp_timeout_sub) gtk_label_set_text(GTK_LABEL(hs->disp_timeout_sub), timeout_label_for_sec(sec));

    char cmd[320];
    if (sec <= 0) {
        snprintf(cmd, sizeof(cmd),
            "xset s off -dpms 2>/dev/null || true; "
            "xfconf-query -c xfce4-power-manager -p /xfce4-power-manager/dpms-enabled -n -t bool -s false 2>/dev/null || true");
    } else {
        int mins = (sec + 59) / 60;
        snprintf(cmd, sizeof(cmd),
            "xset s %d %d +dpms dpms %d %d %d 2>/dev/null || true; "
            "xfconf-query -c xfce4-power-manager -p /xfce4-power-manager/dpms-enabled -n -t bool -s true 2>/dev/null || true; "
            "xfconf-query -c xfce4-power-manager -p /xfce4-power-manager/dpms-on-ac-off -n -t uint -s %d 2>/dev/null || true",
            sec, sec, sec, sec + 60, sec + 120, mins);
    }
    hs_spawn_bg(cmd);
    hs_save_and_enforce(hs);
}

static const char *saver_label_for_mode(int m) {
    if (m == 1) return "Hikmah Digital Clock";
    if (m == 2) return "Ambient Colours";
    if (m == 3) return "Photo Showcase";
    return "None";
}

static void on_saver_radio_toggled(GtkToggleButton *rb, gpointer d) {
    if (!gtk_toggle_button_get_active(rb)) return;
    HikmahSettings *hs = (HikmahSettings *)d;
    int m = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(rb), "sv-mode"));
    hs->screensaver_mode = m;
    if (hs->disp_saver_sub) gtk_label_set_text(GTK_LABEL(hs->disp_saver_sub), saver_label_for_mode(m));
    hs_save_and_enforce(hs);
}

static void on_saver_preview(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    const char *arg = (hs->screensaver_mode == 2) ? "colours" : (hs->screensaver_mode == 3 ? "photos" : "clock");
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "/usr/bin/hikmah-screensaver %s", arg);
    hs_spawn_bg(cmd);
}

static void disp_open_font(GtkWidget *b, gpointer d)    { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->disp_stack), "font"); }
static void disp_open_timeout(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->disp_stack), "timeout"); }
static void disp_open_saver(GtkWidget *b, gpointer d)   { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->disp_stack), "saver"); }
static void disp_open_xfce_mon(GtkWidget *b, gpointer d){ (void)b; HikmahSettings *hs = d; if (hs->idx_display >= 0) hs_open_embedded_xfce(hs, hs->idx_display, "display"); }

GtkWidget *hs_build_display_page(HikmahSettings *hs) {
    hs->disp_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hs->disp_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hs->disp_stack), 160);

    GtkWidget *inner = NULL;
    GtkWidget *main_pg = hs_wrap_page("Display", "Light & Dark Mode, Brightness, Eye Comfort, Font, Timeout & Screen Saver", &inner);

    /* 1. One UI Light / Dark Mode Cards */
    GtkWidget *c_th = hs_make_card();
    GtkWidget *trow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    hs->disp_light_btn = gtk_button_new_with_label("☀  Light");
    hs->disp_dark_btn  = gtk_button_new_with_label("🌙  Dark");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->disp_light_btn), "hs-theme-card");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->disp_dark_btn),  "hs-theme-card");
    g_signal_connect(hs->disp_light_btn, "clicked", G_CALLBACK(on_disp_light), hs);
    g_signal_connect(hs->disp_dark_btn,  "clicked", G_CALLBACK(on_disp_dark),  hs);
    gtk_box_pack_start(GTK_BOX(trow), hs->disp_light_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(trow), hs->disp_dark_btn,  TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(c_th), trow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c_th, FALSE, FALSE, 0);

    /* 2. Hardware Brightness (ONLY when real backlight exists) + Eye Comfort Shield */
    GtkWidget *c_br = hs_make_card();
    if (hs->has_brightness) {
        GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_box_pack_start(GTK_BOX(brow), hs_make_row_text("Brightness", NULL), FALSE, FALSE, 0);
        hs->disp_bright_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 5.0, 100.0, 1.0);
        gtk_scale_set_draw_value(GTK_SCALE(hs->disp_bright_scale), FALSE);
        gtk_range_set_value(GTK_RANGE(hs->disp_bright_scale), hs->brightness_pct > 0 ? hs->brightness_pct : 80.0);
        g_signal_connect(hs->disp_bright_scale, "value-changed", G_CALLBACK(on_disp_bright_changed), hs);
        char blbl[16];
        snprintf(blbl, sizeof(blbl), "%d%%", hs->brightness_pct > 0 ? hs->brightness_pct : 80);
        hs->disp_bright_lbl = gtk_label_new(blbl);
        gtk_box_pack_start(GTK_BOX(brow), hs->disp_bright_scale, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(brow), hs->disp_bright_lbl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(c_br), brow, FALSE, FALSE, 0);
        hs_add_card_sep(c_br);
    }
    gtk_box_pack_start(GTK_BOX(c_br), hs_make_switch_row("Eye comfort shield", "Reduce blue light with a warm screen filter", hs->eye_comfort_on, G_CALLBACK(on_disp_eye_comfort), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c_br, FALSE, FALSE, 0);

    /* 3. Resolution, Screen Zoom & Multi-Monitor Arrangement */
    GtkWidget *c_rz = hs_make_card();
    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(rrow), hs_make_row_text("Display resolution & ratio", "Active screen resolution"), TRUE, TRUE, 0);
    hs->disp_res_combo = gtk_combo_box_text_new();
    char modes[1024] = "";
    hs_run_capture("xrandr 2>/dev/null | awk '/^[ ]+[0-9]+x[0-9]+/{print $1}' | awk '!seen[$0]++' | head -n 10", modes, sizeof(modes));
    char *sv = NULL, *ln = strtok_r(modes, "\n", &sv);
    int mcnt = 0;
    while (ln) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->disp_res_combo), ln);
        mcnt++;
        ln = strtok_r(NULL, "\n", &sv);
    }
    if (mcnt == 0) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->disp_res_combo), "Auto");
    hs->updating_ui = true;
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->disp_res_combo), 0);
    hs->updating_ui = false;
    g_signal_connect(hs->disp_res_combo, "changed", G_CALLBACK(on_disp_res_changed), hs);
    gtk_box_pack_end(GTK_BOX(rrow), hs->disp_res_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c_rz), rrow, FALSE, FALSE, 0);
    hs_add_card_sep(c_rz);

    GtkWidget *zrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(zrow), hs_make_row_text("Screen zoom", "Scale UI elements & text sharpness (DPI)"), TRUE, TRUE, 0);
    hs->disp_zoom_combo = gtk_combo_box_text_new();
    const char *zopts[4] = { "90% (Compact)", "100% (Default)", "115% (Large)", "125% (Extra Large)" };
    int zact = 1;
    for (int i = 0; i < 4; i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->disp_zoom_combo), zopts[i]);
        if (atoi(zopts[i]) == hs->display_zoom_pct) zact = i;
    }
    hs->updating_ui = true;
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->disp_zoom_combo), zact);
    hs->updating_ui = false;
    g_signal_connect(hs->disp_zoom_combo, "changed", G_CALLBACK(on_disp_zoom_changed), hs);
    gtk_box_pack_end(GTK_BOX(zrow), hs->disp_zoom_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c_rz), zrow, FALSE, FALSE, 0);

    if (hs->idx_display >= 0) {
        hs_add_card_sep(c_rz);
        gtk_box_pack_start(GTK_BOX(c_rz), hs_make_drill_row("video-display-symbolic", "Multiple displays & refresh rate", "Official XFCE Display settings (embedded)", NULL, G_CALLBACK(disp_open_xfce_mon), hs), FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(inner), c_rz, FALSE, FALSE, 0);

    /* 4. Drill-Down Cards: Font Size & Style, Screen Timeout, Screen Saver */
    GtkWidget *c_dr = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c_dr), hs_make_drill_row("preferences-desktop-font-symbolic", "Font size and style", hs->font_name, &hs->disp_font_sub, G_CALLBACK(disp_open_font), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c_dr);
    gtk_box_pack_start(GTK_BOX(c_dr), hs_make_drill_row("preferences-system-time-symbolic", "Screen timeout", timeout_label_for_sec(hs->screen_timeout_sec), &hs->disp_timeout_sub, G_CALLBACK(disp_open_timeout), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c_dr);
    gtk_box_pack_start(GTK_BOX(c_dr), hs_make_drill_row("preferences-desktop-screensaver-symbolic", "Screen saver", saver_label_for_mode(hs->screensaver_mode), &hs->disp_saver_sub, G_CALLBACK(disp_open_saver), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c_dr, FALSE, FALSE, 0);

    /* --- Sub-page A: Font Size and Style (Dynamic Installed Fonts + Step Presets + Custom Counter!) --- */
    GtkWidget *f_in = NULL;
    GtkWidget *font_pg = hs_wrap_subpage("Font size and style", G_CALLBACK(disp_go_main), hs, &f_in);
    GtkWidget *fc = hs_make_card();
    GtkWidget *ffr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(ffr), hs_make_row_text("Font style", "Installed system fonts"), TRUE, TRUE, 0);
    hs->font_fam_combo = gtk_combo_box_text_new();
    char flist[8192] = "";
    hs_run_capture("fc-list : family 2>/dev/null | sed 's/,.*//' | sort -fu | head -n 80", flist, sizeof(flist));
    int fa = 0, fidx = 0;
    if (flist[0]) {
        char *fsv = NULL, *fln = strtok_r(flist, "\n", &fsv);
        while (fln) {
            if (fln[0]) {
                gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->font_fam_combo), fln);
                if (strcasecmp(hs->font_family, fln) == 0) fa = fidx;
                fidx++;
            }
            fln = strtok_r(NULL, "\n", &fsv);
        }
    }
    if (fidx == 0) {
        const char *fb[3] = { "DejaVu Sans", "Sans", "Monospace" };
        for (int i = 0; i < 3; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->font_fam_combo), fb[i]);
    }
    hs->updating_ui = true;
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->font_fam_combo), fa);
    hs->updating_ui = false;
    g_signal_connect(hs->font_fam_combo, "changed", G_CALLBACK(on_font_fam_changed), hs);
    gtk_box_pack_end(GTK_BOX(ffr), hs->font_fam_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fc), ffr, FALSE, FALSE, 0);
    hs_add_card_sep(fc);

    gtk_box_pack_start(GTK_BOX(fc), hs_make_row_text("Font size presets", "Applies across the entire desktop"), FALSE, FALSE, 0);
    GtkWidget *stprow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *st_lbls[5] = { "Small", "Default", "Medium", "Large", "Extra Large" };
    const int st_vals[5]   = { 8, 10, 11, 12, 14 };
    for (int i = 0; i < 5; i++) {
        GtkWidget *sb = gtk_button_new_with_label(st_lbls[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(sb), "hs-btn");
        g_object_set_data(G_OBJECT(sb), "f-sz", GINT_TO_POINTER(st_vals[i]));
        g_signal_connect(sb, "clicked", G_CALLBACK(on_font_step_clicked), hs);
        hs->font_step_btns[i] = sb;
        gtk_box_pack_start(GTK_BOX(stprow), sb, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(fc), stprow, FALSE, FALSE, 2);
    hs_add_card_sep(fc);

    GtkWidget *cntrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(cntrow), hs_make_row_text("Custom font size", "Fine-tune exact point size (7 pt - 24 pt)"), TRUE, TRUE, 0);
    GtkWidget *b_dec = gtk_button_new_with_label("-");
    GtkWidget *b_inc = gtk_button_new_with_label("+");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_dec), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_inc), "hs-btn");
    g_object_set_data(G_OBJECT(b_dec), "f-delta", GINT_TO_POINTER(-1));
    g_object_set_data(G_OBJECT(b_inc), "f-delta", GINT_TO_POINTER(1));
    g_signal_connect(b_dec, "clicked", G_CALLBACK(on_font_cnt_delta), hs);
    g_signal_connect(b_inc, "clicked", G_CALLBACK(on_font_cnt_delta), hs);
    char szb[24];
    snprintf(szb, sizeof(szb), "%d pt", hs->font_size > 0 ? hs->font_size : 10);
    hs->font_cnt_lbl = gtk_label_new(szb);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->font_cnt_lbl), "hs-row-title");
    gtk_box_pack_end(GTK_BOX(cntrow), b_inc, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(cntrow), hs->font_cnt_lbl, FALSE, FALSE, 6);
    gtk_box_pack_end(GTK_BOX(cntrow), b_dec, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fc), cntrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f_in), fc, FALSE, FALSE, 0);
    font_sync_step_ui(hs);

    /* --- Sub-page B: Screen Timeout (including Never!) --- */
    GtkWidget *t_in = NULL;
    GtkWidget *to_pg = hs_wrap_subpage("Screen timeout", G_CALLBACK(disp_go_main), hs, &t_in);
    GtkWidget *tc = hs_make_card();
    const int to_vals[8] = { 15, 30, 60, 120, 300, 600, 1800, 0 };
    GtkWidget *prev_rb = NULL;
    for (int i = 0; i < 8; i++) {
        if (i > 0) hs_add_card_sep(tc);
        GtkWidget *rb = prev_rb
            ? gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(prev_rb), timeout_label_for_sec(to_vals[i]))
            : gtk_radio_button_new_with_label(NULL, timeout_label_for_sec(to_vals[i]));
        prev_rb = rb;
        if (hs->screen_timeout_sec == to_vals[i]) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(rb), TRUE);
        g_object_set_data(G_OBJECT(rb), "to-sec", GINT_TO_POINTER(to_vals[i]));
        g_signal_connect(rb, "toggled", G_CALLBACK(on_timeout_radio_toggled), hs);
        gtk_box_pack_start(GTK_BOX(tc), rb, FALSE, FALSE, 2);
    }
    gtk_box_pack_start(GTK_BOX(t_in), tc, FALSE, FALSE, 0);

    /* --- Sub-page C: Screen Saver (with Live Preview!) --- */
    GtkWidget *s_in = NULL;
    GtkWidget *sv_pg = hs_wrap_subpage("Screen saver", G_CALLBACK(disp_go_main), hs, &s_in);
    GtkWidget *sc = hs_make_card();
    GtkWidget *sv_prev = NULL;
    for (int m = 0; m < 4; m++) {
        if (m > 0) hs_add_card_sep(sc);
        GtkWidget *rb = sv_prev
            ? gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(sv_prev), saver_label_for_mode(m))
            : gtk_radio_button_new_with_label(NULL, saver_label_for_mode(m));
        sv_prev = rb;
        if (hs->screensaver_mode == m) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(rb), TRUE);
        g_object_set_data(G_OBJECT(rb), "sv-mode", GINT_TO_POINTER(m));
        g_signal_connect(rb, "toggled", G_CALLBACK(on_saver_radio_toggled), hs);
        gtk_box_pack_start(GTK_BOX(sc), rb, FALSE, FALSE, 2);
    }
    gtk_box_pack_start(GTK_BOX(s_in), sc, FALSE, FALSE, 0);

    GtkWidget *pbtn = gtk_button_new_with_label("Preview Screen Saver");
    gtk_style_context_add_class(gtk_widget_get_style_context(pbtn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(pbtn), "primary");
    g_signal_connect(pbtn, "clicked", G_CALLBACK(on_saver_preview), hs);
    gtk_box_pack_start(GTK_BOX(s_in), pbtn, FALSE, FALSE, 6);

    gtk_stack_add_named(GTK_STACK(hs->disp_stack), main_pg, "main");
    gtk_stack_add_named(GTK_STACK(hs->disp_stack), font_pg, "font");
    gtk_stack_add_named(GTK_STACK(hs->disp_stack), to_pg,   "timeout");
    gtk_stack_add_named(GTK_STACK(hs->disp_stack), sv_pg,   "saver");
    return hs->disp_stack;
}

/* ==================== 4. WALLPAPER & STYLE (HOME/LOCK WALLPAPER + SYSTEM-WIDE COLOR PALETTE!) ==================== */
static void apply_wallpaper_live(HikmahSettings *hs) {
    if (!hs->wallpaper[0]) snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%s", DEFAULT_WALLPAPER);
    gchar *q = g_shell_quote(hs->wallpaper);
    gchar *cmd = g_strdup_printf(
        "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
        "for m in \"monitor${OUT}\" monitorVirtual-1 monitor0; do "
        "  xfconf-query -c xfce4-desktop -p \"/backdrop/screen0/$m/workspace0/image-style\" -n -t int -s %d 2>/dev/null || true; "
        "  xfconf-query -c xfce4-desktop -p \"/backdrop/screen0/$m/workspace0/last-image\" -n -t string -s %s 2>/dev/null || true; "
        "done; xfdesktop --reload 2>/dev/null || true",
        hs->wallpaper_style, q);
    hs_spawn_bg(cmd);
    g_free(cmd); g_free(q);
    if (hs->wall_home_lbl) gtk_label_set_text(GTK_LABEL(hs->wall_home_lbl), hs->wallpaper);
    hs_save_and_enforce(hs);
}

static void sync_lock_wallpaper_live(const char *src) {
    if (!src || !src[0]) {
        unlink("/var/cache/hikmah-greeter/lock-wallpaper");
        return;
    }
    FILE *in = fopen(src, "rb");
    if (!in) return;
    const char *tmp = "/var/cache/hikmah-greeter/lock-wallpaper.tmp";
    const char *dst = "/var/cache/hikmah-greeter/lock-wallpaper";
    FILE *out = fopen(tmp, "wb");
    if (!out) { fclose(in); return; }
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    chmod(tmp, 0644);
    rename(tmp, dst);
}

static void pick_wall_file(HikmahSettings *hs, bool is_lock) {
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        is_lock ? "Choose Lock Screen Wallpaper" : "Choose Home Screen Wallpaper",
        GTK_WINDOW(hs->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Apply", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Images (PNG, JPG, WebP)");
    gtk_file_filter_add_pattern(flt, "*.png");
    gtk_file_filter_add_pattern(flt, "*.jpg");
    gtk_file_filter_add_pattern(flt, "*.jpeg");
    gtk_file_filter_add_pattern(flt, "*.webp");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            if (is_lock) {
                snprintf(hs->lock_wallpaper, sizeof(hs->lock_wallpaper), "%.511s", fn);
                sync_lock_wallpaper_live(hs->lock_wallpaper);
                if (hs->wall_lock_lbl) gtk_label_set_text(GTK_LABEL(hs->wall_lock_lbl), hs->lock_wallpaper);
                hs_save_and_enforce(hs);
            } else {
                snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%.511s", fn);
                apply_wallpaper_live(hs);
            }
            g_free(fn);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_pick_home_wall(GtkWidget *b, gpointer d) { (void)b; pick_wall_file((HikmahSettings *)d, false); }
static void on_pick_lock_wall(GtkWidget *b, gpointer d) { (void)b; pick_wall_file((HikmahSettings *)d, true); }
static void on_wall_reset_def(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%s", DEFAULT_WALLPAPER);
    snprintf(hs->lock_wallpaper, sizeof(hs->lock_wallpaper), "%s", DEFAULT_WALLPAPER);
    sync_lock_wallpaper_live(NULL);
    hs->wallpaper_style = 5;
    if (hs->wall_lock_lbl) gtk_label_set_text(GTK_LABEL(hs->wall_lock_lbl), hs->lock_wallpaper);
    apply_wallpaper_live(hs);
}

static void on_wall_style_chg(GtkComboBox *cb, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui) return;
    gchar *txt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (txt) {
        if (strstr(txt, "Zoom")) hs->wallpaper_style = 5;
        else if (strstr(txt, "Scaled")) hs->wallpaper_style = 4;
        else if (strstr(txt, "Stretch")) hs->wallpaper_style = 3;
        else if (strstr(txt, "Center")) hs->wallpaper_style = 1;
        else if (strstr(txt, "Tile")) hs->wallpaper_style = 2;
        g_free(txt);
        apply_wallpaper_live(hs);
    }
}

void hs_wallpaper_on_enter(HikmahSettings *hs) {
    char cur[512] = "";
    hs_run_capture("xfconf-query -c xfce4-desktop -l -v 2>/dev/null | awk '/last-image/{$1=""; sub(/^ +/,""); print; exit}'", cur, sizeof(cur));
    if (cur[0] && access(cur, R_OK) == 0) {
        snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%.511s", cur);
        if (hs->wall_home_lbl) gtk_label_set_text(GTK_LABEL(hs->wall_home_lbl), hs->wallpaper);
    }
    hs_palette_refresh_ui(hs);
}

void hs_palette_refresh_ui(HikmahSettings *hs) {
    const char *cur = hs->accent_color[0] ? hs->accent_color : DEFAULT_ACCENT;
    for (int i = 0; i < 6; i++) {
        if (!hs->pal_btns[i]) continue;
        const char *hex = (const char *)g_object_get_data(G_OBJECT(hs->pal_btns[i]), "pal-hex");
        GtkStyleContext *sc = gtk_widget_get_style_context(hs->pal_btns[i]);
        if (hex && strcasecmp(hex, cur) == 0) gtk_style_context_add_class(sc, "primary");
        else gtk_style_context_remove_class(sc, "primary");
    }
}

static void on_palette_swatch(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    const char *hex = (const char *)g_object_get_data(G_OBJECT(b), "pal-hex");
    if (!hex || hex[0] != '#') return;
    snprintf(hs->accent_color, sizeof(hs->accent_color), "%.15s", hex);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
    hs_palette_refresh_ui(hs);
}

static void on_palette_custom(GtkColorChooser *cc, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    GdkRGBA c;
    gtk_color_chooser_get_rgba(cc, &c);
    snprintf(hs->accent_color, sizeof(hs->accent_color), "#%02x%02x%02x",
             (int)(c.red * 255.0 + 0.5), (int)(c.green * 255.0 + 0.5), (int)(c.blue * 255.0 + 0.5));
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
}

static gboolean on_dim_wall_sw(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->dim_wallpaper_dark = st;
    hs_save_and_enforce(hs);
    return FALSE;
}

GtkWidget *hs_build_wallpaper_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Wallpaper and style", "Home & Lock Screen Wallpapers and System Colour Palette", &inner);

    /* Change Wallpapers Card */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Wallpapers"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    GtkWidget *hr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->wall_home_lbl = gtk_label_new(hs->wallpaper[0] ? hs->wallpaper : DEFAULT_WALLPAPER);
    gtk_label_set_xalign(GTK_LABEL(hs->wall_home_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hs->wall_home_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->wall_home_lbl), "hs-row-sub");
    GtkWidget *bh = gtk_button_new_with_label("Home Wallpaper...");
    gtk_style_context_add_class(gtk_widget_get_style_context(bh), "hs-btn");
    g_signal_connect(bh, "clicked", G_CALLBACK(on_pick_home_wall), hs);
    gtk_box_pack_start(GTK_BOX(hr), hs_make_row_text("Home screen", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hr), hs->wall_home_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hr), bh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), hr, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *lr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->wall_lock_lbl = gtk_label_new(hs->lock_wallpaper[0] ? hs->lock_wallpaper : DEFAULT_WALLPAPER);
    gtk_label_set_xalign(GTK_LABEL(hs->wall_lock_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hs->wall_lock_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->wall_lock_lbl), "hs-row-sub");
    GtkWidget *bl = gtk_button_new_with_label("Lock Wallpaper...");
    gtk_style_context_add_class(gtk_widget_get_style_context(bl), "hs-btn");
    g_signal_connect(bl, "clicked", G_CALLBACK(on_pick_lock_wall), hs);
    gtk_box_pack_start(GTK_BOX(lr), hs_make_row_text("Lock screen", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(lr), hs->wall_lock_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(lr), bl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), lr, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *sr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(sr), hs_make_row_text("Wallpaper fit style", NULL), TRUE, TRUE, 0);
    hs->wall_style_combo = gtk_combo_box_text_new();
    const char *ws[5] = { "Zoom / Fill", "Scaled (Fit)", "Stretched", "Centered", "Tiled" };
    for (int i = 0; i < 5; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->wall_style_combo), ws[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->wall_style_combo), 0);
    g_signal_connect(hs->wall_style_combo, "changed", G_CALLBACK(on_wall_style_chg), hs);
    GtkWidget *bd = gtk_button_new_with_label("Default");
    gtk_style_context_add_class(gtk_widget_get_style_context(bd), "hs-btn");
    g_signal_connect(bd, "clicked", G_CALLBACK(on_wall_reset_def), hs);
    gtk_box_pack_end(GTK_BOX(sr), bd, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(sr), hs->wall_style_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), sr, FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Dim wallpaper when Dark mode is on", "Subtly softens bright desktop wallpapers in Dark mode", hs->dim_wallpaper_dark, G_CALLBACK(on_dim_wall_sw), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    /* Whole-System Color Palette Card (Fixes Thunar blue selections too!) */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Colour palette"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    GtkWidget *prow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *pals[6][2] = {
        { "Ocean",   "#3b82f6" },
        { "Emerald", "#10b981" },
        { "Violet",  "#8b5cf6" },
        { "Crimson", "#f43f5e" },
        { "Amber",   "#f59e0b" },
        { "Teal",    "#14b8a6" }
    };
    for (int i = 0; i < 6; i++) {
        GtkWidget *pb = gtk_button_new_with_label(pals[i][0]);
        gtk_style_context_add_class(gtk_widget_get_style_context(pb), "hs-btn");
        g_object_set_data(G_OBJECT(pb), "pal-hex", (gpointer)pals[i][1]);
        g_signal_connect(pb, "clicked", G_CALLBACK(on_palette_swatch), hs);
        hs->pal_btns[i] = pb;
        gtk_box_pack_start(GTK_BOX(prow), pb, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c2), prow, FALSE, FALSE, 0);
    hs_add_card_sep(c2);

    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(crow), hs_make_row_text("Custom colour palette", "Updates selections, borders, toggles & highlights across the entire OS"), TRUE, TRUE, 0);
    GdkRGBA ic = { 0.23, 0.51, 0.96, 1.0 };
    gdk_rgba_parse(&ic, hs->accent_color[0] ? hs->accent_color : DEFAULT_ACCENT);
    GtkWidget *cbtn = gtk_color_button_new_with_rgba(&ic);
    g_signal_connect(cbtn, "color-set", G_CALLBACK(on_palette_custom), hs);
    gtk_box_pack_end(GTK_BOX(crow), cbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), crow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);
    hs_palette_refresh_ui(hs);
    return page;
}

/* ==================== 5. THEMES (ICONS & CURSORS ONLY — ZIP UPLOADER) ==================== */
static bool dir_has_cursor_files(const char *theme_dir) {
    char cdir[640];
    snprintf(cdir, sizeof(cdir), "%s/cursors", theme_dir);
    DIR *d = opendir(cdir);
    if (!d) return false;
    struct dirent *de;
    bool ok = false;
    while ((de = readdir(d)) != NULL) { if (de->d_name[0] != '.') { ok = true; break; } }
    closedir(d);
    return ok;
}

static bool dir_has_icon_index(const char *theme_dir) {
    char idx[640];
    snprintf(idx, sizeof(idx), "%s/index.theme", theme_dir);
    FILE *f = fopen(idx, "r");
    if (!f) return false;
    bool hs_sec = false, hs_dir = false;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "[Icon Theme]")) hs_sec = true;
        if (strncmp(line, "Directories=", 12) == 0 && line[12] != '\n' && line[12] != '\r' && line[12] != 0) hs_dir = true;
    }
    fclose(f);
    return (hs_sec && hs_dir);
}

static bool pack_exists(PackEntry *arr, int cnt, const char *name) {
    for (int i = 0; i < cnt; i++) if (strcasecmp(arr[i].name, name) == 0) return true;
    return false;
}

static void scan_packs_in_dir(HikmahSettings *hs, const char *base_dir, bool is_custom_dir) {
    DIR *d = opendir(base_dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (strcasecmp(de->d_name, "hicolor") == 0 || strcasecmp(de->d_name, "locolor") == 0 || strcasecmp(de->d_name, "default") == 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%.360s/%.127s", base_dir, de->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        bool is_cur = dir_has_cursor_files(full);
        bool is_ico = dir_has_icon_index(full);
        char mark[640];
        snprintf(mark, sizeof(mark), "%s/.hikmah-custom", full);
        bool cflag = is_custom_dir || (access(mark, F_OK) == 0);

        if (is_ico && hs->icon_pack_count < MAX_PACKS && !pack_exists(hs->icon_packs, hs->icon_pack_count, de->d_name)) {
            PackEntry *p = &hs->icon_packs[hs->icon_pack_count++];
            memset(p, 0, sizeof(*p));
            snprintf(p->name, sizeof(p->name), "%.127s", de->d_name);
            snprintf(p->path, sizeof(p->path), "%.511s", full);
            p->is_default = (strcasecmp(de->d_name, DEFAULT_ICON_THEME) == 0);
            p->is_custom  = (!p->is_default && cflag);
        }
        if (is_cur && hs->cursor_pack_count < MAX_PACKS && !pack_exists(hs->cursor_packs, hs->cursor_pack_count, de->d_name)) {
            PackEntry *p = &hs->cursor_packs[hs->cursor_pack_count++];
            memset(p, 0, sizeof(*p));
            snprintf(p->name, sizeof(p->name), "%.127s", de->d_name);
            snprintf(p->path, sizeof(p->path), "%.511s", full);
            p->is_default = (strcasecmp(de->d_name, DEFAULT_CURSOR_THEME) == 0);
            p->is_custom  = (!p->is_default && cflag);
        }
    }
    closedir(d);
}

static int cmp_packs(const void *a, const void *b) {
    const PackEntry *pa = (const PackEntry *)a, *pb = (const PackEntry *)b;
    if (pa->is_default != pb->is_default) return pa->is_default ? -1 : 1;
    return strcasecmp(pa->name, pb->name);
}

static void on_icon_row_sel(GtkListBox *lb, GtkListBoxRow *row, gpointer d) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui || !row) return;
    const char *name = (const char *)g_object_get_data(G_OBJECT(row), "pack-name");
    bool custom = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "pack-custom")) != 0;
    if (!name || !name[0]) return;
    snprintf(hs->sel_icon_pack, sizeof(hs->sel_icon_pack), "%.127s", name);
    if (hs->icon_del_btn) gtk_widget_set_sensitive(hs->icon_del_btn, custom ? TRUE : FALSE);
    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%.127s", name);
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);
    if (hs->icon_status_lbl) {
        char st[256];
        snprintf(st, sizeof(st), "Active Icon Pack: %s", hs->icon_theme_active);
        gtk_label_set_text(GTK_LABEL(hs->icon_status_lbl), st);
    }
}

static void on_cursor_row_sel(GtkListBox *lb, GtkListBoxRow *row, gpointer d) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui || !row) return;
    const char *name = (const char *)g_object_get_data(G_OBJECT(row), "pack-name");
    bool custom = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "pack-custom")) != 0;
    if (!name || !name[0]) return;
    snprintf(hs->sel_cursor_pack, sizeof(hs->sel_cursor_pack), "%.127s", name);
    if (hs->cursor_del_btn) gtk_widget_set_sensitive(hs->cursor_del_btn, custom ? TRUE : FALSE);
    snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%.127s", name);
    hs_save_and_enforce(hs);
    if (hs->cursor_status_lbl) {
        char st[192];
        snprintf(st, sizeof(st), "Active Cursor Pack: %s (%dpx)", hs->cursor_theme, hs->cursor_size);
        gtk_label_set_text(GTK_LABEL(hs->cursor_status_lbl), st);
    }
}

static void on_icon_def(GtkWidget *b, gpointer d)   { (void)b; HikmahSettings *hs = d; snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME); hs_resolve_smart_icon_theme(hs); hs_save_and_enforce(hs); hs_refresh_icon_and_cursor_lists(hs); }
static void on_cursor_def(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%s", DEFAULT_CURSOR_THEME); hs->cursor_size = 24; hs_save_and_enforce(hs); hs_refresh_icon_and_cursor_lists(hs); }
static void on_cur_sz_chg(GtkComboBox *cb, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui) return;
    gchar *t = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (t) { int sz = atoi(t); if (sz == 24 || sz == 32 || sz == 48) { hs->cursor_size = sz; hs_save_and_enforce(hs); } g_free(t); }
}

static void upload_pack_zip(HikmahSettings *hs, const char *kind) {
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        strcmp(kind, "cursor") == 0 ? "Upload Cursor Pack (.zip)" : "Upload Icon Pack (.zip)",
        GTK_WINDOW(hs->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Upload", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "ZIP Archives (*.zip)");
    gtk_file_filter_add_pattern(flt, "*.zip");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *z = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (z && z[0]) {
            gchar *qz = g_shell_quote(z);
            gchar *cmd = g_strdup_printf("sudo -n /usr/bin/hikmah-theme-helper install-%s %s 2>&1 || /usr/bin/hikmah-theme-helper install-%s %s 2>&1", kind, qz, kind, qz);
            char out[512] = "";
            hs_run_capture(cmd, out, sizeof(out));
            g_free(cmd); g_free(qz); g_free(z);
            if (strncmp(out, "OK:", 3) == 0) {
                if (strcmp(kind, "icon") == 0) { snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%.127s", out + 3); hs_resolve_smart_icon_theme(hs); }
                else snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%.127s", out + 3);
                hs_save_and_enforce(hs);
                hs_refresh_icon_and_cursor_lists(hs);
                hs_show_alert(hs, GTK_MESSAGE_INFO, "Pack Installed", "Validated, installed & applied system-wide!");
            } else {
                hs_show_alert(hs, GTK_MESSAGE_ERROR, "Not Supported", out[0] ? out : "Invalid ZIP structure.");
            }
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_ico_up(GtkWidget *b, gpointer d) { (void)b; upload_pack_zip((HikmahSettings *)d, "icon"); }
static void on_cur_up(GtkWidget *b, gpointer d) { (void)b; upload_pack_zip((HikmahSettings *)d, "cursor"); }

static void remove_pack(HikmahSettings *hs, const char *kind, const char *name) {
    if (!name || !name[0]) return;
    gchar *qn = g_shell_quote(name);
    gchar *cmd = g_strdup_printf("sudo -n /usr/bin/hikmah-theme-helper remove %s 2>&1 || /usr/bin/hikmah-theme-helper remove %s 2>&1", qn, qn);
    char out[256] = "";
    hs_run_capture(cmd, out, sizeof(out));
    g_free(cmd); g_free(qn);
    if (strncmp(out, "OK:", 3) == 0) {
        if (strcmp(kind, "icon") == 0 && strcasecmp(hs->icon_theme_pref, name) == 0) { snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME); hs_resolve_smart_icon_theme(hs); hs_save_and_enforce(hs); }
        else if (strcmp(kind, "cursor") == 0 && strcasecmp(hs->cursor_theme, name) == 0) { snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%s", DEFAULT_CURSOR_THEME); hs_save_and_enforce(hs); }
        hs_refresh_icon_and_cursor_lists(hs);
    } else {
        hs_show_alert(hs, GTK_MESSAGE_WARNING, "Cannot Remove", out[0] ? out : "Protected system pack.");
    }
}

static void on_ico_del(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; remove_pack(hs, "icon", hs->sel_icon_pack); }
static void on_cur_del(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; remove_pack(hs, "cursor", hs->sel_cursor_pack); }

void hs_refresh_icon_and_cursor_lists(HikmahSettings *hs) {
    hs->icon_pack_count = 0; hs->cursor_pack_count = 0;
    char ud[640];
    snprintf(ud, sizeof(ud), "%s/.local/share/icons", hs->home_dir);
    scan_packs_in_dir(hs, ud, true);
    scan_packs_in_dir(hs, "/usr/share/icons", false);
    qsort(hs->icon_packs, (size_t)hs->icon_pack_count, sizeof(PackEntry), cmp_packs);
    qsort(hs->cursor_packs, (size_t)hs->cursor_pack_count, sizeof(PackEntry), cmp_packs);

    hs->updating_ui = true;
    if (hs->icon_list_box) {
        GList *old = gtk_container_get_children(GTK_CONTAINER(hs->icon_list_box));
        for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(old);
        GtkListBoxRow *sr = NULL; bool sc = false;
        for (int i = 0; i < hs->icon_pack_count; i++) {
            PackEntry *p = &hs->icon_packs[i];
            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            char txt[180];
            if (p->is_default) snprintf(txt, sizeof(txt), "Default (%s)", p->name);
            else if (p->is_custom) snprintf(txt, sizeof(txt), "%s  [Custom]", p->name);
            else snprintf(txt, sizeof(txt), "%s", p->name);
            GtkWidget *l = gtk_label_new(txt);
            gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-title");
            gtk_box_pack_start(GTK_BOX(row), hs_make_icon("folder", 20), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(row), l, TRUE, TRUE, 0);
            if (strcasecmp(p->name, hs->icon_theme_active) == 0) {
                GtkWidget *bdg = gtk_label_new("Active");
                gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hs-badge");
                gtk_box_pack_end(GTK_BOX(row), bdg, FALSE, FALSE, 0);
            }
            gtk_container_add(GTK_CONTAINER(hs->icon_list_box), row);
            GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->icon_list_box));
            GtkListBoxRow *lbr = GTK_LIST_BOX_ROW(g_list_last(ch)->data);
            g_list_free(ch);
            g_object_set_data_full(G_OBJECT(lbr), "pack-name", g_strdup(p->name), g_free);
            g_object_set_data(G_OBJECT(lbr), "pack-custom", GINT_TO_POINTER(p->is_custom ? 1 : 0));
            if (strcasecmp(p->name, hs->icon_theme_active) == 0) { sr = lbr; sc = p->is_custom; snprintf(hs->sel_icon_pack, sizeof(hs->sel_icon_pack), "%.127s", p->name); }
        }
        gtk_widget_show_all(hs->icon_list_box);
        if (sr) gtk_list_box_select_row(GTK_LIST_BOX(hs->icon_list_box), sr);
        if (hs->icon_del_btn) gtk_widget_set_sensitive(hs->icon_del_btn, sc ? TRUE : FALSE);
        if (hs->icon_status_lbl) {
            char st[256]; snprintf(st, sizeof(st), "Active Icon Pack: %s", hs->icon_theme_active);
            gtk_label_set_text(GTK_LABEL(hs->icon_status_lbl), st);
        }
    }
    if (hs->cursor_list_box) {
        GList *old = gtk_container_get_children(GTK_CONTAINER(hs->cursor_list_box));
        for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(old);
        GtkListBoxRow *sr = NULL; bool sc = false;
        for (int i = 0; i < hs->cursor_pack_count; i++) {
            PackEntry *p = &hs->cursor_packs[i];
            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            char txt[180];
            if (p->is_default) snprintf(txt, sizeof(txt), "Default (%s)", p->name);
            else if (p->is_custom) snprintf(txt, sizeof(txt), "%s  [Custom]", p->name);
            else snprintf(txt, sizeof(txt), "%s", p->name);
            GtkWidget *l = gtk_label_new(txt);
            gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-title");
            gtk_box_pack_start(GTK_BOX(row), hs_make_icon("input-mouse-symbolic", 18), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(row), l, TRUE, TRUE, 0);
            if (strcasecmp(p->name, hs->cursor_theme) == 0) {
                GtkWidget *bdg = gtk_label_new("Active");
                gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hs-badge");
                gtk_box_pack_end(GTK_BOX(row), bdg, FALSE, FALSE, 0);
            }
            gtk_container_add(GTK_CONTAINER(hs->cursor_list_box), row);
            GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->cursor_list_box));
            GtkListBoxRow *lbr = GTK_LIST_BOX_ROW(g_list_last(ch)->data);
            g_list_free(ch);
            g_object_set_data_full(G_OBJECT(lbr), "pack-name", g_strdup(p->name), g_free);
            g_object_set_data(G_OBJECT(lbr), "pack-custom", GINT_TO_POINTER(p->is_custom ? 1 : 0));
            if (strcasecmp(p->name, hs->cursor_theme) == 0) { sr = lbr; sc = p->is_custom; snprintf(hs->sel_cursor_pack, sizeof(hs->sel_cursor_pack), "%.127s", p->name); }
        }
        gtk_widget_show_all(hs->cursor_list_box);
        if (sr) gtk_list_box_select_row(GTK_LIST_BOX(hs->cursor_list_box), sr);
        if (hs->cursor_del_btn) gtk_widget_set_sensitive(hs->cursor_del_btn, sc ? TRUE : FALSE);
        if (hs->cursor_status_lbl) {
            char st[192]; snprintf(st, sizeof(st), "Active Cursor Pack: %s (%dpx)", hs->cursor_theme, hs->cursor_size);
            gtk_label_set_text(GTK_LABEL(hs->cursor_status_lbl), st);
        }
    }
    hs->updating_ui = false;
}

GtkWidget *hs_build_themes_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Themes", "Customize System Icons & Mouse Cursors (.zip Packs)", &inner);

    GtkWidget *nb = gtk_notebook_new();
    /* Icons Tab */
    GtkWidget *ipg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(ipg), 10);
    GtkWidget *ib = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *ia = gtk_button_new_with_label("+ Add Icon Pack (.zip)");
    GtkWidget *id = gtk_button_new_with_label("Default (Tango)");
    hs->icon_del_btn = gtk_button_new_with_label("Remove");
    gtk_style_context_add_class(gtk_widget_get_style_context(ia), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(ia), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(id), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_del_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_del_btn), "danger");
    gtk_widget_set_sensitive(hs->icon_del_btn, FALSE);
    g_signal_connect(ia, "clicked", G_CALLBACK(on_ico_up),  hs);
    g_signal_connect(id, "clicked", G_CALLBACK(on_icon_def), hs);
    g_signal_connect(hs->icon_del_btn, "clicked", G_CALLBACK(on_ico_del), hs);
    gtk_box_pack_start(GTK_BOX(ib), ia, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), id, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(ib), hs->icon_del_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ipg), ib, FALSE, FALSE, 0);
    hs->icon_status_lbl = gtk_label_new("Active Icon Pack: Tango");
    gtk_label_set_xalign(GTK_LABEL(hs->icon_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(ipg), hs->icon_status_lbl, FALSE, FALSE, 0);
    GtkWidget *isc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(isc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(isc), FALSE);
    gtk_widget_set_size_request(isc, -1, 240);
    hs->icon_list_box = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_list_box), "hs-pack-list");
    g_signal_connect(hs->icon_list_box, "row-selected", G_CALLBACK(on_icon_row_sel), hs);
    gtk_container_add(GTK_CONTAINER(isc), hs->icon_list_box);
    gtk_box_pack_start(GTK_BOX(ipg), isc, TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), ipg, gtk_label_new("Icons"));

    /* Cursors Tab */
    GtkWidget *cpg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(cpg), 10);
    GtkWidget *cb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *ca = gtk_button_new_with_label("+ Add Cursor Pack (.zip)");
    GtkWidget *cd = gtk_button_new_with_label("Default");
    hs->cursor_del_btn = gtk_button_new_with_label("Remove");
    gtk_style_context_add_class(gtk_widget_get_style_context(ca), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(ca), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(cd), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_del_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_del_btn), "danger");
    gtk_widget_set_sensitive(hs->cursor_del_btn, FALSE);
    g_signal_connect(ca, "clicked", G_CALLBACK(on_cur_up),     hs);
    g_signal_connect(cd, "clicked", G_CALLBACK(on_cursor_def), hs);
    g_signal_connect(hs->cursor_del_btn, "clicked", G_CALLBACK(on_cur_del), hs);
    gtk_box_pack_start(GTK_BOX(cb), ca, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cb), cd, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(cb), hs->cursor_del_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cpg), cb, FALSE, FALSE, 0);
    GtkWidget *csr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->cursor_status_lbl = gtk_label_new("Active Cursor Pack: Adwaita (24px)");
    gtk_label_set_xalign(GTK_LABEL(hs->cursor_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_status_lbl), "hs-row-sub");
    hs->cursor_size_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->cursor_size_combo), "24 px (Normal)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->cursor_size_combo), "32 px (Medium)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->cursor_size_combo), "48 px (Large)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->cursor_size_combo), hs->cursor_size >= 48 ? 2 : (hs->cursor_size >= 32 ? 1 : 0));
    g_signal_connect(hs->cursor_size_combo, "changed", G_CALLBACK(on_cur_sz_chg), hs);
    gtk_box_pack_start(GTK_BOX(csr), hs->cursor_status_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(csr), hs->cursor_size_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cpg), csr, FALSE, FALSE, 0);
    GtkWidget *csc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(csc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(csc), FALSE);
    gtk_widget_set_size_request(csc, -1, 240);
    hs->cursor_list_box = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_list_box), "hs-pack-list");
    g_signal_connect(hs->cursor_list_box, "row-selected", G_CALLBACK(on_cursor_row_sel), hs);
    gtk_container_add(GTK_CONTAINER(csc), hs->cursor_list_box);
    gtk_box_pack_start(GTK_BOX(cpg), csc, TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), cpg, gtk_label_new("Cursors"));

    gtk_box_pack_start(GTK_BOX(inner), nb, TRUE, TRUE, 0);
    hs_refresh_icon_and_cursor_lists(hs);
    return page;
}

/* ==================== 6. DESKTOP & TASKBAR (HOME SCREEN + SHELL TINT) ==================== */
static gboolean on_dk_lock(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahSettings *hs = d; hs->locked = st; hs_save_and_enforce(hs); return FALSE; }
static gboolean on_dk_peek(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahSettings *hs = d; hs->enable_hover_peek = st; hs_save_and_enforce(hs); return FALSE; }

static gboolean on_autohide_switch(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahSettings *hs = d; hs->intelligent_autohide = st; hs_save_and_enforce(hs); return FALSE; }
static gboolean on_dk_home_ic(GtkSwitch *s, gboolean st, gpointer d) { (void)s; (void)d; hs_spawn_bg(st ? "xfconf-query -c xfce4-desktop -p /desktop-icons/file-icons/show-home -n -t bool -s true 2>/dev/null || true" : "xfconf-query -c xfce4-desktop -p /desktop-icons/file-icons/show-home -n -t bool -s false 2>/dev/null || true"); return FALSE; }
static gboolean on_dk_trash_ic(GtkSwitch *s, gboolean st, gpointer d){ (void)s; (void)d; hs_spawn_bg(st ? "xfconf-query -c xfce4-desktop -p /desktop-icons/file-icons/show-trash -n -t bool -s true 2>/dev/null || true" : "xfconf-query -c xfce4-desktop -p /desktop-icons/file-icons/show-trash -n -t bool -s false 2>/dev/null || true"); return FALSE; }

static void on_dk_ic_sz(GtkComboBox *cb, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->updating_ui) return;
    gchar *t = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (t) {
        int sz = atoi(t);
        if (sz >= 24 && sz <= 96) {
            hs->desktop_icon_size = sz;
            char cmd[192];
            snprintf(cmd, sizeof(cmd), "xfconf-query -c xfce4-desktop -p /desktop-icons/icon-size -n -t uint -s %d 2>/dev/null || true", sz);
            hs_spawn_bg(cmd);
            hs_save_and_enforce(hs);
        }
        g_free(t);
    }
}

static void on_tb_tint_sw(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    const char *hex = (const char *)g_object_get_data(G_OBJECT(b), "tint-hex");
    if (!hex) return;
    if (strcmp(hex, "auto") == 0) hs->use_custom_color = false;
    else { hs->use_custom_color = true; snprintf(hs->custom_color, sizeof(hs->custom_color), "%.15s", hex); }
    hs_save_and_enforce(hs);
}

static void on_tb_tint_custom(GtkColorChooser *cc, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    GdkRGBA c;
    gtk_color_chooser_get_rgba(cc, &c);
    hs->use_custom_color = true;
    snprintf(hs->custom_color, sizeof(hs->custom_color), "#%02x%02x%02x",
             (int)(c.red * 255.0 + 0.5), (int)(c.green * 255.0 + 0.5), (int)(c.blue * 255.0 + 0.5));
    hs_save_and_enforce(hs);
}

static void on_clear_sm_recents(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    char p[640];
    snprintf(p, sizeof(p), "%s/.config/hikmah/recent-apps.conf", hs->home_dir);
    unlink(p);
    hs_show_alert(hs, GTK_MESSAGE_INFO, "Cleared", "Start Menu recent apps history cleared.");
}

GtkWidget *hs_build_desktop_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Desktop & Taskbar", "Desktop Icons, Taskbar Behavior & Shell Tint Color", &inner);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Desktop (Home Screen)"), FALSE, FALSE, 0);
    GtkWidget *c0 = hs_make_card();
    GtkWidget *isz = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(isz), hs_make_row_text("Desktop icon size", "Adjust app icon size on desktop"), TRUE, TRUE, 0);
    GtkWidget *icb = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(icb), "32 px (Small)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(icb), "48 px (Standard)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(icb), "64 px (Large)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(icb), hs->desktop_icon_size >= 64 ? 2 : (hs->desktop_icon_size <= 32 ? 0 : 1));
    g_signal_connect(icb, "changed", G_CALLBACK(on_dk_ic_sz), hs);
    gtk_box_pack_end(GTK_BOX(isz), icb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c0), isz, FALSE, FALSE, 0);
    hs_add_card_sep(c0);
    gtk_box_pack_start(GTK_BOX(c0), hs_make_switch_row("Show Home folder on desktop", NULL, true, G_CALLBACK(on_dk_home_ic), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c0);
    gtk_box_pack_start(GTK_BOX(c0), hs_make_switch_row("Show Recycle Bin on desktop", NULL, true, G_CALLBACK(on_dk_trash_ic), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c0, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Taskbar & Start Menu"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Lock taskbar layout", "Prevent accidental drag-reordering of pinned icons", hs->locked, G_CALLBACK(on_dk_lock), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Peek desktop on hover", "Hover over the bottom-right strip to preview desktop", hs->enable_hover_peek, G_CALLBACK(on_dk_peek), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Intelligent Auto-Hide", "Slide taskbar down only when a window crosses it", hs->intelligent_autohide, G_CALLBACK(on_autohide_switch), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(rrow), hs_make_row_text("Start Menu recent apps", "Clear recent launch history"), TRUE, TRUE, 0);
    GtkWidget *rb = gtk_button_new_with_label("Clear");
    gtk_style_context_add_class(gtk_widget_get_style_context(rb), "hs-btn");
    g_signal_connect(rb, "clicked", G_CALLBACK(on_clear_sm_recents), hs);
    gtk_box_pack_end(GTK_BOX(rrow), rb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), rrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Taskbar & Control Center Tint"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *ps[6][2] = { { "Auto", "auto" }, { "Slate", "#161b22" }, { "Ocean", "#0f2942" }, { "Emerald", "#112b26" }, { "Charcoal", "#1f1f24" }, { "Frost", "#e4ebf4" } };
    for (int i = 0; i < 6; i++) {
        GtkWidget *sb = gtk_button_new_with_label(ps[i][0]);
        gtk_style_context_add_class(gtk_widget_get_style_context(sb), "hs-btn");
        g_object_set_data(G_OBJECT(sb), "tint-hex", (gpointer)ps[i][1]);
        g_signal_connect(sb, "clicked", G_CALLBACK(on_tb_tint_sw), hs);
        gtk_box_pack_start(GTK_BOX(srow), sb, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c2), srow, FALSE, FALSE, 0);
    hs_add_card_sep(c2);
    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(crow), hs_make_row_text("Custom shell colour", "Blends Taskbar, Start Menu, Control Center & Scrollbars"), TRUE, TRUE, 0);
    GdkRGBA init_c = { 0.09, 0.11, 0.13, 1.0 };
    gdk_rgba_parse(&init_c, hs->custom_color);
    GtkWidget *cbtn = gtk_color_button_new_with_rgba(&init_c);
    g_signal_connect(cbtn, "color-set", G_CALLBACK(on_tb_tint_custom), hs);
    gtk_box_pack_end(GTK_BOX(crow), cbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), crow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    return page;
}
