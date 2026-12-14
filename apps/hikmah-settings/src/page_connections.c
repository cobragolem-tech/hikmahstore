/*
 * Hikmah Settings v2.0 — Connections Hub (One UI Drill-Down Style)
 *   - ZERO outdated nm-connection-editor!
 *   - Built-in Wi-Fi toggle, live scan, available networks list, connect/password/disconnect/hidden
 *   - Built-in Bluetooth toggle, scan, pair/connect/disconnect (graceful PC "not detected" message)
 *   - Built-in Mobile Hotspot (SSID, Password, Security, Live On/Off)
 *   - Built-in Flight/Airplane Mode & Wired Ethernet status
 */

#include "hikmah-settings.h"

static void conn_go_main(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->conn_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->conn_stack), "main");
}

/* ==================== WI-FI SUB-PAGE ==================== */
static void wifi_refresh_list(HikmahSettings *hs);

static void on_wifi_connect_clicked(GtkWidget *btn, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    const char *ssid = (const char *)g_object_get_data(G_OBJECT(btn), "wifi-ssid");
    bool is_sec  = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "wifi-sec")) != 0;
    bool is_conn = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "wifi-conn")) != 0;
    if (!ssid || !ssid[0]) return;

    gchar *qs = g_shell_quote(ssid);
    if (is_conn) {
        gchar *cmd = g_strdup_printf("sudo -n nmcli connection down %s 2>/dev/null || nmcli connection down %s 2>/dev/null || true", qs, qs);
        hs_spawn_bg(cmd);
        g_free(cmd);
    } else if (is_sec) {
        char pw[128] = "";
        char msg[256];
        snprintf(msg, sizeof(msg), "Enter Wi-Fi password for \"%s\":", ssid);
        if (hs_prompt_password(hs, "Connect to Wi-Fi", msg, pw, sizeof(pw)) && pw[0]) {
            gchar *qp = g_shell_quote(pw);
            gchar *cmd = g_strdup_printf(
                "sudo -n nmcli dev wifi connect %s password %s 2>/dev/null || nmcli dev wifi connect %s password %s 2>/dev/null || true",
                qs, qp, qs, qp);
            hs_spawn_bg(cmd);
            g_free(cmd); g_free(qp);
        }
    } else {
        gchar *cmd = g_strdup_printf("sudo -n nmcli dev wifi connect %s 2>/dev/null || nmcli dev wifi connect %s 2>/dev/null || true", qs, qs);
        hs_spawn_bg(cmd);
        g_free(cmd);
    }
    g_free(qs);
    wifi_refresh_list(hs);
}

static void on_wifi_add_hidden(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons("Add Wi-Fi Network", GTK_WINDOW(hs->win),
        GTK_DIALOG_MODAL, "Cancel", GTK_RESPONSE_CANCEL, "Connect", GTK_RESPONSE_OK, NULL);
    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 14);
    GtkWidget *e_ssid = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e_ssid), "Network Name (SSID)");
    GtkWidget *e_pass = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e_pass), "Password (leave blank if open)");
    gtk_entry_set_visibility(GTK_ENTRY(e_pass), FALSE);
    gtk_box_pack_start(GTK_BOX(box), e_ssid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), e_pass, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(area), box);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *ss = gtk_entry_get_text(GTK_ENTRY(e_ssid));
        const char *pw = gtk_entry_get_text(GTK_ENTRY(e_pass));
        if (ss && ss[0]) {
            gchar *qs = g_shell_quote(ss);
            gchar *cmd = (pw && pw[0])
                ? g_strdup_printf("nmcli dev wifi connect %s password %s hidden yes 2>/dev/null || true", qs, g_shell_quote(pw))
                : g_strdup_printf("nmcli dev wifi connect %s hidden yes 2>/dev/null || true", qs);
            hs_spawn_bg(cmd);
            g_free(cmd); g_free(qs);
        }
    }
    gtk_widget_destroy(dlg);
    wifi_refresh_list(hs);
}

static void wifi_refresh_list(HikmahSettings *hs) {
    if (!hs->wifi_list_box) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(hs->wifi_list_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    if (!hs->has_wifi) {
        if (hs->wifi_status_lbl) gtk_label_set_text(GTK_LABEL(hs->wifi_status_lbl), "No Wi-Fi adapter detected on this PC");
        if (hs->conn_wifi_sub) gtk_label_set_text(GTK_LABEL(hs->conn_wifi_sub), "Not available on this PC");
        GtkWidget *l = gtk_label_new("No wireless hardware found. Connect via Ethernet or plug in a USB Wi-Fi adapter.");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(hs->wifi_list_box), l, FALSE, FALSE, 6);
        gtk_widget_show_all(hs->wifi_list_box);
        return;
    }

    char rstate[32] = "";
    hs_run_capture("nmcli radio wifi 2>/dev/null || true", rstate, sizeof(rstate));
    bool on = (strcasestr(rstate, "enabled") != NULL);
    hs->updating_ui = true;
    if (hs->wifi_sw) gtk_switch_set_active(GTK_SWITCH(hs->wifi_sw), on ? TRUE : FALSE);
    hs->updating_ui = false;

    if (!on) {
        if (hs->wifi_status_lbl) gtk_label_set_text(GTK_LABEL(hs->wifi_status_lbl), "Wi-Fi is turned off");
        if (hs->conn_wifi_sub) gtk_label_set_text(GTK_LABEL(hs->conn_wifi_sub), "Off");
        GtkWidget *l = gtk_label_new("Turn on Wi-Fi above to scan for available networks.");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(hs->wifi_list_box), l, FALSE, FALSE, 6);
        gtk_widget_show_all(hs->wifi_list_box);
        return;
    }

    char out[4096] = "";
    hs_run_capture("nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list 2>/dev/null | head -n 16", out, sizeof(out));
    char *save = NULL;
    char *line = strtok_r(out, "\n", &save);
    int shown = 0;
    char conn_ssid[128] = "";

    while (line) {
        char *p1 = strchr(line, ':');
        char *p2 = p1 ? strchr(p1 + 1, ':') : NULL;
        char *p3 = p2 ? strchr(p2 + 1, ':') : NULL;
        if (p1 && p2 && p3) {
            *p1 = 0; *p2 = 0; *p3 = 0;
            bool in_use = (line[0] == '*');
            const char *ssid = p1 + 1;
            int sig = atoi(p2 + 1);
            const char *sec = p3 + 1;
            if (ssid[0]) {
                if (in_use) snprintf(conn_ssid, sizeof(conn_ssid), "%.127s", ssid);
                if (shown > 0) hs_add_card_sep(hs->wifi_list_box);
                GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
                GtkWidget *ic = hs_make_icon(sig > 65 ? "network-wireless-signal-excellent-symbolic" : "network-wireless-signal-good-symbolic", 18);
                char sub[96];
                snprintf(sub, sizeof(sub), "%s • Signal %d%% • %s", in_use ? "Connected" : "Available", sig, sec[0] ? sec : "Open");
                GtkWidget *b = gtk_button_new_with_label(in_use ? "Disconnect" : "Connect");
                gtk_style_context_add_class(gtk_widget_get_style_context(b), "hs-btn");
                if (!in_use) gtk_style_context_add_class(gtk_widget_get_style_context(b), "primary");
                g_object_set_data_full(G_OBJECT(b), "wifi-ssid", g_strdup(ssid), g_free);
                g_object_set_data(G_OBJECT(b), "wifi-sec",  GINT_TO_POINTER((sec[0] && strcasecmp(sec, "--") != 0) ? 1 : 0));
                g_object_set_data(G_OBJECT(b), "wifi-conn", GINT_TO_POINTER(in_use ? 1 : 0));
                g_signal_connect(b, "clicked", G_CALLBACK(on_wifi_connect_clicked), hs);

                gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(row), hs_make_row_text(ssid, sub), TRUE, TRUE, 0);
                gtk_box_pack_end(GTK_BOX(row), b, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(hs->wifi_list_box), row, FALSE, FALSE, 0);
                shown++;
            }
        }
        line = strtok_r(NULL, "\n", &save);
    }

    if (shown == 0) {
        GtkWidget *l = gtk_label_new("No networks found yet — click Scan to search again.");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(hs->wifi_list_box), l, FALSE, FALSE, 6);
    }

    if (hs->wifi_status_lbl) {
        char st[192];
        if (conn_ssid[0]) snprintf(st, sizeof(st), "Connected to %s", conn_ssid);
        else snprintf(st, sizeof(st), "On — %d network%s available", shown, shown == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(hs->wifi_status_lbl), st);
    }
    if (hs->conn_wifi_sub) gtk_label_set_text(GTK_LABEL(hs->conn_wifi_sub), conn_ssid[0] ? conn_ssid : "On — Not connected");
    gtk_widget_show_all(hs->wifi_list_box);
}

static gboolean on_wifi_sw_toggled(GtkSwitch *sw, gboolean st, gpointer data) {
    (void)sw;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui) return FALSE;
    hs_spawn_bg(st ? "sudo -n nmcli radio wifi on 2>/dev/null || nmcli radio wifi on 2>/dev/null || true"
                   : "sudo -n nmcli radio wifi off 2>/dev/null || nmcli radio wifi off 2>/dev/null || true");
    wifi_refresh_list(hs);
    return FALSE;
}

static void on_wifi_rescan(GtkWidget *b, gpointer d) {
    (void)b;
    hs_spawn_bg("nmcli dev wifi rescan 2>/dev/null || true");
    wifi_refresh_list((HikmahSettings *)d);
}

static GtkWidget *build_wifi_subpage(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *pg = hs_wrap_subpage("Wi-Fi", G_CALLBACK(conn_go_main), hs, &inner);

    GtkWidget *c1 = hs_make_card();
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *tl = gtk_label_new("Wi-Fi");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-row-title");
    hs->wifi_status_lbl = gtk_label_new("Checking...");
    gtk_label_set_xalign(GTK_LABEL(hs->wifi_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->wifi_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), hs->wifi_status_lbl, FALSE, FALSE, 0);
    hs->wifi_sw = gtk_switch_new();
    gtk_widget_set_valign(hs->wifi_sw, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(hs->wifi_sw, hs->has_wifi ? TRUE : FALSE);
    g_signal_connect(hs->wifi_sw, "state-set", G_CALLBACK(on_wifi_sw_toggled), hs);
    gtk_box_pack_start(GTK_BOX(r), col, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r), hs->wifi_sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(hdr), hs_make_group_lbl("Available networks"), TRUE, TRUE, 0);
    GtkWidget *b_sc = gtk_button_new_with_label("Scan");
    GtkWidget *b_ad = gtk_button_new_with_label("+ Add network");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_sc), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_ad), "hs-btn");
    gtk_widget_set_sensitive(b_sc, hs->has_wifi ? TRUE : FALSE);
    gtk_widget_set_sensitive(b_ad, hs->has_wifi ? TRUE : FALSE);
    g_signal_connect(b_sc, "clicked", G_CALLBACK(on_wifi_rescan),     hs);
    g_signal_connect(b_ad, "clicked", G_CALLBACK(on_wifi_add_hidden), hs);
    gtk_box_pack_end(GTK_BOX(hdr), b_ad, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), b_sc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), hdr, FALSE, FALSE, 0);

    hs->wifi_list_box = hs_make_card();
    gtk_box_pack_start(GTK_BOX(inner), hs->wifi_list_box, FALSE, FALSE, 0);
    return pg;
}

/* ==================== BLUETOOTH SUB-PAGE ==================== */
static void bt_refresh_list(HikmahSettings *hs);

static void on_bt_dev_action(GtkWidget *btn, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    const char *mac = (const char *)g_object_get_data(G_OBJECT(btn), "bt-mac");
    bool is_conn = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "bt-conn")) != 0;
    if (!mac || !mac[0]) return;
    gchar *qm = g_shell_quote(mac);
    gchar *cmd = is_conn
        ? g_strdup_printf("bluetoothctl disconnect %s 2>/dev/null || true", qm)
        : g_strdup_printf("(bluetoothctl pair %s 2>/dev/null || true); (bluetoothctl trust %s 2>/dev/null || true); bluetoothctl connect %s 2>/dev/null || true", qm, qm, qm);
    hs_spawn_bg(cmd);
    g_free(cmd); g_free(qm);
    bt_refresh_list(hs);
}

static void bt_refresh_list(HikmahSettings *hs) {
    if (!hs->bt_list_box) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(hs->bt_list_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    if (!hs->has_bt) {
        if (hs->bt_status_lbl) gtk_label_set_text(GTK_LABEL(hs->bt_status_lbl), "Bluetooth not detected on your PC");
        if (hs->conn_bt_sub)   gtk_label_set_text(GTK_LABEL(hs->conn_bt_sub),   "Not connected on your PC");
        GtkWidget *l = gtk_label_new("No Bluetooth hardware adapter found. Plug in a Bluetooth USB dongle to pair devices.");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(hs->bt_list_box), l, FALSE, FALSE, 6);
        gtk_widget_show_all(hs->bt_list_box);
        return;
    }

    char pst[128] = "";
    hs_run_capture("bluetoothctl show 2>/dev/null | grep -i 'Powered:' | head -n1 || true", pst, sizeof(pst));
    bool on = (strcasestr(pst, "yes") != NULL);
    hs->updating_ui = true;
    if (hs->bt_sw) gtk_switch_set_active(GTK_SWITCH(hs->bt_sw), on ? TRUE : FALSE);
    hs->updating_ui = false;

    if (!on) {
        if (hs->bt_status_lbl) gtk_label_set_text(GTK_LABEL(hs->bt_status_lbl), "Off");
        if (hs->conn_bt_sub)   gtk_label_set_text(GTK_LABEL(hs->conn_bt_sub),   "Off");
        GtkWidget *l = gtk_label_new("Turn on Bluetooth to see paired and nearby devices.");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(hs->bt_list_box), l, FALSE, FALSE, 6);
        gtk_widget_show_all(hs->bt_list_box);
        return;
    }

    char out[2048] = "";
    hs_run_capture("bluetoothctl devices 2>/dev/null | head -n 14 || true", out, sizeof(out));
    char *save = NULL;
    char *line = strtok_r(out, "\n", &save);
    int shown = 0;
    char active_dev[128] = "";

    while (line) {
        if (strncmp(line, "Device ", 7) == 0) {
            char *mac = line + 7;
            char *sp = strchr(mac, ' ');
            if (sp) {
                *sp = 0;
                const char *dname = sp + 1;
                char info[256] = "";
                gchar *icmd = g_strdup_printf("bluetoothctl info %s 2>/dev/null | grep -i 'Connected:' | head -n1 || true", mac);
                hs_run_capture(icmd, info, sizeof(info));
                g_free(icmd);
                bool conn = (strcasestr(info, "yes") != NULL);
                if (conn) snprintf(active_dev, sizeof(active_dev), "%.127s", dname);

                if (shown > 0) hs_add_card_sep(hs->bt_list_box);
                GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
                GtkWidget *ic = hs_make_icon("bluetooth-active-symbolic", 18);
                GtkWidget *b = gtk_button_new_with_label(conn ? "Disconnect" : "Connect");
                gtk_style_context_add_class(gtk_widget_get_style_context(b), "hs-btn");
                if (!conn) gtk_style_context_add_class(gtk_widget_get_style_context(b), "primary");
                g_object_set_data_full(G_OBJECT(b), "bt-mac", g_strdup(mac), g_free);
                g_object_set_data(G_OBJECT(b), "bt-conn", GINT_TO_POINTER(conn ? 1 : 0));
                g_signal_connect(b, "clicked", G_CALLBACK(on_bt_dev_action), hs);

                gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(row), hs_make_row_text(dname, conn ? "Connected" : mac), TRUE, TRUE, 0);
                gtk_box_pack_end(GTK_BOX(row), b, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(hs->bt_list_box), row, FALSE, FALSE, 0);
                shown++;
            }
        }
        line = strtok_r(NULL, "\n", &save);
    }

    if (shown == 0) {
        GtkWidget *l = gtk_label_new("No Bluetooth devices found — click Scan to discover nearby devices.");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(hs->bt_list_box), l, FALSE, FALSE, 6);
    }
    if (hs->bt_status_lbl) gtk_label_set_text(GTK_LABEL(hs->bt_status_lbl), active_dev[0] ? active_dev : "On — Ready");
    if (hs->conn_bt_sub)   gtk_label_set_text(GTK_LABEL(hs->conn_bt_sub),   active_dev[0] ? active_dev : "On");
    gtk_widget_show_all(hs->bt_list_box);
}

static gboolean on_bt_sw_toggled(GtkSwitch *sw, gboolean st, gpointer data) {
    (void)sw;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui) return FALSE;
    hs_spawn_bg(st ? "bluetoothctl power on 2>/dev/null || true" : "bluetoothctl power off 2>/dev/null || true");
    bt_refresh_list(hs);
    return FALSE;
}

static void on_bt_scan(GtkWidget *b, gpointer d) {
    (void)b;
    hs_spawn_bg("bluetoothctl --timeout 6 scan on 2>/dev/null || true");
    bt_refresh_list((HikmahSettings *)d);
}

static GtkWidget *build_bt_subpage(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *pg = hs_wrap_subpage("Bluetooth", G_CALLBACK(conn_go_main), hs, &inner);

    GtkWidget *c1 = hs_make_card();
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *tl = gtk_label_new("Bluetooth");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-row-title");
    hs->bt_status_lbl = gtk_label_new("Checking...");
    gtk_label_set_xalign(GTK_LABEL(hs->bt_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->bt_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), hs->bt_status_lbl, FALSE, FALSE, 0);
    hs->bt_sw = gtk_switch_new();
    gtk_widget_set_valign(hs->bt_sw, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(hs->bt_sw, hs->has_bt ? TRUE : FALSE);
    g_signal_connect(hs->bt_sw, "state-set", G_CALLBACK(on_bt_sw_toggled), hs);
    gtk_box_pack_start(GTK_BOX(r), col, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r), hs->bt_sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(hdr), hs_make_group_lbl("Paired & Available devices"), TRUE, TRUE, 0);
    GtkWidget *bs = gtk_button_new_with_label("Scan (6s)");
    gtk_style_context_add_class(gtk_widget_get_style_context(bs), "hs-btn");
    gtk_widget_set_sensitive(bs, hs->has_bt ? TRUE : FALSE);
    g_signal_connect(bs, "clicked", G_CALLBACK(on_bt_scan), hs);
    gtk_box_pack_end(GTK_BOX(hdr), bs, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), hdr, FALSE, FALSE, 0);

    hs->bt_list_box = hs_make_card();
    gtk_box_pack_start(GTK_BOX(inner), hs->bt_list_box, FALSE, FALSE, 0);
    return pg;
}

/* ==================== HOTSPOT SUB-PAGE ==================== */
static gboolean on_hs_sw_toggled(GtkSwitch *sw, gboolean st, gpointer data) {
    (void)sw;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui) return FALSE;
    const char *ss = hs->hs_ssid_entry ? gtk_entry_get_text(GTK_ENTRY(hs->hs_ssid_entry)) : "Hikmah-Hotspot";
    const char *pw = hs->hs_pass_entry ? gtk_entry_get_text(GTK_ENTRY(hs->hs_pass_entry)) : "hikmah1234";
    if (ss && ss[0]) snprintf(hs->hotspot_ssid, sizeof(hs->hotspot_ssid), "%.63s", ss);
    if (pw && pw[0]) snprintf(hs->hotspot_pass, sizeof(hs->hotspot_pass), "%.63s", pw);
    hs_save_and_enforce(hs);

    if (st) {
        gchar *qs = g_shell_quote(hs->hotspot_ssid);
        gchar *qp = g_shell_quote(hs->hotspot_pass);
        gchar *cmd = g_strdup_printf("nmcli dev wifi hotspot ssid %s password %s 2>/dev/null || true", qs, qp);
        hs_spawn_bg(cmd);
        g_free(cmd); g_free(qs); g_free(qp);
        if (hs->hs_status_lbl) gtk_label_set_text(GTK_LABEL(hs->hs_status_lbl), "Hotspot active");
        if (hs->conn_hs_sub)   gtk_label_set_text(GTK_LABEL(hs->conn_hs_sub),   hs->hotspot_ssid);
    } else {
        hs_spawn_bg("nmcli connection down Hotspot 2>/dev/null || true");
        if (hs->hs_status_lbl) gtk_label_set_text(GTK_LABEL(hs->hs_status_lbl), "Off");
        if (hs->conn_hs_sub)   gtk_label_set_text(GTK_LABEL(hs->conn_hs_sub),   "Off");
    }
    return FALSE;
}

static GtkWidget *build_hotspot_subpage(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *pg = hs_wrap_subpage("Mobile Hotspot", G_CALLBACK(conn_go_main), hs, &inner);

    GtkWidget *c1 = hs_make_card();
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *tl = gtk_label_new("Mobile Hotspot");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-row-title");
    hs->hs_status_lbl = gtk_label_new(hs->has_wifi ? "Off" : "Requires Wi-Fi adapter");
    gtk_label_set_xalign(GTK_LABEL(hs->hs_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->hs_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), hs->hs_status_lbl, FALSE, FALSE, 0);
    hs->hs_sw = gtk_switch_new();
    gtk_widget_set_valign(hs->hs_sw, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(hs->hs_sw, hs->has_wifi ? TRUE : FALSE);
    g_signal_connect(hs->hs_sw, "state-set", G_CALLBACK(on_hs_sw_toggled), hs);
    gtk_box_pack_start(GTK_BOX(r), col, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r), hs->hs_sw, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    hs->hs_ssid_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->hs_ssid_entry), "hs-field");
    gtk_entry_set_text(GTK_ENTRY(hs->hs_ssid_entry), hs->hotspot_ssid);
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs->hs_ssid_entry), "Network name (SSID)");
    hs->hs_pass_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->hs_pass_entry), "hs-field");
    gtk_entry_set_text(GTK_ENTRY(hs->hs_pass_entry), hs->hotspot_pass);
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs->hs_pass_entry), "Password (8+ chars)");
    gtk_box_pack_start(GTK_BOX(c1), hs_make_row_text("Network name (SSID)", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), hs->hs_ssid_entry, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_row_text("Password", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), hs->hs_pass_entry, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);
    return pg;
}

/* ==================== WIRED ETHERNET SUB-PAGE ==================== */
static void eth_refresh(HikmahSettings *hs) {
    char ip[160] = "";
    hs_run_capture("ip -4 -o addr show scope global 2>/dev/null | awk '{print $2 \": \" $4}' | head -n1", ip, sizeof(ip));
    if (hs->eth_status_lbl) gtk_label_set_text(GTK_LABEL(hs->eth_status_lbl), ip[0] ? "Connected" : "Disconnected");
    if (hs->eth_ip_lbl)     gtk_label_set_text(GTK_LABEL(hs->eth_ip_lbl),     ip[0] ? ip : "No active IPv4 address");
    if (hs->conn_eth_sub)   gtk_label_set_text(GTK_LABEL(hs->conn_eth_sub),   ip[0] ? ip : "Not connected");
}

static void on_eth_refresh(GtkWidget *b, gpointer d) { (void)b; eth_refresh((HikmahSettings *)d); }
static void on_eth_dhcp(GtkWidget *b, gpointer d) {
    (void)b;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'sudo dhclient -v; ip -4 addr; echo; read -p \"Press Enter...\" _'");
    eth_refresh((HikmahSettings *)d);
}
static void on_eth_ping(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'ping -c 4 1.1.1.1; echo; read -p \"Press Enter...\" _'");
}

static GtkWidget *build_eth_subpage(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *pg = hs_wrap_subpage("Ethernet & Network Status", G_CALLBACK(conn_go_main), hs, &inner);

    GtkWidget *c1 = hs_make_card();
    GtkWidget *r1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r1), hs_make_row_text("Connection State", "Active wired or virtual interface"), TRUE, TRUE, 0);
    hs->eth_status_lbl = gtk_label_new("Checking...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->eth_status_lbl), "hs-row-title");
    gtk_box_pack_end(GTK_BOX(r1), hs->eth_status_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r1, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *r2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r2), hs_make_row_text("IPv4 Address", NULL), TRUE, TRUE, 0);
    hs->eth_ip_lbl = gtk_label_new("...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->eth_ip_lbl), "hs-row-sub");
    gtk_box_pack_end(GTK_BOX(r2), hs->eth_ip_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), r2, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b1 = gtk_button_new_with_label("Refresh");
    GtkWidget *b2 = gtk_button_new_with_label("Renew DHCP");
    GtkWidget *b3 = gtk_button_new_with_label("Ping 1.1.1.1");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b2), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b3), "hs-btn");
    g_signal_connect(b1, "clicked", G_CALLBACK(on_eth_refresh), hs);
    g_signal_connect(b2, "clicked", G_CALLBACK(on_eth_dhcp),    hs);
    g_signal_connect(b3, "clicked", G_CALLBACK(on_eth_ping),    hs);
    gtk_box_pack_start(GTK_BOX(brow), b1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b3, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);
    return pg;
}

/* ==================== CONNECTIONS HUB ==================== */
static void conn_open_wifi(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; wifi_refresh_list(hs); gtk_stack_set_visible_child_name(GTK_STACK(hs->conn_stack), "wifi"); }
static void conn_open_bt(GtkWidget *b, gpointer d)   { (void)b; HikmahSettings *hs = d; bt_refresh_list(hs);   gtk_stack_set_visible_child_name(GTK_STACK(hs->conn_stack), "bt"); }
static void conn_open_hs(GtkWidget *b, gpointer d)   { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->conn_stack), "hotspot"); }
static void conn_open_eth(GtkWidget *b, gpointer d)  { (void)b; HikmahSettings *hs = d; eth_refresh(hs);       gtk_stack_set_visible_child_name(GTK_STACK(hs->conn_stack), "eth"); }

static gboolean on_conn_airplane(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->airplane_on = st;
    hs_spawn_bg(st
        ? "(sudo -n rfkill block wifi wwan 2>/dev/null || true); (sudo -n nmcli radio wifi off 2>/dev/null || true)"
        : "(sudo -n rfkill unblock wifi wwan 2>/dev/null || true); (sudo -n nmcli radio wifi on 2>/dev/null || true)");
    hs_save_and_enforce(hs);
    return FALSE;
}

void hs_connections_on_enter(HikmahSettings *hs) {
    if (hs->conn_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->conn_stack), "main");
    wifi_refresh_list(hs);
    bt_refresh_list(hs);
    eth_refresh(hs);
}

GtkWidget *hs_build_connections_page(HikmahSettings *hs) {
    hs->conn_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hs->conn_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hs->conn_stack), 160);

    GtkWidget *inner = NULL;
    GtkWidget *main_pg = hs_wrap_page("Connections", "Wi-Fi, Bluetooth, Flight mode, Mobile Hotspot & Ethernet", &inner);

    GtkWidget *c1 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c1), hs_make_drill_row("network-wireless-symbolic", "Wi-Fi", "Checking...", &hs->conn_wifi_sub, G_CALLBACK(conn_open_wifi), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_drill_row("bluetooth-symbolic", "Bluetooth", "Checking...", &hs->conn_bt_sub, G_CALLBACK(conn_open_bt), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_icon_switch_row("airplane-mode-symbolic", "Flight mode", "Turn off Wi-Fi and mobile wireless connections", hs->airplane_on, G_CALLBACK(on_conn_airplane), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    GtkWidget *c2 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c2), hs_make_drill_row("network-wireless-hotspot-symbolic", "Mobile Hotspot", "Off", &hs->conn_hs_sub, G_CALLBACK(conn_open_hs), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c2);
    gtk_box_pack_start(GTK_BOX(c2), hs_make_drill_row("network-wired-symbolic", "Wired Ethernet & IPv4", "Checking...", &hs->conn_eth_sub, G_CALLBACK(conn_open_eth), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    gtk_stack_add_named(GTK_STACK(hs->conn_stack), main_pg,                  "main");
    gtk_stack_add_named(GTK_STACK(hs->conn_stack), build_wifi_subpage(hs),   "wifi");
    gtk_stack_add_named(GTK_STACK(hs->conn_stack), build_bt_subpage(hs),     "bt");
    gtk_stack_add_named(GTK_STACK(hs->conn_stack), build_hotspot_subpage(hs),"hotspot");
    gtk_stack_add_named(GTK_STACK(hs->conn_stack), build_eth_subpage(hs),    "eth");

    eth_refresh(hs);
    return hs->conn_stack;
}
