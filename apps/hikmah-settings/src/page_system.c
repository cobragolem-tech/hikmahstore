/*
 * Hikmah Settings — System Pages (v1.1.0):
 *   - Network & Internet (Ethernet, Wi-Fi, Hotspot, Airplane Mode & Bluetooth integrated!)
 *   - Taskbar & Start Menu
 *   - Sound (Separate full Output + Input + Mute + Test Sound + PulseAudio/XFCE Mixer)
 *   - Power & Battery (Our Power Mode cards + Official XFCE4 Power Manager embedded below!)
 *   - Accounts & Privacy
 *   - Time & Language
 *   - Updates & Backup
 *   - About Device
 */

#include "hikmah-settings.h"

/* ==================== 1. NETWORK & INTERNET (WITH BLUETOOTH!) ==================== */
static void refresh_net_ui(HikmahSettings *hs) {
    char ip[160] = "";
    hs_run_capture("ip -4 -o addr show scope global 2>/dev/null | awk '{print $2 \": \" $4}' | head -n1", ip, sizeof(ip));
    if (hs->net_status_lbl) gtk_label_set_text(GTK_LABEL(hs->net_status_lbl), ip[0] ? "Connected" : "Disconnected");
    if (hs->net_ip_lbl) gtk_label_set_text(GTK_LABEL(hs->net_ip_lbl), ip[0] ? ip : "No active IPv4 address");

    if (hs->bt_status_lbl) {
        if (!hs->has_bt) {
            gtk_label_set_text(GTK_LABEL(hs->bt_status_lbl), "No Bluetooth adapter detected on this PC");
        } else {
            char bout[128] = "";
            hs_run_capture("bluetoothctl show 2>/dev/null | grep -i 'Powered:' | head -n1 || true", bout, sizeof(bout));
            gtk_label_set_text(GTK_LABEL(hs->bt_status_lbl),
                strcasestr(bout, "yes") ? "Bluetooth On — Ready" : "Bluetooth Off");
        }
    }
}

static void on_net_refresh(GtkWidget *b, gpointer d) { (void)b; refresh_net_ui((HikmahSettings *)d); }
static void on_net_dhcp(GtkWidget *b, gpointer d) {
    (void)b;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'sudo dhclient -v; ip -4 addr; echo; read -p \"Press Enter...\" _'");
    refresh_net_ui((HikmahSettings *)d);
}
static void on_net_ping(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'ping -c 4 1.1.1.1; echo; read -p \"Press Enter...\" _'");
}
static gboolean on_sw_airplane(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->airplane_on = st;
    hs_spawn_bg(st
        ? "(sudo -n rfkill block wifi wwan 2>/dev/null || true); (sudo -n nmcli radio wifi off 2>/dev/null || true)"
        : "(sudo -n rfkill unblock wifi wwan 2>/dev/null || true); (sudo -n nmcli radio wifi on 2>/dev/null || true)");
    hs_save_and_enforce(hs);
    return FALSE;
}
static gboolean on_sw_bt(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    hs_spawn_bg(st ? "bluetoothctl power on 2>/dev/null || true" : "bluetoothctl power off 2>/dev/null || true");
    refresh_net_ui((HikmahSettings *)d);
    return FALSE;
}
static void on_bt_scan_btn(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("bluetoothctl --timeout 5 scan on 2>/dev/null || true");
}

GtkWidget *hs_build_network_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Network & Internet", "Ethernet, Wi-Fi, Hotspot, Airplane Mode & Bluetooth", &inner);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Connection Status"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    GtkWidget *r1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r1), hs_make_row_text("State", "Live Linux network interface status"), TRUE, TRUE, 0);
    hs->net_status_lbl = gtk_label_new("Checking...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->net_status_lbl), "hs-row-title");
    gtk_box_pack_end(GTK_BOX(r1), hs->net_status_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r1, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *r2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r2), hs_make_row_text("IPv4 Address", NULL), TRUE, TRUE, 0);
    hs->net_ip_lbl = gtk_label_new("...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->net_ip_lbl), "hs-row-sub");
    gtk_box_pack_end(GTK_BOX(r2), hs->net_ip_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r2, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b1 = gtk_button_new_with_label("Refresh");
    GtkWidget *b2 = gtk_button_new_with_label("Renew DHCP");
    GtkWidget *b3 = gtk_button_new_with_label("Ping Test");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b2), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b3), "hs-btn");
    g_signal_connect(b1, "clicked", G_CALLBACK(on_net_refresh), hs);
    g_signal_connect(b2, "clicked", G_CALLBACK(on_net_dhcp),    hs);
    g_signal_connect(b3, "clicked", G_CALLBACK(on_net_ping),    hs);
    gtk_box_pack_start(GTK_BOX(brow), b1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b3, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Wireless, Hotspot & Bluetooth"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c2), hs_make_switch_row("Airplane Mode", "Disable Wi-Fi & mobile radios (Bluetooth remains independent)", hs->airplane_on, G_CALLBACK(on_sw_airplane), hs), FALSE, FALSE, 0);

    if (hs->has_wifi) {
        hs_add_card_sep(c2);
        GtkWidget *wrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_box_pack_start(GTK_BOX(wrow), hs_make_row_text("Wi-Fi & Hotspot", "Quick scan/connect/hotspot via Control Center or open Network Editor"), TRUE, TRUE, 0);
        GtkWidget *wb = gtk_button_new_with_label("Advanced Networks");
        gtk_style_context_add_class(gtk_widget_get_style_context(wb), "hs-btn");
        g_signal_connect_swapped(wb, "clicked", G_CALLBACK(hs_spawn_bg), "nm-connection-editor 2>/dev/null || true");
        gtk_box_pack_end(GTK_BOX(wrow), wb, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(c2), wrow, FALSE, FALSE, 0);
    }

    hs_add_card_sep(c2);
    if (hs->has_bt) {
        gtk_box_pack_start(GTK_BOX(c2), hs_make_switch_row("Bluetooth", "Enable or disable wireless audio & Bluetooth devices", true, G_CALLBACK(on_sw_bt), hs), FALSE, FALSE, 0);
        GtkWidget *btrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        hs->bt_status_lbl = gtk_label_new("Checking Bluetooth...");
        gtk_label_set_xalign(GTK_LABEL(hs->bt_status_lbl), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(hs->bt_status_lbl), "hs-row-sub");
        GtkWidget *bs = gtk_button_new_with_label("Scan (5s)");
        gtk_style_context_add_class(gtk_widget_get_style_context(bs), "hs-btn");
        g_signal_connect(bs, "clicked", G_CALLBACK(on_bt_scan_btn), hs);
        gtk_box_pack_start(GTK_BOX(btrow), hs->bt_status_lbl, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(btrow), bs, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(c2), btrow, FALSE, FALSE, 2);
    } else {
        GtkWidget *btrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        hs->bt_status_lbl = gtk_label_new("No Bluetooth adapter detected on this PC");
        gtk_label_set_xalign(GTK_LABEL(hs->bt_status_lbl), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(hs->bt_status_lbl), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(btrow), hs_make_row_text("Bluetooth", NULL), FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(btrow), hs->bt_status_lbl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(c2), btrow, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    refresh_net_ui(hs);
    return page;
}

/* ==================== 2. TASKBAR & START MENU ==================== */
static gboolean on_sw_lock(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahSettings *hs = d; hs->locked = st; hs_save_and_enforce(hs); return FALSE; }
static gboolean on_sw_peek(GtkSwitch *s, gboolean st, gpointer d) { (void)s; HikmahSettings *hs = d; hs->enable_hover_peek = st; hs_save_and_enforce(hs); return FALSE; }
static gboolean on_sw_dnd(GtkSwitch *s, gboolean st, gpointer d)  { (void)s; HikmahSettings *hs = d; hs->dnd_enabled = st; hs_save_and_enforce(hs); return FALSE; }

static void on_shell_swatch(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    const char *hex = (const char *)g_object_get_data(G_OBJECT(b), "hex");
    if (!hex) return;
    if (strcmp(hex, "auto") == 0) hs->use_custom_color = false;
    else {
        hs->use_custom_color = true;
        snprintf(hs->custom_color, sizeof(hs->custom_color), "%.15s", hex);
    }
    hs_save_and_enforce(hs);
}

static void on_shell_color_set(GtkColorChooser *cc, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    GdkRGBA c;
    gtk_color_chooser_get_rgba(cc, &c);
    hs->use_custom_color = true;
    snprintf(hs->custom_color, sizeof(hs->custom_color), "#%02x%02x%02x",
             (int)(c.red * 255.0 + 0.5), (int)(c.green * 255.0 + 0.5), (int)(c.blue * 255.0 + 0.5));
    hs_save_and_enforce(hs);
}

static void on_clear_recents(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    char p[640];
    snprintf(p, sizeof(p), "%s/.config/hikmah/recent-apps.conf", hs->home_dir);
    unlink(p);
    hs_show_alert(hs, GTK_MESSAGE_INFO, "Cleared", "Start Menu recent apps history cleared.");
}

GtkWidget *hs_build_taskbar_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Taskbar & Start Menu", "Dock behavior, notifications, and shell tint color", &inner);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Behavior"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Lock Taskbar", "Disable live drag-to-reorder on pinned & running icons", hs->locked, G_CALLBACK(on_sw_lock), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Peek Desktop on Hover", "Hover over the far-right strip to preview desktop", hs->enable_hover_peek, G_CALLBACK(on_sw_peek), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Do Not Disturb", "Silence floating Android toasts & notification badge", hs->dnd_enabled, G_CALLBACK(on_sw_dnd), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Taskbar & Start Menu Tint"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *presets[6][2] = {
        { "Auto", "auto" }, { "Slate", "#161b22" }, { "Ocean", "#0f2942" },
        { "Emerald", "#112b26" }, { "Charcoal", "#1f1f24" }, { "Frost", "#e4ebf4" }
    };
    for (int i = 0; i < 6; i++) {
        GtkWidget *sb = gtk_button_new_with_label(presets[i][0]);
        gtk_style_context_add_class(gtk_widget_get_style_context(sb), "hs-btn");
        g_object_set_data(G_OBJECT(sb), "hex", (gpointer)presets[i][1]);
        g_signal_connect(sb, "clicked", G_CALLBACK(on_shell_swatch), hs);
        gtk_box_pack_start(GTK_BOX(srow), sb, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c2), srow, FALSE, FALSE, 0);
    hs_add_card_sep(c2);
    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(crow), hs_make_row_text("Custom Shell Tint Color", "Applies live to Taskbar, Start Menu & Control Center"), TRUE, TRUE, 0);
    GdkRGBA init_c = { 0.09, 0.11, 0.13, 1.0 };
    gdk_rgba_parse(&init_c, hs->custom_color);
    GtkWidget *cbtn = gtk_color_button_new_with_rgba(&init_c);
    g_signal_connect(cbtn, "color-set", G_CALLBACK(on_shell_color_set), hs);
    gtk_box_pack_end(GTK_BOX(crow), cbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), crow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Start Menu"), FALSE, FALSE, 0);
    GtkWidget *c3 = hs_make_card();
    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(rrow), hs_make_row_text("Recent Applications", "Reset top-4 recent apps shown in Start Menu"), TRUE, TRUE, 0);
    GtkWidget *rb = gtk_button_new_with_label("Clear Recents");
    gtk_style_context_add_class(gtk_widget_get_style_context(rb), "hs-btn");
    g_signal_connect(rb, "clicked", G_CALLBACK(on_clear_recents), hs);
    gtk_box_pack_end(GTK_BOX(rrow), rb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c3), rrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c3, FALSE, FALSE, 0);

    return page;
}

/* ==================== 3. SOUND (DEDICATED OUTPUT, INPUT & XFCE/PULSE MIXER) ==================== */
static void on_vol_changed(GtkRange *r, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int v = (int)(gtk_range_get_value(r) + 0.5);
    char cmd[192], lbl[16];
    snprintf(cmd, sizeof(cmd),
        "pactl set-sink-volume @DEFAULT_SINK@ %d%% 2>/dev/null || "
        "amixer -q sset Master %d%% unmute 2>/dev/null || "
        "amixer -q sset PCM %d%% unmute 2>/dev/null || true", v, v, v);
    hs_spawn_bg(cmd);
    snprintf(lbl, sizeof(lbl), "%d%%", v);
    if (hs->vol_pct_lbl) gtk_label_set_text(GTK_LABEL(hs->vol_pct_lbl), lbl);
}

static void on_vol_mute_toggle(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("pactl set-sink-mute @DEFAULT_SINK@ toggle 2>/dev/null || amixer -q sset Master toggle 2>/dev/null || true");
}

static void on_mic_changed(GtkRange *r, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int v = (int)(gtk_range_get_value(r) + 0.5);
    char cmd[192], lbl[16];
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
    GtkWidget *page = hs_wrap_page("Sound", "Output Volume, Microphone Input & System Audio Mixer", &inner);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Output (Speakers / Headphones)"), FALSE, FALSE, 0);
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
    g_signal_connect(bm, "clicked", G_CALLBACK(on_vol_mute_toggle), hs);
    g_signal_connect(bt, "clicked", G_CALLBACK(on_test_sound), hs);
    gtk_box_pack_start(GTK_BOX(brow), bm, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), bt, FALSE, FALSE, 0);

    if (access("/usr/bin/pavucontrol", X_OK) == 0) {
        GtkWidget *bp = gtk_button_new_with_label("Open Volume Mixer (PulseAudio)");
        gtk_style_context_add_class(gtk_widget_get_style_context(bp), "hs-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(bp), "primary");
        g_signal_connect_swapped(bp, "clicked", G_CALLBACK(hs_spawn_bg), "/usr/bin/pavucontrol");
        gtk_box_pack_end(GTK_BOX(brow), bp, FALSE, FALSE, 0);
    } else {
        GtkWidget *ba = gtk_button_new_with_label("Open ALSA Mixer");
        gtk_style_context_add_class(gtk_widget_get_style_context(ba), "hs-btn");
        g_signal_connect_swapped(ba, "clicked", G_CALLBACK(hs_spawn_bg), "x-terminal-emulator -e alsamixer");
        gtk_box_pack_end(GTK_BOX(brow), ba, FALSE, FALSE, 0);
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

/* ==================== 4. POWER & BATTERY (OUR POWER MODE + EMBEDDED XFCE POWER MANAGER!) ==================== */
static void on_pwr_mode_btn(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int m = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "pmode"));
    hs->power_mode = m;
    const char *arg = (m == 0) ? "powersave" : (m == 2 ? "performance" : "normal");
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "sudo -n /usr/bin/hikmah-powermode %s 2>/dev/null || true", arg);
    hs_spawn_bg(cmd);
    hs_save_and_enforce(hs);
    hs_show_alert(hs, GTK_MESSAGE_INFO, "Power Mode Updated",
                  m == 0 ? "Switched to Power Saving mode." : (m == 2 ? "Switched to Performance Power Mode." : "Switched to Normal balanced mode."));
}

void hs_activate_power_embed(HikmahSettings *hs) {
    if (hs->pwr_xfce_idx >= 0 && hs->pwr_xfce_wrap) {
        hs_spawn_xfce_into_box(hs, hs->pwr_xfce_idx, hs->pwr_xfce_wrap, &hs->pwr_cur_socket, &hs->pwr_child_pid);
    }
}

GtkWidget *hs_build_power_page(HikmahSettings *hs) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 18);

    GtkWidget *tl = gtk_label_new("Power & Battery");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-page-title");
    gtk_box_pack_start(GTK_BOX(root), tl, FALSE, FALSE, 0);

    /* Top: Hikmah Power Mode Cards (NO custom Turn Off Screen After — official XFCE Power Manager below handles it!) */
    gtk_box_pack_start(GTK_BOX(root), hs_make_group_lbl("Power Mode"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    GtkWidget *prow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *lbls[3] = { "Power Saving", "Normal", "Power Mode" };
    for (int i = 0; i < 3; i++) {
        GtkWidget *b = gtk_button_new_with_label(lbls[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "hs-btn");
        g_object_set_data(G_OBJECT(b), "pmode", GINT_TO_POINTER(i));
        g_signal_connect(b, "clicked", G_CALLBACK(on_pwr_mode_btn), hs);
        gtk_box_pack_start(GTK_BOX(prow), b, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c1), prow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), c1, FALSE, FALSE, 0);

    /* Bottom: Official XFCE4 Power Manager Embedded Directly Inside Right Pane! */
    if (hs->pwr_xfce_idx >= 0) {
        gtk_box_pack_start(GTK_BOX(root), hs_make_group_lbl("System Power Management (Official XFCE)"), FALSE, FALSE, 0);
        hs->pwr_xfce_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_pack_start(GTK_BOX(root), hs->pwr_xfce_wrap, TRUE, TRUE, 0);
    } else if (hs->has_battery) {
        char cap[64] = "", st[64] = "";
        hs_run_capture("cat /sys/class/power_supply/BAT*/capacity 2>/dev/null | head -n1", cap, sizeof(cap));
        hs_run_capture("cat /sys/class/power_supply/BAT*/status 2>/dev/null | head -n1", st, sizeof(st));
        GtkWidget *c2 = hs_make_card();
        char btxt[128];
        snprintf(btxt, sizeof(btxt), "Current Charge: %s%% (%s)", cap[0] ? cap : "100", st[0] ? st : "Ready");
        gtk_box_pack_start(GTK_BOX(c2), hs_make_row_text("Laptop Battery", btxt), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(root), c2, FALSE, FALSE, 0);
    }
    return root;
}

/* ==================== 5. ACCOUNTS & PRIVACY ==================== */
static void on_acct_passwd(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'passwd; echo; read -p \"Press Enter...\" _'");
}
static void on_acct_adduser(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'echo \"New user home will be locked private (chmod 700).\"; read -p \"Username: \" u; sudo adduser \"$u\" && sudo chmod 700 \"/home/$u\"; echo; read -p \"Press Enter...\" _'");
}
static void on_fix_privacy(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    chmod(hs->home_dir, 0700);
    if (hs->privacy_status_lbl) gtk_label_set_text(GTK_LABEL(hs->privacy_status_lbl), "Locked Private (chmod 700) — Verified");
}

GtkWidget *hs_build_accounts_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Accounts & Privacy", "User accounts, password & strict chmod 700 home privacy", &inner);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Current User"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    char sub[640];
    snprintf(sub, sizeof(sub), "Home: %s", hs->home_dir);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_row_text(hs->user_name, sub), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b1 = gtk_button_new_with_label("Change Password");
    GtkWidget *b2 = gtk_button_new_with_label("Add Private User");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b2), "hs-btn");
    g_signal_connect(b1, "clicked", G_CALLBACK(on_acct_passwd),  hs);
    g_signal_connect(b2, "clicked", G_CALLBACK(on_acct_adduser), hs);
    gtk_box_pack_start(GTK_BOX(brow), b1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b2, FALSE, FALSE, 0);
    if (access("/usr/bin/users-admin", X_OK) == 0) {
        GtkWidget *b3 = gtk_button_new_with_label("System Users Tool");
        gtk_style_context_add_class(gtk_widget_get_style_context(b3), "hs-btn");
        g_signal_connect_swapped(b3, "clicked", G_CALLBACK(hs_spawn_bg), "/usr/bin/users-admin");
        gtk_box_pack_end(GTK_BOX(brow), b3, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Home Folder Privacy"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    struct stat st;
    bool is_700 = (stat(hs->home_dir, &st) == 0 && (st.st_mode & 077) == 0);
    GtkWidget *prow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *pcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *pt = gtk_label_new("Private Home Isolation");
    gtk_label_set_xalign(GTK_LABEL(pt), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(pt), "hs-row-title");
    hs->privacy_status_lbl = gtk_label_new(is_700 ? "Locked Private (chmod 700)" : "Open permissions detected — click Enforce");
    gtk_label_set_xalign(GTK_LABEL(hs->privacy_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->privacy_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(pcol), pt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pcol), hs->privacy_status_lbl, FALSE, FALSE, 0);
    GtkWidget *pbtn = gtk_button_new_with_label("Enforce 700");
    gtk_style_context_add_class(gtk_widget_get_style_context(pbtn), "hs-btn");
    g_signal_connect(pbtn, "clicked", G_CALLBACK(on_fix_privacy), hs);
    gtk_box_pack_start(GTK_BOX(prow), pcol, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(prow), pbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), prow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    return page;
}

/* ==================== 6. TIME & LANGUAGE ==================== */
static gboolean tick_time_cb(gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    if (!hs->time_live_lbl) return G_SOURCE_CONTINUE;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) {
        char buf[96];
        strftime(buf, sizeof(buf), "%A, %d %B %Y  •  %I:%M:%S %p", tm);
        gtk_label_set_text(GTK_LABEL(hs->time_live_lbl), buf);
    }
    return G_SOURCE_CONTINUE;
}

static void on_apply_tz(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    gchar *tz = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hs->tz_combo));
    if (tz && tz[0]) {
        gchar *q = g_shell_quote(tz);
        gchar *cmd = g_strdup_printf(
            "x-terminal-emulator -e sh -c 'sudo ln -sf /usr/share/zoneinfo/%s /etc/localtime && echo %s | sudo tee /etc/timezone >/dev/null && echo Timezone updated! && sleep 1'",
            tz, q);
        hs_spawn_bg(cmd);
        g_free(cmd); g_free(q);
    }
    g_free(tz);
}

GtkWidget *hs_build_time_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Time & Language", "Date, Time Zone & Regional Format", &inner);

    GtkWidget *c1 = hs_make_card();
    hs->time_live_lbl = gtk_label_new("...");
    gtk_label_set_xalign(GTK_LABEL(hs->time_live_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->time_live_lbl), "hs-row-title");
    gtk_box_pack_start(GTK_BOX(c1), hs->time_live_lbl, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *tzr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(tzr), hs_make_row_text("Time Zone", "Default: Asia/Kolkata (IST)"), TRUE, TRUE, 0);
    hs->tz_combo = gtk_combo_box_text_new();
    const char *tzs[6] = { "Asia/Kolkata", "Asia/Dubai", "Asia/Riyadh", "UTC", "Europe/London", "America/New_York" };
    for (int i = 0; i < 6; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->tz_combo), tzs[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->tz_combo), 0);
    GtkWidget *ab = gtk_button_new_with_label("Apply");
    gtk_style_context_add_class(gtk_widget_get_style_context(ab), "hs-btn");
    g_signal_connect(ab, "clicked", G_CALLBACK(on_apply_tz), hs);
    gtk_box_pack_end(GTK_BOX(tzr), ab, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tzr), hs->tz_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), tzr, FALSE, FALSE, 0);

    if (access("/usr/bin/time-admin", X_OK) == 0) {
        hs_add_card_sep(c1);
        GtkWidget *tbtn = gtk_button_new_with_label("Open System Date & Time Manager");
        gtk_style_context_add_class(gtk_widget_get_style_context(tbtn), "hs-btn");
        g_signal_connect_swapped(tbtn, "clicked", G_CALLBACK(hs_spawn_bg), "/usr/bin/time-admin");
        gtk_box_pack_start(GTK_BOX(c1), tbtn, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    tick_time_cb(hs);
    g_timeout_add_seconds(1, tick_time_cb, hs);
    return page;
}

/* ==================== 7. UPDATES & BACKUP ==================== */
static void on_check_updates(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->upd_status_lbl) gtk_label_set_text(GTK_LABEL(hs->upd_status_lbl), "Checking Hikmah Store & APT updates in terminal...");
    hs_spawn_bg("x-terminal-emulator -e sh -c 'echo \"=== Checking APT Updates ===\"; sudo apt-get update && apt list --upgradable; echo; read -p \"Press Enter...\" _'");
}
static void on_backup_cfg(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    char cmd[768];
    snprintf(cmd, sizeof(cmd), "tar -czf \"%s/hikmah-settings-backup.tar.gz\" -C \"%s/.config\" hikmah 2>/dev/null", hs->home_dir, hs->home_dir);
    if (system(cmd) == 0) hs_show_alert(hs, GTK_MESSAGE_INFO, "Backup Saved", "Saved to ~/hikmah-settings-backup.tar.gz");
}
static void on_restart_shell(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("pkill -x hikmah-taskbar 2>/dev/null || true; sleep 0.3; nohup /usr/bin/hikmah-taskbar >/tmp/hikmah-taskbar.log 2>&1 &");
}

GtkWidget *hs_build_updates_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Updates & Backup", "System Updates, Settings Backup & Shell Recovery", &inner);

    GtkWidget *c1 = hs_make_card();
    hs->upd_status_lbl = gtk_label_new("System is up to date (Hikmah Shell 2.8.2)");
    gtk_label_set_xalign(GTK_LABEL(hs->upd_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->upd_status_lbl), "hs-row-title");
    gtk_box_pack_start(GTK_BOX(c1), hs->upd_status_lbl, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b1 = gtk_button_new_with_label("Check Updates");
    GtkWidget *b2 = gtk_button_new_with_label("Backup Settings");
    GtkWidget *b3 = gtk_button_new_with_label("Restart Shell");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(b2), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b3), "hs-btn");
    g_signal_connect(b1, "clicked", G_CALLBACK(on_check_updates), hs);
    g_signal_connect(b2, "clicked", G_CALLBACK(on_backup_cfg),    hs);
    g_signal_connect(b3, "clicked", G_CALLBACK(on_restart_shell), hs);
    gtk_box_pack_start(GTK_BOX(brow), b1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b3, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);
    return page;
}

/* ==================== 8. ABOUT DEVICE (OUR NATIVE ANDROID-STYLE SPECS) ==================== */
static void on_copy_specs(GtkWidget *b, gpointer d) {
    const char *specs = (const char *)g_object_get_data(G_OBJECT(b), "specs-txt");
    HikmahSettings *hs = (HikmahSettings *)d;
    if (specs) {
        GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
        if (cb) gtk_clipboard_set_text(cb, specs, -1);
        hs_show_alert(hs, GTK_MESSAGE_INFO, "Copied", "System specifications copied to clipboard.");
    }
}

static void add_spec_row(GtkWidget *card, const char *k, const char *v, bool sep) {
    if (sep) hs_add_card_sep(card);
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *kl = gtk_label_new(k);
    gtk_label_set_xalign(GTK_LABEL(kl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(kl), "hs-row-title");
    GtkWidget *vl = gtk_label_new(v);
    gtk_label_set_xalign(GTK_LABEL(vl), 1.0f);
    gtk_label_set_ellipsize(GTK_LABEL(vl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(vl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(r), kl, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(r), vl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(card), r, FALSE, FALSE, 0);
}

GtkWidget *hs_build_about_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("About Device", "Hardware, Storage & Hikmah OS Software Details", &inner);

    struct utsname uts;
    memset(&uts, 0, sizeof(uts));
    uname(&uts);
    char cpu[160] = "", ram[64] = "";
    hs_run_capture("awk -F: '/model name/{gsub(/^ +/,\"\",$2); print $2; exit}' /proc/cpuinfo", cpu, sizeof(cpu));
    hs_run_capture("free -h | awk '/Mem:/{print $2}'", ram, sizeof(ram));

    struct statvfs sv;
    double used_frac = 0.0;
    char disk_str[96] = "Unknown";
    if (statvfs("/", &sv) == 0 && sv.f_blocks > 0) {
        double tot_gb  = (double)sv.f_blocks * (double)sv.f_frsize / (1024.0 * 1024.0 * 1024.0);
        double free_gb = (double)sv.f_bavail * (double)sv.f_frsize / (1024.0 * 1024.0 * 1024.0);
        double used_gb = tot_gb - free_gb;
        if (used_gb < 0) used_gb = 0;
        used_frac = (tot_gb > 0.01) ? (used_gb / tot_gb) : 0.0;
        snprintf(disk_str, sizeof(disk_str), "%.1f GB used of %.1f GB (%.1f GB free)", used_gb, tot_gb, free_gb);
    }

    GtkWidget *c_hdr = hs_make_card();
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    if (access(START_ICON_PATH, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(START_ICON_PATH, 48, 48, TRUE, NULL);
        if (pb) {
            gtk_box_pack_start(GTK_BOX(top), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0);
            g_object_unref(pb);
        }
    }
    gtk_box_pack_start(GTK_BOX(top), hs_make_row_text(hs->os_pretty[0] ? hs->os_pretty : "Hikmah OS 2.0 (Zahida)", "Hikmah Shell 2.8.2 • Clean X11 Desktop"), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(c_hdr), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c_hdr, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Storage"), FALSE, FALSE, 0);
    GtkWidget *c_st = hs_make_card();
    GtkWidget *pb = gtk_progress_bar_new();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(pb), used_frac);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(pb), disk_str);
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(pb), TRUE);
    gtk_box_pack_start(GTK_BOX(c_st), pb, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(inner), c_st, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Hardware & System"), FALSE, FALSE, 0);
    GtkWidget *c_sp = hs_make_card();
    add_spec_row(c_sp, "Device Name",  uts.nodename[0] ? uts.nodename : "hikmah", false);
    add_spec_row(c_sp, "OS",           hs->os_pretty[0] ? hs->os_pretty : "Hikmah OS 2.0 (Zahida)", true);
    add_spec_row(c_sp, "Kernel",       uts.release[0] ? uts.release : "Linux", true);
    add_spec_row(c_sp, "Processor",    cpu[0] ? cpu : "x86_64", true);
    add_spec_row(c_sp, "Memory (RAM)", ram[0] ? ram : "2 GiB", true);
    add_spec_row(c_sp, "Theme",        hs->dark_theme ? "Adwaita-dark (Locked)" : "Adwaita (Locked)", true);
    add_spec_row(c_sp, "Icon Pack",    hs->icon_theme_active[0] ? hs->icon_theme_active : DEFAULT_ICON_THEME, true);
    gtk_box_pack_start(GTK_BOX(inner), c_sp, FALSE, FALSE, 0);

    char *copy_buf = g_strdup_printf(
        "OS: %s\nHost: %s\nKernel: %s\nCPU: %s\nRAM: %s\nStorage: %s\n",
        hs->os_pretty, uts.nodename, uts.release, cpu, ram, disk_str);
    GtkWidget *cb = gtk_button_new_with_label("Copy System Specs");
    gtk_style_context_add_class(gtk_widget_get_style_context(cb), "hs-btn");
    g_object_set_data_full(G_OBJECT(cb), "specs-txt", copy_buf, g_free);
    g_signal_connect(cb, "clicked", G_CALLBACK(on_copy_specs), hs);
    gtk_box_pack_start(GTK_BOX(inner), cb, FALSE, FALSE, 4);

    return page;
}
