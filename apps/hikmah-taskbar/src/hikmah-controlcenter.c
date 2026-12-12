/*
 * Hikmah Control Center — Windows 10 Metro Classic Quick Action Center & Status Pill
 *
 * Implements:
 *   - Unified Taskbar System Status Pill (transparent until hovered; whole pill highlights,
 *     while EACH individual icon displays its own ghost tooltip!):
 *       [Bluetooth (if ON)] [Ethernet (if connected or no net)] [Wi-Fi (if connected)]
 *       [Airplane (replaces Eth/Wi-Fi)] [Volume (ALWAYS visible)] [Battery + % (laptop only)]
 *   - Metro Classic Control Center Popup (same lightweight instant popup model as Start Menu):
 *       * Top: 2-column auto-arranging tiles (hardware missing -> tile omitted, no empty gaps):
 *           1. Wi-Fi (split: icon toggles | text + '>' opens live scan/password/connect/forget)
 *           2. Bluetooth (split: icon toggles | text + '>' opens live scan/pair/unpair/connect)
 *           3. Airplane Mode (always visible toggle; keeps Bluetooth independent)
 *           4. Wi-Fi Hotspot (flexible if Wi-Fi exists; split: icon toggles | '>' SSID/pass/sec)
 *           5. Power Mode (always visible opener -> Power Saving / Normal / Power Mode)
 *           6. Location (flexible — only if GPS/location hardware exists)
 *           7. Eye Comfort (always visible blue-light xrandr gamma toggle)
 *           8. Do Not Disturb (always visible toggle, synced live with Notification Center)
 *       * Middle: Brightness Slider (flexible — hidden if unsupported) + Volume Slider (always + mute)
 *       * Footer: Thin horizontal divider -> [Battery % (laptop) + Power Menu] ... [Settings Gear]
 */

#include "hikmah-taskbar.h"

static void cc_rebuild_tiles(HikmahShell *sh);
static void cc_update_pill_ui(HikmahShell *sh);
static void cc_update_sliders_and_footer(HikmahShell *sh);
static void cc_populate_wifi_list(HikmahShell *sh);
static void cc_populate_bt_list(HikmahShell *sh);
static void cc_refresh_power_cards(HikmahShell *sh);


/* Force-show a widget that has no_show_all=TRUE (GTK3 show_all skips no_show_all widgets!) */
static void show_slot_force(GtkWidget *w) {
    if (!w) return;
    gtk_widget_set_no_show_all(w, FALSE);
    gtk_widget_show_all(w);
    gtk_widget_set_no_show_all(w, TRUE);
}

/* Guarantee valid symbolic icon name in Debian Bookworm Adwaita icon theme */
static const char *cc_pick_icon(const char *a, const char *b, const char *c) {
    GtkIconTheme *th = gtk_icon_theme_get_default();
    if (th) {
        if (a && a[0] && gtk_icon_theme_has_icon(th, a)) return a;
        if (b && b[0] && gtk_icon_theme_has_icon(th, b)) return b;
        if (c && c[0] && gtk_icon_theme_has_icon(th, c)) return c;
    }
    return a ? a : (b ? b : "applications-system-symbolic");
}


/* ==================== ABOVE-TASKBAR GHOST TOOLTIP ==================== */
static void cc_tip_hide(HikmahShell *sh) {
    if (sh->cc_tip_timer) {
        g_source_remove(sh->cc_tip_timer);
        sh->cc_tip_timer = 0;
    }
    sh->cc_tip_anchor = NULL;
    if (sh->cc_tip_win && gtk_widget_get_visible(sh->cc_tip_win)) {
        gtk_widget_hide(sh->cc_tip_win);
    }
}

static gboolean cc_tip_show_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->cc_tip_timer = 0;
    if (!sh->cc_tip_anchor || !sh->cc_tip_win || !sh->cc_tip_lbl) return G_SOURCE_REMOVE;
    /* Don't overlap if Control Center popup itself is already open */
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) return G_SOURCE_REMOVE;

    const char *txt = (const char *)g_object_get_data(G_OBJECT(sh->cc_tip_anchor), "ghost-tip");
    if (!txt || !txt[0]) return G_SOURCE_REMOVE;

    gtk_label_set_text(GTK_LABEL(sh->cc_tip_lbl), txt);
    gtk_window_resize(GTK_WINDOW(sh->cc_tip_win), 1, 1);
    gtk_widget_show_all(sh->cc_tip_win);

    int tw = 0, th = 0;
    gtk_window_get_size(GTK_WINDOW(sh->cc_tip_win), &tw, &th);
    if (tw < 40) tw = 120;
    if (th < 18) th = 26;

    int bh = hikmah_effective_bar_h(sh);
    int tx = sh->mon_x + sh->mon_w - tw - 8;
    if (gtk_widget_get_window(sh->cc_tip_anchor)) {
        GdkRectangle alloc;
        int wx = 0, wy = 0;
        gtk_widget_get_allocation(sh->cc_tip_anchor, &alloc);
        gdk_window_get_origin(gtk_widget_get_window(sh->cc_tip_anchor), &wx, &wy);
        tx = wx + alloc.x + (alloc.width / 2) - (tw / 2);
    }
    if (tx < sh->mon_x + 4) tx = sh->mon_x + 4;
    if (tx + tw > sh->mon_x + sh->mon_w - 4) tx = sh->mon_x + sh->mon_w - tw - 4;

    /* Always open cleanly ABOVE the taskbar top edge! */
    int ty = sh->mon_y + sh->mon_h - bh - th - 4;
    if (ty < sh->mon_y + 4) ty = sh->mon_y + 4;

    gtk_window_move(GTK_WINDOW(sh->cc_tip_win), tx, ty);
    return G_SOURCE_REMOVE;
}

static void cc_tip_set_text(GtkWidget *slot, const char *txt) {
    if (!slot) return;
    g_object_set_data_full(G_OBJECT(slot), "ghost-tip", g_strdup(txt ? txt : ""), g_free);
}

static void cc_tip_schedule(HikmahShell *sh, GtkWidget *slot) {
    if (sh->cc_tip_timer) g_source_remove(sh->cc_tip_timer);
    sh->cc_tip_anchor = slot;
    if (sh->cc_tip_win && gtk_widget_get_visible(sh->cc_tip_win)) {
        /* Already visible while sliding across pill icons -> update immediately! */
        cc_tip_show_cb(sh);
    } else {
        sh->cc_tip_timer = g_timeout_add(180, cc_tip_show_cb, sh);
    }
}

static void cc_fit_window_height(HikmahShell *sh) {
    if (!sh->cc_win || !gtk_widget_get_visible(sh->cc_win)) return;
    sh->cc_last_w = 0;
    sh->cc_last_h = 0;
    gtk_window_resize(GTK_WINDOW(sh->cc_win), 336, 1);
}

/* ==================== LOW-LEVEL SYSTEM PROBES ==================== */
static bool read_file_str(const char *path, char *buf, size_t sz) {
    buf[0] = 0;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    size_t n = fread(buf, 1, sz - 1, f);
    buf[n] = 0;
    fclose(f);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
    return true;
}

static long read_file_long(const char *path, long def_val) {
    char buf[64];
    if (!read_file_str(path, buf, sizeof(buf)) || !buf[0]) return def_val;
    return atol(buf);
}

static void probe_battery(HikmahShell *sh) {
    sh->has_battery = false;
    sh->bat_pct = 100;
    sh->bat_charging = false;
    sh->bat_time_str[0] = 0;

    DIR *d = opendir("/sys/class/power_supply");
    if (!d) return;
    struct dirent *de;
    char bat_dir[320] = "";
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char tpath[384], type[32];
        snprintf(tpath, sizeof(tpath), "/sys/class/power_supply/%s/type", de->d_name);
        if (read_file_str(tpath, type, sizeof(type)) && strcasecmp(type, "Battery") == 0) {
            snprintf(bat_dir, sizeof(bat_dir), "/sys/class/power_supply/%s", de->d_name);
            break;
        }
    }
    closedir(d);
    if (!bat_dir[0]) return;

    char p[384], st[64] = "";
    snprintf(p, sizeof(p), "%s/capacity", bat_dir);
    long cap = read_file_long(p, -1);
    if (cap < 0) return;

    sh->has_battery = true;
    sh->bat_pct = (int)(cap > 100 ? 100 : cap);
    snprintf(p, sizeof(p), "%s/status", bat_dir);
    read_file_str(p, st, sizeof(st));
    sh->bat_charging = (strcasecmp(st, "Charging") == 0);

    /* Estimate remaining hours/minutes if power_now/energy_now are reported */
    snprintf(p, sizeof(p), "%s/energy_now", bat_dir);
    long e_now = read_file_long(p, -1);
    snprintf(p, sizeof(p), "%s/energy_full", bat_dir);
    long e_full = read_file_long(p, -1);
    snprintf(p, sizeof(p), "%s/power_now", bat_dir);
    long p_now = read_file_long(p, -1);

    if (e_now < 0) {
        snprintf(p, sizeof(p), "%s/charge_now", bat_dir);
        e_now = read_file_long(p, -1);
        snprintf(p, sizeof(p), "%s/charge_full", bat_dir);
        e_full = read_file_long(p, -1);
        snprintf(p, sizeof(p), "%s/current_now", bat_dir);
        p_now = read_file_long(p, -1);
    }

    if (strcasecmp(st, "Full") == 0) {
        snprintf(sh->bat_time_str, sizeof(sh->bat_time_str), "Fully charged");
    } else if (p_now > 100 && e_now >= 0) {
        double hrs = 0.0;
        if (sh->bat_charging && e_full > e_now) {
            hrs = (double)(e_full - e_now) / (double)p_now;
            int total_m = (int)(hrs * 60.0 + 0.5);
            if (total_m > 0 && total_m < 3000) {
                snprintf(sh->bat_time_str, sizeof(sh->bat_time_str), "%dh %dm until full", total_m / 60, total_m % 60);
            }
        } else if (!sh->bat_charging) {
            hrs = (double)e_now / (double)p_now;
            int total_m = (int)(hrs * 60.0 + 0.5);
            if (total_m > 0 && total_m < 3000) {
                snprintf(sh->bat_time_str, sizeof(sh->bat_time_str), "%dh %dm remaining", total_m / 60, total_m % 60);
            }
        }
    }
    if (!sh->bat_time_str[0]) {
        snprintf(sh->bat_time_str, sizeof(sh->bat_time_str), "%s", st[0] ? st : "On Battery");
    }
}

static void probe_brightness(HikmahShell *sh) {
    sh->has_brightness = false;
    sh->backlight_dir[0] = 0;

    DIR *d = opendir("/sys/class/backlight");
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        snprintf(sh->backlight_dir, sizeof(sh->backlight_dir), "/sys/class/backlight/%.200s", de->d_name);
        break;
    }
    closedir(d);
    if (!sh->backlight_dir[0]) return;

    char p1[320], p2[320];
    snprintf(p1, sizeof(p1), "%s/brightness", sh->backlight_dir);
    snprintf(p2, sizeof(p2), "%s/max_brightness", sh->backlight_dir);
    long cur = read_file_long(p1, -1);
    long mx  = read_file_long(p2, 0);
    if (cur >= 0 && mx > 0) {
        sh->has_brightness = true;
        int pct = (int)((cur * 100L + (mx / 2)) / mx);
        if (pct < 1) pct = 1;
        if (pct > 100) pct = 100;
        sh->brightness_pct = pct;
    }
}

static void probe_volume(HikmahShell *sh) {
    char out[256] = "";
    hikmah_run_cmd_capture(
        "amixer sget Master 2>/dev/null || amixer sget PCM 2>/dev/null || true",
        out, sizeof(out));
    if (!out[0] || !strchr(out, '[')) {
        sh->has_alsa = false;
        if (sh->volume_pct <= 0 && !sh->volume_muted) sh->volume_pct = 70;
        return;
    }
    sh->has_alsa = true;
    /* Parse first [XX%] and check for [off] */
    const char *p = strchr(out, '[');
    while (p) {
        if (isdigit((unsigned char)p[1])) {
            int v = atoi(p + 1);
            if (v >= 0 && v <= 100) { sh->volume_pct = v; break; }
        }
        p = strchr(p + 1, '[');
    }
    sh->volume_muted = (strstr(out, "[off]") != NULL);
}

static void probe_network_and_bt(HikmahShell *sh) {
    /* 1. Detect Wi-Fi & Ethernet hardware from /sys/class/net */
    sh->has_wifi = false;
    sh->eth_connected = false;
    sh->eth_ifname[0] = 0;
    sh->eth_ip[0] = 0;

    DIR *d = opendir("/sys/class/net");
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.' || strcmp(de->d_name, "lo") == 0) continue;
            if (strncmp(de->d_name, "virbr", 5) == 0 || strncmp(de->d_name, "docker", 6) == 0 ||
                strncmp(de->d_name, "veth", 4) == 0) continue;

            char wpath[320], spath[320], st[32] = "";
            snprintf(wpath, sizeof(wpath), "/sys/class/net/%s/wireless", de->d_name);
            if (access(wpath, F_OK) == 0) {
                sh->has_wifi = true;
            } else {
                snprintf(spath, sizeof(spath), "/sys/class/net/%s/operstate", de->d_name);
                if (read_file_str(spath, st, sizeof(st)) && strncmp(st, "up", 2) == 0) {
                    sh->eth_connected = true;
                    snprintf(sh->eth_ifname, sizeof(sh->eth_ifname), "%.63s", de->d_name);
                }
            }
        }
        closedir(d);
    }

    if (sh->eth_connected && sh->eth_ifname[0]) {
        char cmd[160];
        snprintf(cmd, sizeof(cmd), "ip -4 -o addr show dev %s 2>/dev/null | awk '{print $4}' | head -n1", sh->eth_ifname);
        hikmah_run_cmd_capture(cmd, sh->eth_ip, sizeof(sh->eth_ip));
    }

    /* 2. Query Wi-Fi radio, active SSID, signal % & hotspot via nmcli if Wi-Fi exists */
    sh->wifi_on = false;
    sh->wifi_connected = false;
    sh->wifi_ssid[0] = 0;
    sh->wifi_signal = 0;
    sh->hotspot_on = false;

    if (sh->has_wifi) {
        char out[256] = "";
        hikmah_run_cmd_capture("nmcli -t -f WIFI g 2>/dev/null || true", out, sizeof(out));
        sh->wifi_on = (strncasecmp(out, "enabled", 7) == 0);

        if (sh->wifi_on) {
            out[0] = 0;
            hikmah_run_cmd_capture("nmcli -t -f IN-USE,SSID,SIGNAL dev wifi 2>/dev/null | grep '^\\*:' | head -n1 || true", out, sizeof(out));
            if (out[0] == '*') {
                char *p1 = strchr(out, ':');
                char *p2 = p1 ? strrchr(p1 + 1, ':') : NULL;
                if (p1 && p2 && p2 > p1) {
                    size_t slen = (size_t)(p2 - (p1 + 1));
                    if (slen >= sizeof(sh->wifi_ssid)) slen = sizeof(sh->wifi_ssid) - 1;
                    memcpy(sh->wifi_ssid, p1 + 1, slen);
                    sh->wifi_ssid[slen] = 0;
                    sh->wifi_signal = atoi(p2 + 1);
                    sh->wifi_connected = true;
                }
            }
            char hs[128] = "";
            hikmah_run_cmd_capture("nmcli -t -f NAME,TYPE con show --active 2>/dev/null | grep -iE 'hotspot|ap' | head -n1 || true", hs, sizeof(hs));
            sh->hotspot_on = (hs[0] != 0);
        }
    }

    /* 3. Bluetooth hardware check (/sys/class/bluetooth/hci*) */
    sh->has_bt = false;
    sh->bt_on = false;
    sh->bt_connected = false;
    sh->bt_dev_name[0] = 0;

    DIR *bd = opendir("/sys/class/bluetooth");
    if (bd) {
        struct dirent *de;
        while ((de = readdir(bd)) != NULL) {
            if (strncmp(de->d_name, "hci", 3) == 0) { sh->has_bt = true; break; }
        }
        closedir(bd);
    }
    if (sh->has_bt) {
        char bout[256] = "";
        hikmah_run_cmd_capture("bluetoothctl show 2>/dev/null | grep -i 'Powered:' | head -n1 || true", bout, sizeof(bout));
        sh->bt_on = (strcasestr(bout, "yes") != NULL);
        if (sh->bt_on) {
            char bdev[256] = "";
            hikmah_run_cmd_capture("bluetoothctl devices Connected 2>/dev/null | head -n1 || true", bdev, sizeof(bdev));
            if (strncmp(bdev, "Device ", 7) == 0) {
                char *sp = strchr(bdev + 7, ' ');
                if (sp && sp[1]) {
                    sh->bt_connected = true;
                    snprintf(sh->bt_dev_name, sizeof(sh->bt_dev_name), "%.127s", sp + 1);
                }
            }
        }
    }

    /* 4. Location hardware check (GPS / GNSS only; omitted cleanly on PCs without it) */
    sh->has_location = (access("/dev/gps0", F_OK) == 0 || access("/dev/gnss0", F_OK) == 0);
}

static void cc_probe_all(HikmahShell *sh) {
    probe_battery(sh);
    probe_brightness(sh);
    probe_volume(sh);
    probe_network_and_bt(sh);
}

/* ==================== ICON NAME HELPERS ==================== */
static const char *wifi_signal_icon_name(int sig) {
    if (sig >= 80) return "network-wireless-signal-excellent-symbolic";
    if (sig >= 55) return "network-wireless-signal-good-symbolic";
    if (sig >= 30) return "network-wireless-signal-ok-symbolic";
    if (sig > 0)   return "network-wireless-signal-weak-symbolic";
    return "network-wireless-signal-none-symbolic";
}

static const char *volume_icon_name(int pct, bool muted) {
    if (muted || pct <= 0) return "audio-volume-muted-symbolic";
    if (pct < 34)          return "audio-volume-low-symbolic";
    if (pct < 67)          return "audio-volume-medium-symbolic";
    return "audio-volume-high-symbolic";
}

static const char *battery_icon_name(int pct, bool charging) {
    if (charging) {
        if (pct >= 90) return "battery-full-charging-symbolic";
        if (pct >= 50) return "battery-good-charging-symbolic";
        if (pct >= 20) return "battery-low-charging-symbolic";
        return "battery-caution-charging-symbolic";
    }
    if (pct >= 90) return "battery-full-symbolic";
    if (pct >= 50) return "battery-good-symbolic";
    if (pct >= 20) return "battery-low-symbolic";
    if (pct >= 10) return "battery-caution-symbolic";
    return "battery-empty-symbolic";
}

/* ==================== TASKBAR CONTROL CENTER PILL ==================== */
static gboolean on_pill_enter(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w; (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_pill_ev) gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_pill_ev), "hovered");
    return FALSE;
}

static gboolean on_pill_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w;
    if (ev->detail == GDK_NOTIFY_INFERIOR) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_pill_ev) gtk_style_context_remove_class(gtk_widget_get_style_context(sh->cc_pill_ev), "hovered");
    cc_tip_hide(sh);
    return FALSE;
}

static gboolean on_pill_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    if (ev->button != 1) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    cc_tip_hide(sh);
    hikmah_cc_toggle(sh);
    return TRUE;
}

static gboolean on_pill_slot_enter(GtkWidget *slot, GdkEventCrossing *ev, gpointer data) {
    (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_pill_ev) gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_pill_ev), "hovered");
    cc_tip_schedule(sh, slot);
    return FALSE;
}

static gboolean on_pill_slot_leave(GtkWidget *slot, GdkEventCrossing *ev, gpointer data) {
    (void)slot;
    if (ev->detail == GDK_NOTIFY_INFERIOR) return FALSE;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_tip_anchor == slot) cc_tip_hide(sh);
    return FALSE;
}

static GtkWidget *make_pill_slot(HikmahShell *sh, GtkWidget *child) {
    GtkWidget *ev = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(ev), FALSE);
    gtk_widget_add_events(ev, GDK_BUTTON_PRESS_MASK | GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    gtk_widget_set_no_show_all(ev, TRUE);
    g_signal_connect(ev, "button-press-event", G_CALLBACK(on_pill_press), sh);
    g_signal_connect(ev, "enter-notify-event", G_CALLBACK(on_pill_slot_enter), sh);
    g_signal_connect(ev, "leave-notify-event", G_CALLBACK(on_pill_slot_leave), sh);
    gtk_container_add(GTK_CONTAINER(ev), child);
    return ev;
}

GtkWidget *hikmah_cc_build_pill(HikmahShell *sh) {
    sh->cc_pill_ev = gtk_event_box_new();
    gtk_widget_set_name(sh->cc_pill_ev, "cc-pill");
    gtk_widget_add_events(sh->cc_pill_ev, GDK_BUTTON_PRESS_MASK | GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(sh->cc_pill_ev, "enter-notify-event", G_CALLBACK(on_pill_enter), sh);
    g_signal_connect(sh->cc_pill_ev, "leave-notify-event", G_CALLBACK(on_pill_leave), sh);
    g_signal_connect(sh->cc_pill_ev, "button-press-event", G_CALLBACK(on_pill_press), sh);

    /* Generous left/right breathing margin + clean spacing inside the hover pill */
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
    gtk_widget_set_valign(row, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(row, 10);
    gtk_widget_set_margin_end(row, 10);
    gtk_container_add(GTK_CONTAINER(sh->cc_pill_ev), row);

    /* 1. Bluetooth (Flexible: hidden when OFF or no BT adapter) */
    sh->cc_pill_bt_img = gtk_image_new_from_icon_name("bluetooth-active-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_pill_bt_img), 16);
    sh->cc_pill_bt_ev = make_pill_slot(sh, sh->cc_pill_bt_img);
    gtk_box_pack_start(GTK_BOX(row), sh->cc_pill_bt_ev, FALSE, FALSE, 0);

    /* 2A. Airplane Mode (Replaces Eth/Wi-Fi when ON; BT remains independent!) */
    sh->cc_pill_air_img = gtk_image_new_from_icon_name(cc_pick_icon("airplane-mode-symbolic", "network-offline-symbolic", "action-unavailable-symbolic"), GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_pill_air_img), 16);
    sh->cc_pill_air_ev = make_pill_slot(sh, sh->cc_pill_air_img);
    gtk_box_pack_start(GTK_BOX(row), sh->cc_pill_air_ev, FALSE, FALSE, 0);

    /* 2B. Ethernet (Left of Wi-Fi when both connected; crossed Ethernet when no net!) */
    sh->cc_pill_eth_img = gtk_image_new_from_icon_name(cc_pick_icon("network-wired-disconnected-symbolic", "network-wired-offline-symbolic", "network-offline-symbolic"), GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_pill_eth_img), 16);
    sh->cc_pill_eth_ev = make_pill_slot(sh, sh->cc_pill_eth_img);
    gtk_box_pack_start(GTK_BOX(row), sh->cc_pill_eth_ev, FALSE, FALSE, 0);

    /* 2C. Wi-Fi Signal Range Icon */
    sh->cc_pill_wifi_img = gtk_image_new_from_icon_name("network-wireless-signal-good-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_pill_wifi_img), 16);
    sh->cc_pill_wifi_ev = make_pill_slot(sh, sh->cc_pill_wifi_img);
    gtk_box_pack_start(GTK_BOX(row), sh->cc_pill_wifi_ev, FALSE, FALSE, 0);

    /* 3. Volume (ALWAYS visible — dynamic waves/mute!) */
    sh->cc_pill_vol_img = gtk_image_new_from_icon_name("audio-volume-high-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_pill_vol_img), 16);
    sh->cc_pill_vol_ev = make_pill_slot(sh, sh->cc_pill_vol_img);
    gtk_box_pack_start(GTK_BOX(row), sh->cc_pill_vol_ev, FALSE, FALSE, 0);

    /* 4. Battery (Flexible — hidden on Desktop PC; dynamic icon + % on Laptop!) */
    GtkWidget *bat_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
    sh->cc_pill_bat_img = gtk_image_new_from_icon_name("battery-good-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_pill_bat_img), 16);
    sh->cc_pill_bat_lbl = gtk_label_new("100%");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_pill_bat_lbl), "cc-pill-bat");
    gtk_box_pack_start(GTK_BOX(bat_box), sh->cc_pill_bat_img, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bat_box), sh->cc_pill_bat_lbl, FALSE, FALSE, 0);
    sh->cc_pill_bat_ev = make_pill_slot(sh, bat_box);
    gtk_box_pack_start(GTK_BOX(row), sh->cc_pill_bat_ev, FALSE, FALSE, 0);

    return sh->cc_pill_ev;
}

static void cc_update_pill_ui(HikmahShell *sh) {
    if (!sh->cc_pill_ev) return;

    /* 1. Bluetooth */
    if (sh->has_bt && sh->bt_on) {
        gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_bt_img),
            sh->bt_connected ? "bluetooth-active-symbolic" : "bluetooth-active-symbolic",
            GTK_ICON_SIZE_MENU);
        char tip[192];
        if (sh->bt_connected) {
            snprintf(tip, sizeof(tip), "Bluetooth: Connected (%s)", sh->bt_dev_name);
            gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_pill_bt_img), "cc-bt-conn");
        } else {
            snprintf(tip, sizeof(tip), "Bluetooth: On (Not connected)");
            gtk_style_context_remove_class(gtk_widget_get_style_context(sh->cc_pill_bt_img), "cc-bt-conn");
        }
        cc_tip_set_text(sh->cc_pill_bt_ev, tip);
        show_slot_force(sh->cc_pill_bt_ev);
    } else {
        gtk_widget_hide(sh->cc_pill_bt_ev);
    }

    /* 2. Network: Airplane / Ethernet / Wi-Fi */
    if (sh->airplane_on) {
        cc_tip_set_text(sh->cc_pill_air_ev, "Airplane Mode: On");
        show_slot_force(sh->cc_pill_air_ev);
        gtk_widget_hide(sh->cc_pill_eth_ev);
        gtk_widget_hide(sh->cc_pill_wifi_ev);
    } else {
        gtk_widget_hide(sh->cc_pill_air_ev);

        if (sh->eth_connected && sh->wifi_connected) {
            /* BOTH connected: Ethernet on left, Wi-Fi range on right */
            char etip[160], wtip[192];
            snprintf(etip, sizeof(etip), "Ethernet: Connected (%s%s%s)",
                     sh->eth_ifname, sh->eth_ip[0] ? " • " : "", sh->eth_ip);
            snprintf(wtip, sizeof(wtip), "Wi-Fi: %s (Signal: %d%%)",
                     sh->wifi_ssid[0] ? sh->wifi_ssid : "Connected", sh->wifi_signal);
            gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_eth_img), "network-wired-symbolic", GTK_ICON_SIZE_MENU);
            cc_tip_set_text(sh->cc_pill_eth_ev, etip);
            show_slot_force(sh->cc_pill_eth_ev);

            gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_wifi_img), wifi_signal_icon_name(sh->wifi_signal), GTK_ICON_SIZE_MENU);
            cc_tip_set_text(sh->cc_pill_wifi_ev, wtip);
            show_slot_force(sh->cc_pill_wifi_ev);
        } else if (sh->wifi_connected) {
            /* Only Wi-Fi connected: hide crossed Ethernet, show Wi-Fi signal range! */
            char wtip[192];
            snprintf(wtip, sizeof(wtip), "Wi-Fi: %s (Signal: %d%%)",
                     sh->wifi_ssid[0] ? sh->wifi_ssid : "Connected", sh->wifi_signal);
            gtk_widget_hide(sh->cc_pill_eth_ev);
            gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_wifi_img), wifi_signal_icon_name(sh->wifi_signal), GTK_ICON_SIZE_MENU);
            cc_tip_set_text(sh->cc_pill_wifi_ev, wtip);
            show_slot_force(sh->cc_pill_wifi_ev);
        } else if (sh->eth_connected) {
            /* Only Ethernet connected */
            char etip[160];
            snprintf(etip, sizeof(etip), "Ethernet: Connected (%s%s%s)",
                     sh->eth_ifname, sh->eth_ip[0] ? " • " : "", sh->eth_ip);
            gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_eth_img), "network-wired-symbolic", GTK_ICON_SIZE_MENU);
            cc_tip_set_text(sh->cc_pill_eth_ev, etip);
            show_slot_force(sh->cc_pill_eth_ev);
            gtk_widget_hide(sh->cc_pill_wifi_ev);
        } else {
            /* Neither connected: crossed/slashed Ethernet icon */
            gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_eth_img), cc_pick_icon("network-wired-disconnected-symbolic", "network-wired-offline-symbolic", "network-offline-symbolic"), GTK_ICON_SIZE_MENU);
            cc_tip_set_text(sh->cc_pill_eth_ev, "Network: Disconnected (No Internet)");
            show_slot_force(sh->cc_pill_eth_ev);
            gtk_widget_hide(sh->cc_pill_wifi_ev);
        }
    }

    /* 3. Volume (ALWAYS visible) */
    gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_vol_img),
        volume_icon_name(sh->volume_pct, sh->volume_muted), GTK_ICON_SIZE_MENU);
    char vtip[64];
    if (sh->volume_muted || sh->volume_pct <= 0) snprintf(vtip, sizeof(vtip), "Volume: Muted");
    else snprintf(vtip, sizeof(vtip), "Volume: %d%%", sh->volume_pct);
    cc_tip_set_text(sh->cc_pill_vol_ev, vtip);
    show_slot_force(sh->cc_pill_vol_ev);

    /* 4. Battery (Flexible: hidden on Desktop PC) */
    if (sh->has_battery) {
        char bbuf[16], btip[128];
        snprintf(bbuf, sizeof(bbuf), "%d%%", sh->bat_pct);
        snprintf(btip, sizeof(btip), "Battery: %d%% (%s)", sh->bat_pct, sh->bat_time_str);
        gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_pill_bat_img),
            battery_icon_name(sh->bat_pct, sh->bat_charging), GTK_ICON_SIZE_MENU);
        gtk_label_set_text(GTK_LABEL(sh->cc_pill_bat_lbl), bbuf);
        cc_tip_set_text(sh->cc_pill_bat_ev, btip);
        show_slot_force(sh->cc_pill_bat_ev);
    } else {
        gtk_widget_hide(sh->cc_pill_bat_ev);
    }
}

/* ==================== HARDWARE ACTIONS ==================== */
static void apply_eye_comfort_gamma(bool on) {
    if (on) {
        hikmah_spawn_detached(
            "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
            "[ -n \"$OUT\" ] && xrandr --output \"$OUT\" --gamma 1.0:0.86:0.68 2>/dev/null || true");
    } else {
        hikmah_spawn_detached(
            "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
            "[ -n \"$OUT\" ] && xrandr --output \"$OUT\" --gamma 1.0:1.0:1.0 2>/dev/null || true");
    }
}

static void apply_power_mode_hw(HikmahShell *sh, int mode) {
    if (mode < 0 || mode > 2) mode = 1;
    sh->power_mode = mode;
    hikmah_save_config(sh);
    const char *arg = (mode == 0) ? "powersave" : (mode == 2 ? "performance" : "normal");
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "sudo -n /usr/bin/hikmah-powermode %s 2>/dev/null || true", arg);
    hikmah_spawn_detached(cmd);
    cc_refresh_power_cards(sh);
    cc_rebuild_tiles(sh);
}

static gboolean cc_delayed_refresh_cb(gpointer data) {
    hikmah_cc_refresh_all((HikmahShell *)data);
    return G_SOURCE_REMOVE;
}

static void toggle_wifi_radio(HikmahShell *sh, bool target_on) {
    sh->wifi_on = target_on;
    if (target_on && sh->airplane_on) {
        sh->airplane_on = false;
        hikmah_spawn_detached("sudo -n rfkill unblock wifi 2>/dev/null || true");
    }
    hikmah_spawn_detached(target_on
        ? "sudo -n nmcli radio wifi on 2>/dev/null || nmcli radio wifi on 2>/dev/null || true"
        : "sudo -n nmcli radio wifi off 2>/dev/null || nmcli radio wifi off 2>/dev/null || true");
    hikmah_save_config(sh);
    cc_update_pill_ui(sh);
    cc_rebuild_tiles(sh);
    g_timeout_add(900, cc_delayed_refresh_cb, sh);
}

static void toggle_bt_radio(HikmahShell *sh, bool target_on) {
    sh->bt_on = target_on;
    hikmah_spawn_detached(target_on
        ? "(sudo -n rfkill unblock bluetooth 2>/dev/null || true); bluetoothctl power on 2>/dev/null || true"
        : "bluetoothctl power off 2>/dev/null || true");
    cc_update_pill_ui(sh);
    cc_rebuild_tiles(sh);
    g_timeout_add(900, cc_delayed_refresh_cb, sh);
}

static void toggle_airplane(HikmahShell *sh) {
    sh->airplane_on = !sh->airplane_on;
    if (sh->airplane_on) {
        /* Block Wi-Fi/WWAN & disable networking; Bluetooth stays independent! */
        hikmah_spawn_detached(
            "(sudo -n rfkill block wifi wwan 2>/dev/null || true); "
            "(sudo -n nmcli radio wifi off 2>/dev/null || nmcli radio wifi off 2>/dev/null || true)");
        sh->wifi_on = false;
        sh->wifi_connected = false;
        sh->hotspot_on = false;
    } else {
        hikmah_spawn_detached(
            "(sudo -n rfkill unblock wifi wwan 2>/dev/null || true); "
            "(sudo -n nmcli radio wifi on 2>/dev/null || nmcli radio wifi on 2>/dev/null || true)");
    }
    hikmah_save_config(sh);
    cc_update_pill_ui(sh);
    cc_rebuild_tiles(sh);
    g_timeout_add(900, cc_delayed_refresh_cb, sh);
}

static void toggle_hotspot(HikmahShell *sh, bool target_on) {
    if (!sh->has_wifi) return;
    sh->hotspot_on = target_on;
    if (target_on) {
        gchar *q_ssid = g_shell_quote(sh->hotspot_ssid[0] ? sh->hotspot_ssid : "Hikmah-Hotspot");
        gchar *q_pass = g_shell_quote(sh->hotspot_pass[0] ? sh->hotspot_pass : "hikmah1234");
        gchar *cmd;
        if (strcasecmp(sh->hotspot_sec, "Open") == 0) {
            cmd = g_strdup_printf(
                "sudo -n nmcli con delete Hikmah-Hotspot 2>/dev/null || true; "
                "sudo -n nmcli dev wifi hotspot con-name Hikmah-Hotspot ssid %s 2>/dev/null || true",
                q_ssid);
        } else {
            cmd = g_strdup_printf(
                "sudo -n nmcli con delete Hikmah-Hotspot 2>/dev/null || true; "
                "sudo -n nmcli dev wifi hotspot con-name Hikmah-Hotspot ssid %s password %s 2>/dev/null || true",
                q_ssid, q_pass);
        }
        hikmah_spawn_detached(cmd);
        g_free(cmd); g_free(q_ssid); g_free(q_pass);
    } else {
        hikmah_spawn_detached("sudo -n nmcli con down Hikmah-Hotspot 2>/dev/null || true");
    }
    cc_rebuild_tiles(sh);
    g_timeout_add(1200, cc_delayed_refresh_cb, sh);
}

/* ==================== POPUP PLACEMENT & SAFE FOCUS ==================== */
static void place_cc_flush(HikmahShell *sh, int aw, int ah) {
    int bh = hikmah_effective_bar_h(sh);
    int cx = sh->mon_x + sh->mon_w - aw;
    int cy = sh->mon_y + sh->mon_h - bh - ah;
    if (cx < sh->mon_x) cx = sh->mon_x;
    if (cy < sh->mon_y) cy = sh->mon_y;
    gtk_window_move(GTK_WINDOW(sh->cc_win), cx, cy);
}

static void on_cc_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->cc_win)) return;
    if (alloc->width != sh->cc_last_w || alloc->height != sh->cc_last_h) {
        sh->cc_last_w = alloc->width;
        sh->cc_last_h = alloc->height;
        place_cc_flush(sh, alloc->width, alloc->height);
    }
}

static gboolean cc_post_show_idle(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) {
        int aw = 0, ah = 0;
        gtk_window_get_size(GTK_WINDOW(sh->cc_win), &aw, &ah);
        if (aw > 0 && ah > 0) place_cc_flush(sh, aw, ah);
    }
    return G_SOURCE_REMOVE;
}

void hikmah_cc_hide(HikmahShell *sh) {
    cc_tip_hide(sh);
    if (sh->cc_focus_hide_timer) {
        g_source_remove(sh->cc_focus_hide_timer);
        sh->cc_focus_hide_timer = 0;
    }
    sh->cc_ctx_open = false;
    sh->cc_last_w = 0;
    sh->cc_last_h = 0;
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) {
        gtk_widget_hide(sh->cc_win);
        sh->last_cc_close_us = g_get_monotonic_time();
    }
    if (sh->cc_pill_ev) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->cc_pill_ev), "active");
    }
#ifdef HIKMAH_STANDALONE_CC
    gtk_main_quit();
#endif
}

static gboolean cc_check_inactive_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->cc_focus_hide_timer = 0;
    if (sh->cc_ctx_open || !sh->cc_win || !gtk_widget_get_visible(sh->cc_win)) return G_SOURCE_REMOVE;
    if ((g_get_monotonic_time() - sh->cc_opened_us) < 280000) return G_SOURCE_REMOVE;
    if (!gtk_window_is_active(GTK_WINDOW(sh->cc_win)) &&
        !gtk_window_has_toplevel_focus(GTK_WINDOW(sh->cc_win))) {
        hikmah_cc_hide(sh);
    }
    return G_SOURCE_REMOVE;
}

static void on_cc_notify_is_active(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)obj; (void)pspec;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_ctx_open || !gtk_widget_get_visible(sh->cc_win)) return;
    if (!gtk_window_is_active(GTK_WINDOW(sh->cc_win))) {
        if (sh->cc_focus_hide_timer) g_source_remove(sh->cc_focus_hide_timer);
        sh->cc_focus_hide_timer = g_timeout_add(110, cc_check_inactive_cb, sh);
    } else if (sh->cc_focus_hide_timer) {
        g_source_remove(sh->cc_focus_hide_timer);
        sh->cc_focus_hide_timer = 0;
    }
}

static gboolean on_cc_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(sh->cc_stack));
        if (cur && strcmp(cur, "main") != 0) {
            gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "main");
            cc_fit_window_height(sh);
            return TRUE;
        }
        hikmah_cc_hide(sh);
        return TRUE;
    }
    return FALSE;
}

static void on_cc_back_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "main");
    cc_rebuild_tiles(sh);
    cc_fit_window_height(sh);
}

/* ==================== SUB-PAGE 1: WI-FI (LIVE SCAN + INLINE PASSWORD + FORGET) ==================== */
static void on_wifi_connect_exec(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *ssid = (const char *)g_object_get_data(G_OBJECT(btn), "ssid");
    GtkWidget *pass_e = (GtkWidget *)g_object_get_data(G_OBJECT(btn), "pass-entry");
    if (!ssid || !ssid[0]) return;

    const char *pass = pass_e ? gtk_entry_get_text(GTK_ENTRY(pass_e)) : "";
    gchar *q_ssid = g_shell_quote(ssid);
    gchar *cmd;
    if (pass && pass[0]) {
        gchar *q_pass = g_shell_quote(pass);
        cmd = g_strdup_printf("sudo -n nmcli dev wifi connect %s password %s 2>/dev/null || nmcli dev wifi connect %s password %s 2>/dev/null || true",
                              q_ssid, q_pass, q_ssid, q_pass);
        g_free(q_pass);
    } else {
        cmd = g_strdup_printf("sudo -n nmcli dev wifi connect %s 2>/dev/null || nmcli dev wifi connect %s 2>/dev/null || true",
                              q_ssid, q_ssid);
    }
    if (sh->cc_wifi_status_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_wifi_status_lbl), "Connecting...");
    hikmah_spawn_detached(cmd);
    g_free(cmd);
    g_free(q_ssid);
    g_timeout_add(1600, cc_delayed_refresh_cb, sh);
}

static void on_wifi_disconnect_exec(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *ssid = (const char *)g_object_get_data(G_OBJECT(btn), "ssid");
    if (!ssid || !ssid[0]) return;
    gchar *q = g_shell_quote(ssid);
    gchar *cmd = g_strdup_printf("sudo -n nmcli con down id %s 2>/dev/null || nmcli con down id %s 2>/dev/null || true", q, q);
    hikmah_spawn_detached(cmd);
    g_free(cmd); g_free(q);
    g_timeout_add(900, cc_delayed_refresh_cb, sh);
}

static void on_wifi_forget_exec(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *ssid = (const char *)g_object_get_data(G_OBJECT(btn), "ssid");
    if (!ssid || !ssid[0]) return;
    gchar *q = g_shell_quote(ssid);
    gchar *cmd = g_strdup_printf("sudo -n nmcli con delete id %s 2>/dev/null || nmcli con delete id %s 2>/dev/null || true", q, q);
    hikmah_spawn_detached(cmd);
    g_free(cmd); g_free(q);
    g_timeout_add(900, cc_delayed_refresh_cb, sh);
}

static void on_wifi_row_toggle_expand(GtkWidget *btn, gpointer data) {
    (void)data;
    GtkWidget *drawer = (GtkWidget *)g_object_get_data(G_OBJECT(btn), "drawer");
    if (!drawer) return;
    if (gtk_widget_get_visible(drawer)) gtk_widget_hide(drawer);
    else show_slot_force(drawer);
}

static void cc_populate_wifi_list(HikmahShell *sh) {
    if (!sh->cc_wifi_list) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(sh->cc_wifi_list));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    sh->cc_updating_ui = true;
    if (sh->cc_wifi_sw) gtk_switch_set_active(GTK_SWITCH(sh->cc_wifi_sw), sh->wifi_on);
    sh->cc_updating_ui = false;

    if (!sh->wifi_on) {
        if (sh->cc_wifi_status_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_wifi_status_lbl), "Wi-Fi is turned off");
        gtk_widget_show_all(sh->cc_wifi_list);
        return;
    }

    if (sh->cc_wifi_status_lbl) {
        gtk_label_set_text(GTK_LABEL(sh->cc_wifi_status_lbl),
            sh->wifi_connected ? "Live networks (Connected)" : "Scanning available networks...");
    }

    FILE *fp = popen("nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list --rescan auto 2>/dev/null | head -n 20", "r");
    if (!fp) return;

    char seen[24][128];
    int scnt = 0;
    char line[320];
    while (fgets(line, sizeof(line), fp) && scnt < 24) {
        line[strcspn(line, "\r\n")] = 0;
        char *p1 = strchr(line, ':');
        if (!p1) continue;
        *p1 = 0;
        bool in_use = (line[0] == '*');
        char *rest = p1 + 1;
        char *p3 = strrchr(rest, ':');
        if (!p3) continue;
        *p3 = 0;
        char *sec = p3 + 1;
        char *p2 = strrchr(rest, ':');
        if (!p2) continue;
        *p2 = 0;
        char *ssid = rest;
        int sig = atoi(p2 + 1);
        if (!ssid[0]) continue;

        bool dup = false;
        for (int i = 0; i < scnt; i++) if (strcmp(seen[i], ssid) == 0) dup = true;
        if (dup) continue;
        snprintf(seen[scnt++], 128, "%.127s", ssid);

        GtkWidget *item = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_style_context_add_class(gtk_widget_get_style_context(item), "cc-list-card");

        GtkWidget *hdr_btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(hdr_btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(hdr_btn, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(hdr_btn), "cc-list-btn");

        GtkWidget *hrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *ic = hikmah_make_icon(wifi_signal_icon_name(sig), 16);
        GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
        GtkWidget *nl = gtk_label_new(ssid);
        gtk_label_set_xalign(GTK_LABEL(nl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(nl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(nl), "cc-tile-lbl");
        char sub[96];
        snprintf(sub, sizeof(sub), "%s • %d%% • %s",
                 in_use ? "Connected" : "Available", sig, (sec[0] && strcmp(sec, "--") != 0) ? sec : "Open");
        GtkWidget *sl = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(col), nl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(hrow), ic, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(hrow), col, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(hdr_btn), hrow);
        gtk_box_pack_start(GTK_BOX(item), hdr_btn, FALSE, FALSE, 0);

        /* Expandable Inline Dropdown Drawer (Password + Connect / Disconnect + Forget) */
        GtkWidget *drawer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_set_no_show_all(drawer, TRUE);
        if (in_use) {
            GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            GtkWidget *b_dis = gtk_button_new_with_label("Disconnect");
            GtkWidget *b_fgt = gtk_button_new_with_label("Forget");
            gtk_style_context_add_class(gtk_widget_get_style_context(b_dis), "cc-act-btn");
            gtk_style_context_add_class(gtk_widget_get_style_context(b_fgt), "cc-act-btn");
            g_object_set_data_full(G_OBJECT(b_dis), "ssid", g_strdup(ssid), g_free);
            g_object_set_data_full(G_OBJECT(b_fgt), "ssid", g_strdup(ssid), g_free);
            g_signal_connect(b_dis, "clicked", G_CALLBACK(on_wifi_disconnect_exec), sh);
            g_signal_connect(b_fgt, "clicked", G_CALLBACK(on_wifi_forget_exec), sh);
            gtk_box_pack_start(GTK_BOX(act), b_dis, TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(act), b_fgt, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(drawer), act, FALSE, FALSE, 0);
        } else {
            GtkWidget *pass_e = NULL;
            bool is_secured = (sec[0] && strcmp(sec, "--") != 0);
            if (is_secured) {
                pass_e = gtk_entry_new();
                gtk_entry_set_placeholder_text(GTK_ENTRY(pass_e), "Enter Wi-Fi password...");
                gtk_entry_set_visibility(GTK_ENTRY(pass_e), FALSE);
                gtk_style_context_add_class(gtk_widget_get_style_context(pass_e), "cc-entry");
                gtk_box_pack_start(GTK_BOX(drawer), pass_e, FALSE, FALSE, 0);
            }
            GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
            GtkWidget *b_con = gtk_button_new_with_label("Connect");
            GtkWidget *b_fgt = gtk_button_new_with_label("Forget");
            gtk_style_context_add_class(gtk_widget_get_style_context(b_con), "cc-act-btn");
            gtk_style_context_add_class(gtk_widget_get_style_context(b_con), "primary");
            gtk_style_context_add_class(gtk_widget_get_style_context(b_fgt), "cc-act-btn");
            g_object_set_data_full(G_OBJECT(b_con), "ssid", g_strdup(ssid), g_free);
            g_object_set_data(G_OBJECT(b_con), "pass-entry", pass_e);
            g_object_set_data_full(G_OBJECT(b_fgt), "ssid", g_strdup(ssid), g_free);
            g_signal_connect(b_con, "clicked", G_CALLBACK(on_wifi_connect_exec), sh);
            g_signal_connect(b_fgt, "clicked", G_CALLBACK(on_wifi_forget_exec), sh);
            gtk_box_pack_start(GTK_BOX(act), b_con, TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(act), b_fgt, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(drawer), act, FALSE, FALSE, 0);
        }

        g_object_set_data(G_OBJECT(hdr_btn), "drawer", drawer);
        g_signal_connect(hdr_btn, "clicked", G_CALLBACK(on_wifi_row_toggle_expand), sh);
        gtk_box_pack_start(GTK_BOX(item), drawer, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(sh->cc_wifi_list), item, FALSE, FALSE, 0);
    }
    pclose(fp);

    if (scnt == 0) {
        GtkWidget *empty = gtk_label_new("No Wi-Fi networks found");
        gtk_style_context_add_class(gtk_widget_get_style_context(empty), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(sh->cc_wifi_list), empty, FALSE, FALSE, 12);
    }
    gtk_widget_show_all(sh->cc_wifi_list);
}

static gboolean on_wifi_sub_sw(GtkSwitch *sw, gboolean state, gpointer data) {
    (void)sw;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_updating_ui) return FALSE;
    toggle_wifi_radio(sh, state != FALSE);
    cc_populate_wifi_list(sh);
    return FALSE;
}

static void on_wifi_refresh_btn(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    probe_network_and_bt(sh);
    cc_populate_wifi_list(sh);
}

/* ==================== SUB-PAGE 2: BLUETOOTH (SCAN / PAIR / UNPAIR / CONNECT) ==================== */
static void on_bt_dev_action(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *mac = (const char *)g_object_get_data(G_OBJECT(btn), "bt-mac");
    const char *act = (const char *)g_object_get_data(G_OBJECT(btn), "bt-act");
    if (!mac || !act) return;
    char cmd[192];
    if (strcmp(act, "pair") == 0) {
        snprintf(cmd, sizeof(cmd), "bluetoothctl pair %s && bluetoothctl trust %s && bluetoothctl connect %s", mac, mac, mac);
    } else if (strcmp(act, "unpair") == 0) {
        snprintf(cmd, sizeof(cmd), "bluetoothctl remove %s", mac);
    } else if (strcmp(act, "connect") == 0) {
        snprintf(cmd, sizeof(cmd), "bluetoothctl connect %s", mac);
    } else {
        snprintf(cmd, sizeof(cmd), "bluetoothctl disconnect %s", mac);
    }
    hikmah_spawn_detached(cmd);
    g_timeout_add(1200, cc_delayed_refresh_cb, sh);
}

static void cc_populate_bt_list(HikmahShell *sh) {
    if (!sh->cc_bt_list) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(sh->cc_bt_list));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    sh->cc_updating_ui = true;
    if (sh->cc_bt_sw) gtk_switch_set_active(GTK_SWITCH(sh->cc_bt_sw), sh->bt_on);
    sh->cc_updating_ui = false;

    if (!sh->bt_on) {
        if (sh->cc_bt_status_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_bt_status_lbl), "Bluetooth is turned off");
        gtk_widget_show_all(sh->cc_bt_list);
        return;
    }

    if (sh->cc_bt_status_lbl) {
        gtk_label_set_text(GTK_LABEL(sh->cc_bt_status_lbl),
            sh->bt_connected ? "Connected device active" : "Ready — Click Scan to find devices");
    }

    char paired_buf[2048] = "", conn_buf[2048] = "";
    hikmah_run_cmd_capture("bluetoothctl devices Paired 2>/dev/null || true", paired_buf, sizeof(paired_buf));
    hikmah_run_cmd_capture("bluetoothctl devices Connected 2>/dev/null || true", conn_buf, sizeof(conn_buf));

    FILE *fp = popen("bluetoothctl devices 2>/dev/null | head -n 20", "r");
    if (!fp) return;
    int cnt = 0;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "Device ", 7) != 0) continue;
        char *mac = line + 7;
        char *sp = strchr(mac, ' ');
        if (!sp) continue;
        *sp = 0;
        const char *name = sp + 1;
        bool is_paired = (strstr(paired_buf, mac) != NULL);
        bool is_conn   = (strstr(conn_buf, mac) != NULL);

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "cc-list-card");

        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *nl = gtk_label_new(name[0] ? name : mac);
        gtk_label_set_xalign(GTK_LABEL(nl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(nl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(nl), "cc-tile-lbl");
        GtkWidget *st = gtk_label_new(is_conn ? "Connected" : (is_paired ? "Paired" : "Available"));
        gtk_style_context_add_class(gtk_widget_get_style_context(st), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(top), nl, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(top), st, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(card), top, FALSE, FALSE, 0);

        GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *b1 = gtk_button_new_with_label(is_conn ? "Disconnect" : (is_paired ? "Connect" : "Pair"));
        gtk_style_context_add_class(gtk_widget_get_style_context(b1), "cc-act-btn");
        if (!is_conn) gtk_style_context_add_class(gtk_widget_get_style_context(b1), "primary");
        g_object_set_data_full(G_OBJECT(b1), "bt-mac", g_strdup(mac), g_free);
        g_object_set_data(G_OBJECT(b1), "bt-act", (gpointer)(is_conn ? "disconnect" : (is_paired ? "connect" : "pair")));
        g_signal_connect(b1, "clicked", G_CALLBACK(on_bt_dev_action), sh);
        gtk_box_pack_start(GTK_BOX(act), b1, TRUE, TRUE, 0);

        if (is_paired) {
            GtkWidget *b2 = gtk_button_new_with_label("Unpair");
            gtk_style_context_add_class(gtk_widget_get_style_context(b2), "cc-act-btn");
            g_object_set_data_full(G_OBJECT(b2), "bt-mac", g_strdup(mac), g_free);
            g_object_set_data(G_OBJECT(b2), "bt-act", (gpointer)"unpair");
            g_signal_connect(b2, "clicked", G_CALLBACK(on_bt_dev_action), sh);
            gtk_box_pack_start(GTK_BOX(act), b2, FALSE, FALSE, 0);
        }
        gtk_box_pack_start(GTK_BOX(card), act, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(sh->cc_bt_list), card, FALSE, FALSE, 0);
        cnt++;
    }
    pclose(fp);

    if (cnt == 0) {
        GtkWidget *empty = gtk_label_new("No Bluetooth devices found");
        gtk_style_context_add_class(gtk_widget_get_style_context(empty), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(sh->cc_bt_list), empty, FALSE, FALSE, 12);
    }
    gtk_widget_show_all(sh->cc_bt_list);
}

static gboolean on_bt_sub_sw(GtkSwitch *sw, gboolean state, gpointer data) {
    (void)sw;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_updating_ui) return FALSE;
    toggle_bt_radio(sh, state != FALSE);
    cc_populate_bt_list(sh);
    return FALSE;
}

static void on_bt_scan_btn(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_bt_status_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_bt_status_lbl), "Scanning (5s)...");
    hikmah_spawn_detached("bluetoothctl --timeout 5 scan on 2>/dev/null || true");
    g_timeout_add(2500, cc_delayed_refresh_cb, sh);
}

/* ==================== SUB-PAGE 3: WI-FI HOTSPOT ==================== */
static gboolean on_hs_sub_sw(GtkSwitch *sw, gboolean state, gpointer data) {
    (void)sw;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_updating_ui) return FALSE;
    toggle_hotspot(sh, state != FALSE);
    return FALSE;
}

static void on_hs_save_apply(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    const char *ssid = gtk_entry_get_text(GTK_ENTRY(sh->cc_hs_ssid_entry));
    const char *pass = gtk_entry_get_text(GTK_ENTRY(sh->cc_hs_pass_entry));
    gchar *sec = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(sh->cc_hs_sec_combo));

    if (ssid && ssid[0]) snprintf(sh->hotspot_ssid, sizeof(sh->hotspot_ssid), "%.63s", ssid);
    if (pass && pass[0]) snprintf(sh->hotspot_pass, sizeof(sh->hotspot_pass), "%.63s", pass);
    if (sec && sec[0])   snprintf(sh->hotspot_sec,  sizeof(sh->hotspot_sec),  "%.31s", sec);
    g_free(sec);

    if (strcasecmp(sh->hotspot_sec, "Open") != 0 && strlen(sh->hotspot_pass) < 8) {
        if (sh->cc_hs_status_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_hs_status_lbl), "Password must be 8+ characters for WPA");
        return;
    }

    hikmah_save_config(sh);
    if (sh->cc_hs_status_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_hs_status_lbl), "Saved & Hotspot applied!");
    toggle_hotspot(sh, true);
    sh->cc_updating_ui = true;
    if (sh->cc_hs_sw) gtk_switch_set_active(GTK_SWITCH(sh->cc_hs_sw), TRUE);
    sh->cc_updating_ui = false;
}

/* ==================== SUB-PAGE 4: POWER MODE (SAVING / NORMAL / POWER) ==================== */
static void cc_refresh_power_cards(HikmahShell *sh) {
    for (int i = 0; i < 3; i++) {
        if (!sh->cc_pwr_cards[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(sh->cc_pwr_cards[i]);
        if (sh->power_mode == i) gtk_style_context_add_class(sc, "on");
        else gtk_style_context_remove_class(sc, "on");
    }
}

static void on_pwr_card_clicked(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    int mode = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "pwr-mode"));
    apply_power_mode_hw(sh, mode);
}

/* ==================== MAIN PAGE: 2-COLUMN AUTO-ARRANGING TILES ==================== */
static void on_tile_wifi_toggle(GtkWidget *b, gpointer d) { (void)b; HikmahShell *sh = d; toggle_wifi_radio(sh, !sh->wifi_on); }
static void on_tile_wifi_open(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    cc_populate_wifi_list(sh);
    gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "wifi");
    cc_fit_window_height(sh);
}
static void on_tile_bt_toggle(GtkWidget *b, gpointer d) { (void)b; HikmahShell *sh = d; toggle_bt_radio(sh, !sh->bt_on); }
static void on_tile_bt_open(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    cc_populate_bt_list(sh);
    gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "bluetooth");
    cc_fit_window_height(sh);
}
static void on_tile_airplane(GtkWidget *b, gpointer d) { (void)b; toggle_airplane((HikmahShell *)d); }
static void on_tile_hs_toggle(GtkWidget *b, gpointer d) { (void)b; HikmahShell *sh = d; toggle_hotspot(sh, !sh->hotspot_on); }
static void on_tile_hs_open(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    sh->cc_updating_ui = true;
    if (sh->cc_hs_sw) gtk_switch_set_active(GTK_SWITCH(sh->cc_hs_sw), sh->hotspot_on);
    if (sh->cc_hs_ssid_entry) gtk_entry_set_text(GTK_ENTRY(sh->cc_hs_ssid_entry), sh->hotspot_ssid);
    if (sh->cc_hs_pass_entry) gtk_entry_set_text(GTK_ENTRY(sh->cc_hs_pass_entry), sh->hotspot_pass);
    sh->cc_updating_ui = false;
    gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "hotspot");
    cc_fit_window_height(sh);
}
static void on_tile_power_open(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    cc_refresh_power_cards(sh);
    gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "power");
    cc_fit_window_height(sh);
}
static void on_tile_location(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    sh->location_on = !sh->location_on;
    hikmah_save_config(sh);
    cc_rebuild_tiles(sh);
}
static void on_tile_eye_comfort(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    sh->eye_comfort_on = !sh->eye_comfort_on;
    apply_eye_comfort_gamma(sh->eye_comfort_on);
    hikmah_save_config(sh);
    cc_rebuild_tiles(sh);
}
static void on_tile_dnd(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    sh->dnd_enabled = !sh->dnd_enabled;
    hikmah_save_config(sh);
    hikmah_sync_dnd_ui(sh);
    cc_rebuild_tiles(sh);
}
static void on_tile_appearance(GtkWidget *b, gpointer d) {
    (void)b; HikmahShell *sh = d;
    hikmah_cc_hide(sh);
    if (access("/usr/bin/hikmah-settings", X_OK) == 0)
        hikmah_spawn_detached("/usr/bin/hikmah-settings appearance");
    else
        hikmah_open_taskbar_settings(sh);
}

static GtkWidget *make_split_tile(HikmahShell *sh, const char *icon_name, const char *title,
                                  const char *sub, bool is_on, GCallback toggle_cb, GCallback open_cb) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkStyleContext *bsc = gtk_widget_get_style_context(box);
    gtk_style_context_add_class(bsc, "cc-split-tile");
    if (is_on) gtk_style_context_add_class(bsc, "on");

    /* Left 30%: Icon button (Toggles On/Off) */
    GtkWidget *ibtn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(ibtn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(ibtn, FALSE);
    gtk_widget_set_size_request(ibtn, 42, 46);
    gtk_style_context_add_class(gtk_widget_get_style_context(ibtn), "cc-tile-left");
    gtk_button_set_image(GTK_BUTTON(ibtn), hikmah_make_icon(icon_name, 18));
    g_signal_connect(ibtn, "clicked", toggle_cb, sh);

    /* Right 70%: Label + subtle '>' arrow (Enters Sub-page) */
    GtkWidget *rbtn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(rbtn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(rbtn, FALSE);
    gtk_widget_set_hexpand(rbtn, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(rbtn), "cc-tile-right");

    GtkWidget *rrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    GtkWidget *tl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "cc-tile-lbl");
    gtk_box_pack_start(GTK_BOX(tcol), tl, FALSE, FALSE, 0);
    if (sub && sub[0]) {
        GtkWidget *sl = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(tcol), sl, FALSE, FALSE, 0);
    }
    GtkWidget *arr = gtk_label_new("›");
    gtk_style_context_add_class(gtk_widget_get_style_context(arr), "cc-tile-arr");
    gtk_box_pack_start(GTK_BOX(rrow), tcol, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(rrow), arr, FALSE, FALSE, 2);
    gtk_container_add(GTK_CONTAINER(rbtn), rrow);
    g_signal_connect(rbtn, "clicked", open_cb, sh);

    gtk_box_pack_start(GTK_BOX(box), ibtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), rbtn, TRUE, TRUE, 0);
    return box;
}

static GtkWidget *make_full_tile(HikmahShell *sh, const char *icon_name, const char *title,
                                 const char *sub, bool is_on, bool has_arrow, GCallback cb) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_widget_set_size_request(btn, -1, 46);
    gtk_widget_set_hexpand(btn, TRUE);
    GtkStyleContext *sc = gtk_widget_get_style_context(btn);
    gtk_style_context_add_class(sc, "cc-tile");
    if (is_on) gtk_style_context_add_class(sc, "on");

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *ic  = hikmah_make_icon(icon_name, 18);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    GtkWidget *tl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "cc-tile-lbl");
    gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
    if (sub && sub[0]) {
        GtkWidget *sl = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
    if (has_arrow) {
        GtkWidget *arr = gtk_label_new("›");
        gtk_style_context_add_class(gtk_widget_get_style_context(arr), "cc-tile-arr");
        gtk_box_pack_end(GTK_BOX(row), arr, FALSE, FALSE, 2);
    }
    gtk_container_add(GTK_CONTAINER(btn), row);
    g_signal_connect(btn, "clicked", cb, sh);
    return btn;
}

static void cc_rebuild_tiles(HikmahShell *sh) {
    if (!sh->cc_tiles_grid) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(sh->cc_tiles_grid));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    GtkWidget *tiles[12];
    int cnt = 0;

    /* 1. Wi-Fi (Flexible — omitted cleanly if no Wi-Fi card) */
    if (sh->has_wifi) {
        const char *wsub = sh->wifi_connected ? (sh->wifi_ssid[0] ? sh->wifi_ssid : "Connected")
                                              : (sh->wifi_on ? "On" : "Off");
        tiles[cnt++] = make_split_tile(sh,
            sh->wifi_connected ? wifi_signal_icon_name(sh->wifi_signal) : "network-wireless-offline-symbolic",
            "Wi-Fi", wsub, sh->wifi_on,
            G_CALLBACK(on_tile_wifi_toggle), G_CALLBACK(on_tile_wifi_open));
    }

    /* 2. Bluetooth (Flexible — omitted cleanly if no Bluetooth adapter) */
    if (sh->has_bt) {
        const char *bsub = sh->bt_connected ? sh->bt_dev_name : (sh->bt_on ? "On" : "Off");
        tiles[cnt++] = make_split_tile(sh, "bluetooth-active-symbolic",
            "Bluetooth", bsub, sh->bt_on,
            G_CALLBACK(on_tile_bt_toggle), G_CALLBACK(on_tile_bt_open));
    }

    /* 3. Airplane Mode (ALWAYS visible — auto-promotes to top-left on PC!) */
    tiles[cnt++] = make_full_tile(sh, cc_pick_icon("airplane-mode-symbolic", "network-offline-symbolic", "action-unavailable-symbolic"),
        "Airplane Mode", sh->airplane_on ? "On" : "Off", sh->airplane_on, false,
        G_CALLBACK(on_tile_airplane));

    /* 4. Wi-Fi Hotspot (Flexible — auto-removed if no Wi-Fi card) */
    if (sh->has_wifi) {
        tiles[cnt++] = make_split_tile(sh, cc_pick_icon("network-wireless-hotspot-symbolic", "network-wireless-signal-excellent-symbolic", "network-wireless-symbolic"),
            "Hotspot", sh->hotspot_on ? sh->hotspot_ssid : "Off", sh->hotspot_on,
            G_CALLBACK(on_tile_hs_toggle), G_CALLBACK(on_tile_hs_open));
    }

    /* 5. Power Mode (ALWAYS visible — opens 3-mode selector, NOT a toggle!) */
    const char *pm_lbl = (sh->power_mode == 0) ? "Power Saving" : (sh->power_mode == 2 ? "Power Mode" : "Normal");
    tiles[cnt++] = make_full_tile(sh, cc_pick_icon("power-profile-balanced-symbolic", "preferences-system-power-symbolic", "utilities-system-monitor-symbolic"),
        "Power Mode", pm_lbl, (sh->power_mode != 1), true,
        G_CALLBACK(on_tile_power_open));

    /* 6. Location (Flexible — only if location hardware exists) */
    if (sh->has_location) {
        tiles[cnt++] = make_full_tile(sh, "find-location-symbolic",
            "Location", sh->location_on ? "On" : "Off", sh->location_on, false,
            G_CALLBACK(on_tile_location));
    }

    /* 7. Eye Comfort (ALWAYS visible — blue light warm filter) */
    tiles[cnt++] = make_full_tile(sh, cc_pick_icon("night-light-symbolic", "weather-clear-night-symbolic", "display-brightness-symbolic"),
        "Eye Comfort", sh->eye_comfort_on ? "On" : "Off", sh->eye_comfort_on, false,
        G_CALLBACK(on_tile_eye_comfort));

    /* 8. Do Not Disturb (ALWAYS visible — live-synced with Notification Center) */
    tiles[cnt++] = make_full_tile(sh, cc_pick_icon("notifications-disabled-symbolic", "action-unavailable-symbolic", "audio-volume-muted-symbolic"),
        "Do Not Disturb", sh->dnd_enabled ? "On" : "Off", sh->dnd_enabled, false,
        G_CALLBACK(on_tile_dnd));

    /* 9. Appearance (Opens Settings -> Appearance: Light/Dark Adwaita, Wallpaper, Icons & Cursors) */
    if (access("/usr/bin/hikmah-settings", X_OK) == 0) {
        tiles[cnt++] = make_full_tile(sh, cc_pick_icon("preferences-desktop-theme-symbolic", "applications-graphics-symbolic", "emblem-system-symbolic"),
            "Appearance", sh->dark_theme ? "Dark" : "Light", false, true,
            G_CALLBACK(on_tile_appearance));
    }

    for (int i = 0; i < cnt; i++) {
        gtk_grid_attach(GTK_GRID(sh->cc_tiles_grid), tiles[i], i % 2, i / 2, 1, 1);
    }
    gtk_widget_show_all(sh->cc_tiles_grid);
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) {
        const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(sh->cc_stack));
        if (cur && strcmp(cur, "main") == 0) cc_fit_window_height(sh);
    }
}

/* ==================== SLIDERS & FOOTER HANDLERS ==================== */
static void on_vol_scale_changed(GtkRange *range, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_updating_ui) return;
    int v = (int)(gtk_range_get_value(range) + 0.5);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    sh->volume_pct = v;
    if (v > 0) sh->volume_muted = false;

    if (sh->has_alsa) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd),
            "amixer -q sset Master %d%% unmute 2>/dev/null || amixer -q sset PCM %d%% unmute 2>/dev/null || true", v, v);
        hikmah_spawn_detached(cmd);
    }
    cc_update_sliders_and_footer(sh);
    cc_update_pill_ui(sh);
}

static void on_vol_mute_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    sh->volume_muted = !sh->volume_muted;
    if (sh->has_alsa) {
        hikmah_spawn_detached(sh->volume_muted
            ? "amixer -q sset Master mute 2>/dev/null || true"
            : "amixer -q sset Master unmute 2>/dev/null || true");
    }
    cc_update_sliders_and_footer(sh);
    cc_update_pill_ui(sh);
}

static void on_bright_scale_changed(GtkRange *range, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->cc_updating_ui || !sh->has_brightness) return;
    int v = (int)(gtk_range_get_value(range) + 0.5);
    if (v < 5) v = 5;
    if (v > 100) v = 100;
    sh->brightness_pct = v;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "sudo -n brightnessctl -q set %d%% 2>/dev/null || brightnessctl -q set %d%% 2>/dev/null || true", v, v);
    hikmah_spawn_detached(cmd);
    char pbuf[16];
    snprintf(pbuf, sizeof(pbuf), "%d%%", v);
    if (sh->cc_bright_pct_lbl) gtk_label_set_text(GTK_LABEL(sh->cc_bright_pct_lbl), pbuf);
}

static void on_cc_pwr_menu_deactivate(GtkWidget *menu, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->cc_ctx_open = false;
    hikmah_destroy_menu_deferred(menu);
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) {
        gtk_window_present_with_time(GTK_WINDOW(sh->cc_win), GDK_CURRENT_TIME);
    }
}

static void on_cc_pwr_exec(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *act = (const char *)g_object_get_data(G_OBJECT(mi), "pwr-act");
    hikmah_cc_hide(sh);
    if (!act) return;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "/usr/bin/hikmah-power %s", act);
    hikmah_spawn_detached(cmd);
}

static void on_cc_footer_power_clicked(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    GtkWidget *menu = gtk_menu_new();
    const char *items[7][2] = {
        { "Switch user", "logout"   },
        { "Log off",     "logout"   },
        { "Lock",        "lock"     },
        { "---",         NULL       },
        { "Restart",     "reboot"   },
        { "Sleep",       "sleep"    },
        { "Shut down",   "poweroff" }
    };
    for (int i = 0; i < 7; i++) {
        if (strcmp(items[i][0], "---") == 0) {
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
            continue;
        }
        GtkWidget *mi = gtk_menu_item_new_with_label(items[i][0]);
        g_object_set_data(G_OBJECT(mi), "pwr-act", (gpointer)items[i][1]);
        g_signal_connect(mi, "activate", G_CALLBACK(on_cc_pwr_exec), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    }
    sh->cc_ctx_open = true;
    g_signal_connect(menu, "deactivate", G_CALLBACK(on_cc_pwr_menu_deactivate), sh);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu), btn, GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

static void on_cc_footer_settings_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_cc_hide(sh);
    if (access("/usr/bin/hikmah-settings", X_OK) == 0) hikmah_spawn_detached("/usr/bin/hikmah-settings");
    else hikmah_open_taskbar_settings(sh);
}

static void cc_update_sliders_and_footer(HikmahShell *sh) {
    sh->cc_updating_ui = true;

    /* Brightness row (Flexible: hidden completely if unsupported) */
    if (sh->cc_bright_row) {
        if (sh->has_brightness) {
            gtk_range_set_value(GTK_RANGE(sh->cc_bright_scale), (gdouble)sh->brightness_pct);
            char bbuf[16];
            snprintf(bbuf, sizeof(bbuf), "%d%%", sh->brightness_pct);
            gtk_label_set_text(GTK_LABEL(sh->cc_bright_pct_lbl), bbuf);
            show_slot_force(sh->cc_bright_row);
        } else {
            gtk_widget_hide(sh->cc_bright_row);
        }
    }

    /* Volume row (ALWAYS visible) */
    if (sh->cc_vol_scale) {
        gtk_range_set_value(GTK_RANGE(sh->cc_vol_scale), (gdouble)sh->volume_pct);
        gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_vol_img),
            volume_icon_name(sh->volume_pct, sh->volume_muted), GTK_ICON_SIZE_MENU);
        char vbuf[16];
        if (sh->volume_muted) snprintf(vbuf, sizeof(vbuf), "Mute");
        else snprintf(vbuf, sizeof(vbuf), "%d%%", sh->volume_pct);
        gtk_label_set_text(GTK_LABEL(sh->cc_vol_pct_lbl), vbuf);
    }

    /* Footer Left: Battery (if laptop) + Power button */
    if (sh->cc_foot_bat_box) {
        if (sh->has_battery) {
            char bbuf[24];
            snprintf(bbuf, sizeof(bbuf), "%d%%", sh->bat_pct);
            gtk_image_set_from_icon_name(GTK_IMAGE(sh->cc_foot_bat_img),
                battery_icon_name(sh->bat_pct, sh->bat_charging), GTK_ICON_SIZE_MENU);
            gtk_label_set_text(GTK_LABEL(sh->cc_foot_bat_lbl), bbuf);
            show_slot_force(sh->cc_foot_bat_box);
        } else {
            gtk_widget_hide(sh->cc_foot_bat_box);
        }
    }

    sh->cc_updating_ui = false;
}

/* ==================== SUB-PAGE BUILDERS ==================== */
static GtkWidget *make_sub_header(HikmahShell *sh, const char *title, GtkWidget **out_switch, GCallback sw_cb) {
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *back = gtk_button_new_with_label("◂");
    gtk_button_set_relief(GTK_BUTTON(back), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(back, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(back), "cc-icon-btn");
    g_signal_connect(back, "clicked", G_CALLBACK(on_cc_back_clicked), sh);

    GtkWidget *lbl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "cc-sub-title");

    gtk_box_pack_start(GTK_BOX(bar), back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), lbl, TRUE, TRUE, 0);

    if (out_switch) {
        GtkWidget *sw = gtk_switch_new();
        gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
        if (sw_cb) g_signal_connect(sw, "state-set", sw_cb, sh);
        gtk_box_pack_end(GTK_BOX(bar), sw, FALSE, FALSE, 0);
        *out_switch = sw;
    }
    return bar;
}

static GtkWidget *build_wifi_subpage(HikmahShell *sh) {
    GtkWidget *pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(pg), make_sub_header(sh, "Wi-Fi", &sh->cc_wifi_sw, G_CALLBACK(on_wifi_sub_sw)), FALSE, FALSE, 0);

    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    sh->cc_wifi_status_lbl = gtk_label_new("Networks");
    gtk_label_set_xalign(GTK_LABEL(sh->cc_wifi_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_wifi_status_lbl), "cc-tile-sub");
    GtkWidget *rbtn = gtk_button_new_with_label("Scan");
    gtk_style_context_add_class(gtk_widget_get_style_context(rbtn), "cc-act-btn");
    g_signal_connect(rbtn, "clicked", G_CALLBACK(on_wifi_refresh_btn), sh);
    gtk_box_pack_start(GTK_BOX(srow), sh->cc_wifi_status_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(srow), rbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), srow, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(sc, -1, 220);
    sh->cc_wifi_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(GTK_CONTAINER(sc), sh->cc_wifi_list);
    gtk_box_pack_start(GTK_BOX(pg), sc, TRUE, TRUE, 0);
    return pg;
}

static GtkWidget *build_bt_subpage(HikmahShell *sh) {
    GtkWidget *pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(pg), make_sub_header(sh, "Bluetooth", &sh->cc_bt_sw, G_CALLBACK(on_bt_sub_sw)), FALSE, FALSE, 0);

    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    sh->cc_bt_status_lbl = gtk_label_new("Devices");
    gtk_label_set_xalign(GTK_LABEL(sh->cc_bt_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_bt_status_lbl), "cc-tile-sub");
    GtkWidget *sbtn = gtk_button_new_with_label("Scan");
    gtk_style_context_add_class(gtk_widget_get_style_context(sbtn), "cc-act-btn");
    g_signal_connect(sbtn, "clicked", G_CALLBACK(on_bt_scan_btn), sh);
    gtk_box_pack_start(GTK_BOX(srow), sh->cc_bt_status_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(srow), sbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), srow, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(sc, -1, 220);
    sh->cc_bt_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(GTK_CONTAINER(sc), sh->cc_bt_list);
    gtk_box_pack_start(GTK_BOX(pg), sc, TRUE, TRUE, 0);
    return pg;
}

static GtkWidget *build_hotspot_subpage(HikmahShell *sh) {
    GtkWidget *pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(pg), make_sub_header(sh, "Wi-Fi Hotspot", &sh->cc_hs_sw, G_CALLBACK(on_hs_sub_sw)), FALSE, FALSE, 0);

    GtkWidget *l1 = gtk_label_new("Network Name (SSID)");
    gtk_label_set_xalign(GTK_LABEL(l1), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l1), "cc-tile-sub");
    sh->cc_hs_ssid_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_hs_ssid_entry), "cc-entry");
    gtk_entry_set_text(GTK_ENTRY(sh->cc_hs_ssid_entry), sh->hotspot_ssid);

    GtkWidget *l2 = gtk_label_new("Password (8+ characters)");
    gtk_label_set_xalign(GTK_LABEL(l2), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l2), "cc-tile-sub");
    sh->cc_hs_pass_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_hs_pass_entry), "cc-entry");
    gtk_entry_set_text(GTK_ENTRY(sh->cc_hs_pass_entry), sh->hotspot_pass);

    GtkWidget *l3 = gtk_label_new("Security");
    gtk_label_set_xalign(GTK_LABEL(l3), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l3), "cc-tile-sub");
    sh->cc_hs_sec_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(sh->cc_hs_sec_combo), "WPA2-PSK");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(sh->cc_hs_sec_combo), "WPA3-SAE");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(sh->cc_hs_sec_combo), "Open");
    gtk_combo_box_set_active(GTK_COMBO_BOX(sh->cc_hs_sec_combo), 0);

    sh->cc_hs_status_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(sh->cc_hs_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_hs_status_lbl), "cc-tile-sub");

    GtkWidget *abtn = gtk_button_new_with_label("Save & Start Hotspot");
    gtk_style_context_add_class(gtk_widget_get_style_context(abtn), "cc-act-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(abtn), "primary");
    g_signal_connect(abtn, "clicked", G_CALLBACK(on_hs_save_apply), sh);

    gtk_box_pack_start(GTK_BOX(pg), l1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), sh->cc_hs_ssid_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), l2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), sh->cc_hs_pass_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), l3, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), sh->cc_hs_sec_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pg), sh->cc_hs_status_lbl, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(pg), abtn, FALSE, FALSE, 2);
    return pg;
}

static GtkWidget *build_power_subpage(HikmahShell *sh) {
    GtkWidget *pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_pack_start(GTK_BOX(pg), make_sub_header(sh, "Power Mode", NULL, NULL), FALSE, FALSE, 0);

    const char *modes[3][3] = {
        { "battery-low-symbolic",               "Power Saving", "Reduce CPU frequency to extend battery life" },
        { cc_pick_icon("power-profile-balanced-symbolic", "preferences-system-power-symbolic", "utilities-system-monitor-symbolic"),    "Normal",       "Balanced performance and power efficiency"   },
        { cc_pick_icon("power-profile-performance-symbolic", "battery-full-charged-symbolic", "weather-clear-symbolic"), "Power Mode",   "Maximum CPU clock and responsiveness"        }
    };
    for (int i = 0; i < 3; i++) {
        GtkWidget *btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(btn), "cc-tile");

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget *ic  = hikmah_make_icon(modes[i][0], 20);
        GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        GtkWidget *tl  = gtk_label_new(modes[i][1]);
        gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(tl), "cc-tile-lbl");
        GtkWidget *sl  = gtk_label_new(modes[i][2]);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(sl), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "cc-tile-sub");
        gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(btn), row);

        g_object_set_data(G_OBJECT(btn), "pwr-mode", GINT_TO_POINTER(i));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_pwr_card_clicked), sh);
        sh->cc_pwr_cards[i] = btn;
        gtk_box_pack_start(GTK_BOX(pg), btn, FALSE, FALSE, 0);
    }
    return pg;
}

/* ==================== INIT, PERIODIC POLL & TOGGLE ==================== */
static gboolean cc_periodic_poll_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    cc_probe_all(sh);
    cc_update_pill_ui(sh);
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) {
        cc_update_sliders_and_footer(sh);
        const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(sh->cc_stack));
        if (cur && strcmp(cur, "main") == 0) cc_rebuild_tiles(sh);
    }
    return G_SOURCE_CONTINUE;
}

void hikmah_cc_refresh_all(HikmahShell *sh) {
    cc_probe_all(sh);
    cc_update_pill_ui(sh);
    cc_update_sliders_and_footer(sh);
    cc_rebuild_tiles(sh);
    if (sh->cc_win && gtk_widget_get_visible(sh->cc_win)) {
        const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(sh->cc_stack));
        if (cur && strcmp(cur, "wifi") == 0) cc_populate_wifi_list(sh);
        else if (cur && strcmp(cur, "bluetooth") == 0) cc_populate_bt_list(sh);
    }
}

void hikmah_cc_init(HikmahShell *sh) {
    sh->cc_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->cc_win, "hikmah-cc-win");
    gtk_window_set_decorated(GTK_WINDOW(sh->cc_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->cc_win), GDK_WINDOW_TYPE_HINT_NORMAL);
    gtk_window_set_gravity(GTK_WINDOW(sh->cc_win), GDK_GRAVITY_NORTH_WEST);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->cc_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->cc_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->cc_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->cc_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->cc_win));

    g_signal_connect(sh->cc_win, "notify::is-active", G_CALLBACK(on_cc_notify_is_active), sh);
    g_signal_connect(sh->cc_win, "key-press-event",   G_CALLBACK(on_cc_key), sh);
    g_signal_connect(sh->cc_win, "size-allocate",     G_CALLBACK(on_cc_size_allocate), sh);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(root), 10);
    gtk_container_add(GTK_CONTAINER(sh->cc_win), root);

    /* Stack: Main Control Center + Sub-pages (Instant switch, zero heavy animation!) */
    /* Custom Above-Taskbar Ghost Tooltip Popup (never clipped below taskbar!) */
    sh->cc_tip_win = gtk_window_new(GTK_WINDOW_POPUP);
    gtk_widget_set_name(sh->cc_tip_win, "hikmah-ghost-tip");
    gtk_window_set_decorated(GTK_WINDOW(sh->cc_tip_win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->cc_tip_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->cc_tip_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->cc_tip_win), TRUE);
    sh->cc_tip_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_tip_lbl), "ghost-tip-lbl");
    gtk_container_add(GTK_CONTAINER(sh->cc_tip_win), sh->cc_tip_lbl);

    sh->cc_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(sh->cc_stack), GTK_STACK_TRANSITION_TYPE_NONE);
    /* CRITICAL: vhomogeneous=FALSE eliminates the empty bottom gap! Window shrinks/grows
       tightly to fit active page and anchors flush bottom-to-top above the taskbar. */
    gtk_stack_set_vhomogeneous(GTK_STACK(sh->cc_stack), FALSE);
    gtk_box_pack_start(GTK_BOX(root), sh->cc_stack, FALSE, FALSE, 0);

    /* ---- MAIN PAGE ---- */
    GtkWidget *main_pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

    /* Section A: 2-Column Auto-Arranging Tiles */
    sh->cc_tiles_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(sh->cc_tiles_grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(sh->cc_tiles_grid), 6);
    gtk_grid_set_column_homogeneous(GTK_GRID(sh->cc_tiles_grid), TRUE);
    gtk_box_pack_start(GTK_BOX(main_pg), sh->cc_tiles_grid, FALSE, FALSE, 0);

    /* Section B: Sliders (Brightness TOP if supported + Volume BOTTOM always) */
    GtkWidget *sl_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(sl_box), "cc-sliders-box");

    /* Brightness row (Flexible) */
    sh->cc_bright_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_no_show_all(sh->cc_bright_row, TRUE);
    GtkWidget *bic = hikmah_make_icon("display-brightness-symbolic", 16);
    sh->cc_bright_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 5.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(sh->cc_bright_scale), FALSE);
    gtk_widget_set_hexpand(sh->cc_bright_scale, TRUE);
    g_signal_connect(sh->cc_bright_scale, "value-changed", G_CALLBACK(on_bright_scale_changed), sh);
    sh->cc_bright_pct_lbl = gtk_label_new("100%");
    gtk_widget_set_size_request(sh->cc_bright_pct_lbl, 34, -1);
    gtk_label_set_xalign(GTK_LABEL(sh->cc_bright_pct_lbl), 1.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_bright_pct_lbl), "cc-tile-sub");
    gtk_box_pack_start(GTK_BOX(sh->cc_bright_row), bic, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(sh->cc_bright_row), sh->cc_bright_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(sh->cc_bright_row), sh->cc_bright_pct_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sl_box), sh->cc_bright_row, FALSE, FALSE, 0);

    /* Volume row (Always visible + clickable icon to Mute/Unmute) */
    GtkWidget *vrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    sh->cc_vol_icon_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(sh->cc_vol_icon_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->cc_vol_icon_btn, FALSE);
    gtk_widget_set_tooltip_text(sh->cc_vol_icon_btn, "Mute / Unmute");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_vol_icon_btn), "cc-icon-btn");
    sh->cc_vol_img = gtk_image_new_from_icon_name("audio-volume-high-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_vol_img), 16);
    gtk_button_set_image(GTK_BUTTON(sh->cc_vol_icon_btn), sh->cc_vol_img);
    g_signal_connect(sh->cc_vol_icon_btn, "clicked", G_CALLBACK(on_vol_mute_clicked), sh);

    sh->cc_vol_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(sh->cc_vol_scale), FALSE);
    gtk_widget_set_hexpand(sh->cc_vol_scale, TRUE);
    g_signal_connect(sh->cc_vol_scale, "value-changed", G_CALLBACK(on_vol_scale_changed), sh);

    sh->cc_vol_pct_lbl = gtk_label_new("70%");
    gtk_widget_set_size_request(sh->cc_vol_pct_lbl, 34, -1);
    gtk_label_set_xalign(GTK_LABEL(sh->cc_vol_pct_lbl), 1.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_vol_pct_lbl), "cc-tile-sub");

    gtk_box_pack_start(GTK_BOX(vrow), sh->cc_vol_icon_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vrow), sh->cc_vol_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(vrow), sh->cc_vol_pct_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sl_box), vrow, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(main_pg), sl_box, FALSE, FALSE, 0);

    gtk_stack_add_named(GTK_STACK(sh->cc_stack), main_pg,                  "main");
    gtk_stack_add_named(GTK_STACK(sh->cc_stack), build_wifi_subpage(sh),   "wifi");
    gtk_stack_add_named(GTK_STACK(sh->cc_stack), build_bt_subpage(sh),     "bluetooth");
    gtk_stack_add_named(GTK_STACK(sh->cc_stack), build_hotspot_subpage(sh),"hotspot");
    gtk_stack_add_named(GTK_STACK(sh->cc_stack), build_power_subpage(sh),  "power");

    /* Section C: Thin Horizontal Divider + Footer Bar (Battery + Power ... Settings) */
    GtkWidget *fsep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(fsep), "cc-sep");
    gtk_box_pack_start(GTK_BOX(root), fsep, FALSE, FALSE, 5);

    GtkWidget *foot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    /* Laptop Battery Info (Hidden on Desktop PC) */
    sh->cc_foot_bat_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_widget_set_no_show_all(sh->cc_foot_bat_box, TRUE);
    sh->cc_foot_bat_img = gtk_image_new_from_icon_name("battery-good-symbolic", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(sh->cc_foot_bat_img), 16);
    sh->cc_foot_bat_lbl = gtk_label_new("100%");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_foot_bat_lbl), "cc-foot-lbl");
    gtk_box_pack_start(GTK_BOX(sh->cc_foot_bat_box), sh->cc_foot_bat_img, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sh->cc_foot_bat_box), sh->cc_foot_bat_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(foot), sh->cc_foot_bat_box, FALSE, FALSE, 2);

    /* Power Menu Button (Bottom-Left on PC, next to Battery on Laptop!) */
    sh->cc_foot_pwr_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(sh->cc_foot_pwr_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->cc_foot_pwr_btn, FALSE);
    gtk_widget_set_tooltip_text(sh->cc_foot_pwr_btn, "Power");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_foot_pwr_btn), "cc-icon-btn");
    gtk_button_set_image(GTK_BUTTON(sh->cc_foot_pwr_btn), hikmah_make_icon("system-shutdown-symbolic", 16));
    g_signal_connect(sh->cc_foot_pwr_btn, "clicked", G_CALLBACK(on_cc_footer_power_clicked), sh);
    gtk_box_pack_start(GTK_BOX(foot), sh->cc_foot_pwr_btn, FALSE, FALSE, 0);

    /* Settings Button (Bottom-Right -> opens Taskbar Settings until full Settings app is built) */
    GtkWidget *set_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(set_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(set_btn, FALSE);
    gtk_widget_set_tooltip_text(set_btn, "Taskbar & Theme Settings");
    gtk_style_context_add_class(gtk_widget_get_style_context(set_btn), "cc-icon-btn");
    gtk_button_set_image(GTK_BUTTON(set_btn), hikmah_make_icon("emblem-system-symbolic", 16));
    g_signal_connect(set_btn, "clicked", G_CALLBACK(on_cc_footer_settings_clicked), sh);
    gtk_box_pack_end(GTK_BOX(foot), set_btn, FALSE, FALSE, 0);

    gtk_box_pack_end(GTK_BOX(root), foot, FALSE, FALSE, 0);

    /* Initial live hardware probe + 3-second polling */
    cc_probe_all(sh);
    if (sh->eye_comfort_on) apply_eye_comfort_gamma(true);
    cc_update_pill_ui(sh);
    cc_update_sliders_and_footer(sh);
    cc_rebuild_tiles(sh);
    g_timeout_add_seconds(3, cc_periodic_poll_cb, sh);
}

void hikmah_cc_toggle(HikmahShell *sh) {
    if (gtk_widget_get_visible(sh->cc_win)) {
        hikmah_cc_hide(sh);
        return;
    }
    if ((g_get_monotonic_time() - sh->last_cc_close_us) < 220000) return;

    hikmah_hide_popups_except(sh, "cc");
    sh->cc_opened_us = g_get_monotonic_time();
    sh->cc_last_w = 0;
    sh->cc_last_h = 0;

    cc_probe_all(sh);
    cc_update_pill_ui(sh);
    cc_rebuild_tiles(sh);
    cc_update_sliders_and_footer(sh);
    gtk_stack_set_visible_child_name(GTK_STACK(sh->cc_stack), "main");

    int cw = 336;
    gtk_widget_set_size_request(sh->cc_win, cw, -1);
    gtk_window_resize(GTK_WINDOW(sh->cc_win), cw, 1);
    gtk_widget_show_all(sh->cc_win);
    /* Re-apply flexible visibility (no_show_all children) */
    cc_update_sliders_and_footer(sh);

    int aw = cw, ah = 300;
    gtk_window_get_size(GTK_WINDOW(sh->cc_win), &aw, &ah);
    place_cc_flush(sh, aw, ah);
    g_idle_add(cc_post_show_idle, sh);
    gtk_window_present_with_time(GTK_WINDOW(sh->cc_win), GDK_CURRENT_TIME);
    if (sh->cc_pill_ev) gtk_style_context_add_class(gtk_widget_get_style_context(sh->cc_pill_ev), "active");
}
