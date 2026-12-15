#include "hikmah-gallery.h"

static bool mpv_ipc_cmd(VideoPlayer *vp, const char *json_cmd, char *resp_out, size_t resp_sz) {
    if (resp_out && resp_sz > 0) resp_out[0] = '\0';
    if (!vp->active || !vp->sock_path[0]) return false;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;

    struct timeval tv = { 0, 120000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", vp->sock_path);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return false;
    }

    size_t len = strlen(json_cmd);
    ssize_t wr = write(fd, json_cmd, len);
    if (wr <= 0) { close(fd); return false; }

    if (resp_out && resp_sz > 1) {
        size_t total = 0;
        char buf[4096];
        for (int tries = 0; tries < 6; tries++) {
            ssize_t r = read(fd, buf, sizeof(buf) - 1);
            if (r <= 0) break;
            buf[r] = '\0';
            char *p = buf;
            while (*p) {
                char *nl = strchr(p, '\n');
                size_t l = nl ? (size_t)(nl - p) : strlen(p);
                if (strstr(p, "\"error\"") != NULL) {
                    if (l >= resp_sz) l = resp_sz - 1;
                    memcpy(resp_out, p, l);
                    resp_out[l] = '\0';
                    close(fd);
                    return true;
                }
                if (!nl) break;
                p = nl + 1;
            }
            if (total + (size_t)r < resp_sz - 1) {
                memcpy(resp_out + total, buf, (size_t)r);
                total += (size_t)r;
                resp_out[total] = '\0';
            }
        }
    }
    close(fd);
    return true;
}

static bool mpv_get_double(VideoPlayer *vp, const char *prop, double *out) {
    char cmd[128], resp[512];
    snprintf(cmd, sizeof(cmd), "{\"command\":[\"get_property\",\"%s\"]}\n", prop);
    if (!mpv_ipc_cmd(vp, cmd, resp, sizeof(resp))) return false;
    char *d = strstr(resp, "\"data\":");
    if (!d) return false;
    d += 7;
    if (strncmp(d, "null", 4) == 0) return false;
    *out = atof(d);
    return true;
}

static bool mpv_get_bool(VideoPlayer *vp, const char *prop, bool *out) {
    char cmd[128], resp[512];
    snprintf(cmd, sizeof(cmd), "{\"command\":[\"get_property\",\"%s\"]}\n", prop);
    if (!mpv_ipc_cmd(vp, cmd, resp, sizeof(resp))) return false;
    char *d = strstr(resp, "\"data\":");
    if (!d) return false;
    d += 7;
    if (strncmp(d, "true", 4) == 0)  { *out = true;  return true; }
    if (strncmp(d, "false", 5) == 0) { *out = false; return true; }
    return false;
}

static void extract_json_str(const char *obj, const char *key, char *out, size_t n) {
    out[0] = '\0';
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(obj, pat);
    if (!p) return;
    p += strlen(pat);
    size_t i = 0;
    while (p[i] && p[i] != '"' && i + 1 < n) {
        if (p[i] == '\\' && p[i + 1]) p++;
        out[i] = p[i];
        i++;
    }
    out[i] = '\0';
}

static void mpv_refresh_tracks(VideoPlayer *vp) {
    char resp[16384];
    vp->track_count = 0;
    if (!mpv_ipc_cmd(vp, "{\"command\":[\"get_property\",\"track-list\"]}\n", resp, sizeof(resp))) return;

    const char *p = strstr(resp, "\"data\":[");
    if (!p) return;
    p += 8;

    while (*p && vp->track_count < HG_MAX_TRACKS) {
        const char *os = strchr(p, '{');
        if (!os) break;
        const char *oe = strchr(os, '}');
        if (!oe) break;

        size_t len = (size_t)(oe - os + 1);
        char obj[1024];
        if (len >= sizeof(obj)) len = sizeof(obj) - 1;
        memcpy(obj, os, len);
        obj[len] = '\0';

        char type[16] = "", lang[32] = "", title[64] = "", codec[32] = "";
        extract_json_str(obj, "type",  type,  sizeof(type));
        extract_json_str(obj, "lang",  lang,  sizeof(lang));
        extract_json_str(obj, "title", title, sizeof(title));
        extract_json_str(obj, "codec", codec, sizeof(codec));

        if (strcmp(type, "audio") == 0 || strcmp(type, "sub") == 0) {
            const char *idp = strstr(obj, "\"id\":");
            int id = idp ? atoi(idp + 5) : 0;
            bool sel = (strstr(obj, "\"selected\":true") != NULL);
            if (id > 0) {
                MpvTrack *t = &vp->tracks[vp->track_count++];
                t->id = id;
                snprintf(t->type, sizeof(t->type), "%s", type);
                t->selected = sel;
                if (title[0] && lang[0])      snprintf(t->label, sizeof(t->label), "Track %d — %s (%s)", id, title, lang);
                else if (title[0])            snprintf(t->label, sizeof(t->label), "Track %d — %s", id, title);
                else if (lang[0] && codec[0]) snprintf(t->label, sizeof(t->label), "Track %d — %s [%s]", id, lang, codec);
                else if (lang[0])             snprintf(t->label, sizeof(t->label), "Track %d — %s", id, lang);
                else if (codec[0])            snprintf(t->label, sizeof(t->label), "Track %d (%s)", id, codec);
                else                          snprintf(t->label, sizeof(t->label), "Track %d", id);
            }
        }
        p = oe + 1;
    }
}

static void vp_update_play_icon(VideoPlayer *vp) {
    if (!vp->img_play) return;
    gtk_image_set_from_icon_name(GTK_IMAGE(vp->img_play),
        vp->paused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic",
        GTK_ICON_SIZE_BUTTON);
}

static void vp_update_mute_icon(VideoPlayer *vp) {
    if (!vp->img_mute) return;
    const char *ic = vp->muted || vp->volume <= 0.5 ? "audio-volume-muted-symbolic"
                   : (vp->volume < 35.0 ? "audio-volume-low-symbolic"
                   : (vp->volume < 70.0 ? "audio-volume-medium-symbolic" : "audio-volume-high-symbolic"));
    gtk_image_set_from_icon_name(GTK_IMAGE(vp->img_mute), ic, GTK_ICON_SIZE_MENU);
}

void hg_video_volume_delta(GalApp *app, double delta) {
    VideoPlayer *vp = &app->vp;
    double nv = vp->volume + delta;
    if (nv < 0.0) nv = 0.0;
    if (nv > 100.0) nv = 100.0;
    vp->volume = nv;
    vp->muted = (nv <= 0.5);
    vp->ignore_vol = true;
    if (vp->vol_scale) gtk_range_set_value(GTK_RANGE(vp->vol_scale), nv);
    vp->ignore_vol = false;
    if (vp->active) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"volume\",%.0f]}\n", nv);
        mpv_ipc_cmd(vp, cmd, NULL, 0);
        if (!vp->muted) mpv_ipc_cmd(vp, "{\"command\":[\"set_property\",\"mute\",false]}\n", NULL, 0);
    }
    vp_update_mute_icon(vp);
}

void hg_video_set_boost_2x(GalApp *app, bool enable) {
    VideoPlayer *vp = &app->vp;
    if (!vp->active) return;
    if (enable && !vp->boost_2x) {
        vp->pre_boost_speed = vp->speed > 0.1 ? vp->speed : 1.0;
        vp->boost_2x = true;
        mpv_ipc_cmd(vp, "{\"command\":[\"set_property\",\"speed\",2.0]}\n", NULL, 0);
        if (vp->btn_speed) gtk_button_set_label(GTK_BUTTON(vp->btn_speed), "2x >>");
    } else if (!enable && vp->boost_2x) {
        vp->boost_2x = false;
        double back = vp->pre_boost_speed > 0.1 ? vp->pre_boost_speed : 1.0;
        vp->speed = back;
        char cmd[128], lbl[16];
        snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"speed\",%.2f]}\n", back);
        mpv_ipc_cmd(vp, cmd, NULL, 0);
        snprintf(lbl, sizeof(lbl), "%.2gx", back);
        if (vp->btn_speed) gtk_button_set_label(GTK_BUTTON(vp->btn_speed), lbl);
    }
}

static gboolean on_fs_pointer_poll(gpointer data) {
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    if (!vp->is_fs || !vp->active) {
        if (vp->fs_top_revealer) gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), FALSE);
        vp->fs_poll_tid = 0;
        return G_SOURCE_REMOVE;
    }
    GdkDisplay *disp = gdk_display_get_default();
    if (!disp) return G_SOURCE_CONTINUE;
    GdkSeat *seat = gdk_display_get_default_seat(disp);
    GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
    if (!ptr) return G_SOURCE_CONTINUE;

    int px = 0, py = 0;
    gdk_device_get_position(ptr, NULL, &px, &py);
    gboolean shown = gtk_revealer_get_reveal_child(GTK_REVEALER(vp->fs_top_revealer));
    if (!shown && py <= 8) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), TRUE);
    } else if (shown && py > 54) {
        gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), FALSE);
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_vp_poll(gpointer data) {
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    if (!vp->active) { vp->poll_tid = 0; return G_SOURCE_REMOVE; }

    if (vp->mpv_pid > 0) {
        int st = 0;
        if (waitpid(vp->mpv_pid, &st, WNOHANG) != 0) {
            vp->mpv_pid = 0;
            vp->active = false;
            vp->paused = true;
            vp_update_play_icon(vp);
            vp->poll_tid = 0;
            return G_SOURCE_REMOVE;
        }
    }

    double pos = vp->pos, dur = vp->dur;
    bool paused = vp->paused;
    if (mpv_get_double(vp, "duration", &dur) && dur > 0.0) vp->dur = dur;
    if (mpv_get_double(vp, "time-pos", &pos)) vp->pos = pos;
    if (mpv_get_bool(vp, "pause", &paused)) {
        if (paused != vp->paused) {
            vp->paused = paused;
            vp_update_play_icon(vp);
        }
    }

    char c1[32], c2[32];
    hg_fmt_dur(vp->pos, c1, sizeof(c1));
    hg_fmt_dur(vp->dur, c2, sizeof(c2));
    gtk_label_set_text(GTK_LABEL(vp->lbl_cur), c1);
    gtk_label_set_text(GTK_LABEL(vp->lbl_tot), c2);

    if (vp->dur > 0.1) {
        vp->ignore_seek = true;
        double pct = (vp->pos / vp->dur) * 100.0;
        if (pct < 0.0) pct = 0.0;
        if (pct > 100.0) pct = 100.0;
        gtk_range_set_value(GTK_RANGE(vp->seek_scale), pct);
        vp->ignore_seek = false;
    }
    return G_SOURCE_CONTINUE;
}

void hg_video_toggle_pause(GalApp *app) {
    VideoPlayer *vp = &app->vp;
    if (!vp->active) {
        if (vp->cur_file[0]) hg_video_play(app, vp->cur_file);
        return;
    }
    mpv_ipc_cmd(vp, "{\"command\":[\"cycle\",\"pause\"]}\n", NULL, 0);
    vp->paused = !vp->paused;
    vp_update_play_icon(vp);
}

void hg_video_seek_rel(GalApp *app, double delta) {
    VideoPlayer *vp = &app->vp;
    if (!vp->active) return;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"command\":[\"seek\",%.2f,\"relative\"]}\n", delta);
    mpv_ipc_cmd(vp, cmd, NULL, 0);
    vp->pos += delta;
    if (vp->pos < 0.0) vp->pos = 0.0;
    if (vp->dur > 0.0 && vp->pos > vp->dur) vp->pos = vp->dur;
}

void hg_video_toggle_fullscreen(GalApp *app) {
    VideoPlayer *vp = &app->vp;
    vp->is_fs = !vp->is_fs;
    if (vp->is_fs) {
        gtk_window_fullscreen(GTK_WINDOW(app->win));
        if (app->viewer_hdr)   gtk_widget_hide(app->viewer_hdr);
        if (app->filmstrip_sc) gtk_widget_hide(app->filmstrip_sc);
        if (vp->fs_top_revealer) gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), FALSE);
        if (vp->fs_poll_tid == 0) vp->fs_poll_tid = g_timeout_add(80, on_fs_pointer_poll, app);
    } else {
        if (vp->fs_poll_tid > 0) { g_source_remove(vp->fs_poll_tid); vp->fs_poll_tid = 0; }
        if (vp->fs_top_revealer) gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), FALSE);
        gtk_window_unfullscreen(GTK_WINDOW(app->win));
        if (app->viewer_hdr)   gtk_widget_show(app->viewer_hdr);
        if (app->filmstrip_sc) gtk_widget_show(app->filmstrip_sc);
    }
}

static void on_fs_min_btn(GtkButton *b, gpointer d)     { (void)b; gtk_window_iconify(GTK_WINDOW(((GalApp *)d)->win)); }
static void on_fs_restore_btn(GtkButton *b, gpointer d) { (void)b; hg_video_toggle_fullscreen((GalApp *)d); }
static void on_fs_close_btn(GtkButton *b, gpointer d)   { (void)b; GalApp *app = (GalApp *)d; hg_video_stop(app); gtk_main_quit(); }

static void on_vp_play_btn(GtkButton *b, gpointer d)  { (void)b; hg_video_toggle_pause((GalApp *)d); }
static void on_vp_rew_btn(GtkButton *b, gpointer d)   { (void)b; hg_video_seek_rel((GalApp *)d, -10.0); }
static void on_vp_fwd_btn(GtkButton *b, gpointer d)   { (void)b; hg_video_seek_rel((GalApp *)d,  10.0); }
static void on_vp_fs_btn(GtkButton *b, gpointer d)    { (void)b; hg_video_toggle_fullscreen((GalApp *)d); }

static gboolean on_vp_seek_change(GtkRange *r, GtkScrollType st, gdouble val, gpointer data) {
    (void)r; (void)st;
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    if (vp->ignore_seek || !vp->active || vp->dur <= 0.1) return FALSE;
    if (val < 0.0) val = 0.0;
    if (val > 100.0) val = 100.0;
    double target = (val / 100.0) * vp->dur;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"command\":[\"seek\",%.2f,\"absolute\"]}\n", target);
    mpv_ipc_cmd(vp, cmd, NULL, 0);
    vp->pos = target;
    return FALSE;
}

static void on_vp_mute_btn(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    if (!vp->active) return;
    mpv_ipc_cmd(vp, "{\"command\":[\"cycle\",\"mute\"]}\n", NULL, 0);
    vp->muted = !vp->muted;
    vp_update_mute_icon(vp);
}

static gboolean on_vp_vol_change(GtkRange *r, GtkScrollType st, gdouble val, gpointer data) {
    (void)r; (void)st;
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    if (vp->ignore_vol) return FALSE;
    if (val < 0.0) val = 0.0;
    if (val > 100.0) val = 100.0;
    vp->volume = val;
    vp->muted = (val <= 0.5);
    if (vp->active) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"volume\",%.0f]}\n", val);
        mpv_ipc_cmd(vp, cmd, NULL, 0);
        if (!vp->muted) mpv_ipc_cmd(vp, "{\"command\":[\"set_property\",\"mute\",false]}\n", NULL, 0);
    }
    vp_update_mute_icon(vp);
    return FALSE;
}

static void on_speed_item(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    int pct = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "spd"));
    double spd = (double)pct / 100.0;
    vp->speed = spd;
    vp->boost_2x = false;
    char cmd[128], lbl[16];
    snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"speed\",%.2f]}\n", spd);
    mpv_ipc_cmd(vp, cmd, NULL, 0);
    snprintf(lbl, sizeof(lbl), "%.2gx", spd);
    gtk_button_set_label(GTK_BUTTON(vp->btn_speed), lbl);
}

static void on_vp_speed_btn(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);
    const int spds[] = { 50, 75, 100, 125, 150, 200 };
    for (int i = 0; i < 6; i++) {
        char lb[24];
        snprintf(lb, sizeof(lb), "%.2gx%s", spds[i] / 100.0, spds[i] == 100 ? " (Normal)" : "");
        GtkWidget *mi = gtk_menu_item_new_with_label(lb);
        g_object_set_data(G_OBJECT(mi), "spd", GINT_TO_POINTER(spds[i]));
        g_signal_connect(mi, "activate", G_CALLBACK(on_speed_item), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mi);
    }
    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), GTK_WIDGET(b), GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

static void on_audio_track_item(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int aid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "tid"));
    char cmd[128];
    if (aid <= 0) snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"aid\",\"no\"]}\n");
    else          snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"aid\",%d]}\n", aid);
    mpv_ipc_cmd(&app->vp, cmd, NULL, 0);
}

static void on_vp_audio_btn(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    mpv_refresh_tracks(vp);

    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);
    int cnt = 0;
    for (int i = 0; i < vp->track_count; i++) {
        if (strcmp(vp->tracks[i].type, "audio") != 0) continue;
        char lbl[160];
        snprintf(lbl, sizeof(lbl), "%s%s", vp->tracks[i].selected ? "● " : "   ", vp->tracks[i].label);
        GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
        g_object_set_data(G_OBJECT(mi), "tid", GINT_TO_POINTER(vp->tracks[i].id));
        g_signal_connect(mi, "activate", G_CALLBACK(on_audio_track_item), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mi);
        cnt++;
    }
    if (cnt == 0) {
        GtkWidget *mi = gtk_menu_item_new_with_label("No audio tracks found");
        gtk_widget_set_sensitive(mi, FALSE);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mi);
    } else {
        gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
        GtkWidget *mo = gtk_menu_item_new_with_label("Disable Audio");
        g_object_set_data(G_OBJECT(mo), "tid", GINT_TO_POINTER(0));
        g_signal_connect(mo, "activate", G_CALLBACK(on_audio_track_item), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mo);
    }
    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), GTK_WIDGET(b), GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

static void on_sub_track_item(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int sid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "tid"));
    char cmd[128];
    if (sid <= 0) snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"sid\",\"no\"]}\n");
    else          snprintf(cmd, sizeof(cmd), "{\"command\":[\"set_property\",\"sid\",%d]}\n", sid);
    mpv_ipc_cmd(&app->vp, cmd, NULL, 0);
}

static void on_sub_load_file(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    GalApp *app = (GalApp *)data;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Load Subtitle File (.srt, .ass, .vtt)", GTK_WINDOW(app->win),
        GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Load", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Subtitles (*.srt, *.ass, *.ssa, *.vtt, *.sub)");
    gtk_file_filter_add_pattern(flt, "*.srt");
    gtk_file_filter_add_pattern(flt, "*.ass");
    gtk_file_filter_add_pattern(flt, "*.ssa");
    gtk_file_filter_add_pattern(flt, "*.vtt");
    gtk_file_filter_add_pattern(flt, "*.sub");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            char esc[1200];
            size_t j = 0;
            for (size_t i = 0; fn[i] && j + 2 < sizeof(esc); i++) {
                if (fn[i] == '"' || fn[i] == '\\') esc[j++] = '\\';
                esc[j++] = fn[i];
            }
            esc[j] = '\0';
            char cmd[1400];
            snprintf(cmd, sizeof(cmd), "{\"command\":[\"sub-add\",\"%s\",\"select\"]}\n", esc);
            mpv_ipc_cmd(&app->vp, cmd, NULL, 0);
            g_free(fn);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_vp_sub_btn(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    VideoPlayer *vp = &app->vp;
    mpv_refresh_tracks(vp);

    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);

    GtkWidget *moff = gtk_menu_item_new_with_label("Off (No Subtitles)");
    g_object_set_data(G_OBJECT(moff), "tid", GINT_TO_POINTER(0));
    g_signal_connect(moff, "activate", G_CALLBACK(on_sub_track_item), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), moff);

    for (int i = 0; i < vp->track_count; i++) {
        if (strcmp(vp->tracks[i].type, "sub") != 0) continue;
        char lbl[160];
        snprintf(lbl, sizeof(lbl), "%s%s", vp->tracks[i].selected ? "● " : "   ", vp->tracks[i].label);
        GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
        g_object_set_data(G_OBJECT(mi), "tid", GINT_TO_POINTER(vp->tracks[i].id));
        g_signal_connect(mi, "activate", G_CALLBACK(on_sub_track_item), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mi);
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
    GtkWidget *mload = gtk_menu_item_new_with_label("Load External Subtitle (.srt / .vtt)...");
    g_signal_connect(mload, "activate", G_CALLBACK(on_sub_load_file), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), mload);

    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), GTK_WIDGET(b), GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

static gboolean on_stage_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    (void)d;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    cairo_set_source_rgb(cr, 0.04, 0.04, 0.05);
    cairo_rectangle(cr, 0, 0, aw, ah);
    cairo_fill(cr);
    return FALSE;
}

static gboolean on_stage_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    GalApp *app = (GalApp *)data;
    if (ev->button != 1) return FALSE;
    int aw = gtk_widget_get_allocated_width(w);
    if (ev->type == GDK_2BUTTON_PRESS) {
        if (ev->x < aw * 0.35)      hg_video_seek_rel(app, -10.0);
        else if (ev->x > aw * 0.65) hg_video_seek_rel(app,  10.0);
        else                        hg_video_toggle_fullscreen(app);
        return TRUE;
    }
    return FALSE;
}

GtkWidget *hg_video_build_ui(GalApp *app) {
    VideoPlayer *vp = &app->vp;
    memset(vp, 0, sizeof(*vp));
    vp->volume = 100.0;
    vp->speed  = 1.0;
    vp->pre_boost_speed = 1.0;

    vp->root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    vp->fs_top_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(vp->fs_top_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_transition_duration(GTK_REVEALER(vp->fs_top_revealer), 160);
    gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), FALSE);

    GtkWidget *fs_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(fs_bar), "hg-fs-topbar");
    vp->lbl_fs_title = gtk_label_new("Gallery — Video");
    gtk_label_set_xalign(GTK_LABEL(vp->lbl_fs_title), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(vp->lbl_fs_title), PANGO_ELLIPSIZE_MIDDLE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->lbl_fs_title), "hg-title");

    GtkWidget *b_fs_min = gtk_button_new_from_icon_name("window-minimize-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(b_fs_min), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(b_fs_min, FALSE);
    gtk_widget_set_tooltip_text(b_fs_min, "Minimize");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_fs_min), "hg-icon-btn");
    g_signal_connect(b_fs_min, "clicked", G_CALLBACK(on_fs_min_btn), app);

    GtkWidget *b_fs_res = gtk_button_new_from_icon_name("window-restore-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(b_fs_res), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(b_fs_res, FALSE);
    gtk_widget_set_tooltip_text(b_fs_res, "Exit Fullscreen (Normal Window)");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_fs_res), "hg-icon-btn");
    g_signal_connect(b_fs_res, "clicked", G_CALLBACK(on_fs_restore_btn), app);

    GtkWidget *b_fs_cls = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(b_fs_cls), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(b_fs_cls, FALSE);
    gtk_widget_set_tooltip_text(b_fs_cls, "Close Gallery");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_fs_cls), "hg-icon-btn");
    g_signal_connect(b_fs_cls, "clicked", G_CALLBACK(on_fs_close_btn), app);

    gtk_box_pack_start(GTK_BOX(fs_bar), vp->lbl_fs_title, TRUE, TRUE, 6);
    gtk_box_pack_end(GTK_BOX(fs_bar), b_fs_cls, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(fs_bar), b_fs_res, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(fs_bar), b_fs_min, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(vp->fs_top_revealer), fs_bar);

    vp->video_stage = gtk_drawing_area_new();
    gtk_widget_set_hexpand(vp->video_stage, TRUE);
    gtk_widget_set_vexpand(vp->video_stage, TRUE);
    gtk_widget_set_app_paintable(vp->video_stage, TRUE);
    gtk_widget_add_events(vp->video_stage, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(vp->video_stage, "draw",               G_CALLBACK(on_stage_draw),  app);
    g_signal_connect(vp->video_stage, "button-press-event", G_CALLBACK(on_stage_press), app);

    GtkWidget *dock = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(dock), "hg-vid-dock");

    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    vp->lbl_cur = gtk_label_new("00:00");
    vp->lbl_tot = gtk_label_new("00:00");
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->lbl_cur), "hg-sub");
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->lbl_tot), "hg-sub");

    vp->seek_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 0.2);
    gtk_scale_set_draw_value(GTK_SCALE(vp->seek_scale), FALSE);
    gtk_widget_set_hexpand(vp->seek_scale, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->seek_scale), "hg-vid-seek");
    g_signal_connect(vp->seek_scale, "change-value", G_CALLBACK(on_vp_seek_change), app);

    gtk_box_pack_start(GTK_BOX(srow), vp->lbl_cur, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(srow), vp->seek_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(srow), vp->lbl_tot, FALSE, FALSE, 0);

    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

    GtkWidget *left_ctl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *b_rew = gtk_button_new_with_label("-10s");
    gtk_widget_set_can_focus(b_rew, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_rew), "hg-pill-btn");
    g_signal_connect(b_rew, "clicked", G_CALLBACK(on_vp_rew_btn), app);

    vp->btn_play = gtk_button_new();
    vp->img_play = gtk_image_new_from_icon_name("media-playback-pause-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(vp->img_play), 20);
    gtk_button_set_image(GTK_BUTTON(vp->btn_play), vp->img_play);
    gtk_widget_set_size_request(vp->btn_play, 40, 40);
    gtk_widget_set_can_focus(vp->btn_play, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->btn_play), "hg-vid-play-btn");
    g_signal_connect(vp->btn_play, "clicked", G_CALLBACK(on_vp_play_btn), app);

    GtkWidget *b_fwd = gtk_button_new_with_label("+10s");
    gtk_widget_set_can_focus(b_fwd, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_fwd), "hg-pill-btn");
    g_signal_connect(b_fwd, "clicked", G_CALLBACK(on_vp_fwd_btn), app);

    gtk_box_pack_start(GTK_BOX(left_ctl), b_rew, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(left_ctl), vp->btn_play, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(left_ctl), b_fwd, FALSE, FALSE, 0);

    GtkWidget *mid_ctl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    vp->btn_audio = gtk_button_new_with_label("Audio");
    gtk_widget_set_can_focus(vp->btn_audio, FALSE);
    gtk_widget_set_tooltip_text(vp->btn_audio, "Switch Audio Track");
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->btn_audio), "hg-pill-btn");
    g_signal_connect(vp->btn_audio, "clicked", G_CALLBACK(on_vp_audio_btn), app);

    vp->btn_sub = gtk_button_new_with_label("CC");
    gtk_widget_set_can_focus(vp->btn_sub, FALSE);
    gtk_widget_set_tooltip_text(vp->btn_sub, "Select or Load Subtitles (.srt)");
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->btn_sub), "hg-pill-btn");
    g_signal_connect(vp->btn_sub, "clicked", G_CALLBACK(on_vp_sub_btn), app);

    vp->btn_speed = gtk_button_new_with_label("1x");
    gtk_widget_set_can_focus(vp->btn_speed, FALSE);
    gtk_widget_set_tooltip_text(vp->btn_speed, "Playback Speed (Hold Space for 2x)");
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->btn_speed), "hg-pill-btn");
    g_signal_connect(vp->btn_speed, "clicked", G_CALLBACK(on_vp_speed_btn), app);

    gtk_box_pack_start(GTK_BOX(mid_ctl), vp->btn_audio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mid_ctl), vp->btn_sub,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mid_ctl), vp->btn_speed, FALSE, FALSE, 0);

    GtkWidget *right_ctl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    vp->btn_mute = gtk_button_new();
    vp->img_mute = gtk_image_new_from_icon_name("audio-volume-high-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_image(GTK_BUTTON(vp->btn_mute), vp->img_mute);
    gtk_button_set_relief(GTK_BUTTON(vp->btn_mute), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(vp->btn_mute, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->btn_mute), "hg-icon-btn");
    g_signal_connect(vp->btn_mute, "clicked", G_CALLBACK(on_vp_mute_btn), app);

    vp->vol_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 2.0);
    gtk_scale_set_draw_value(GTK_SCALE(vp->vol_scale), FALSE);
    gtk_widget_set_size_request(vp->vol_scale, 62, -1);
    gtk_range_set_value(GTK_RANGE(vp->vol_scale), 100.0);
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->vol_scale), "hg-vid-seek");
    g_signal_connect(vp->vol_scale, "change-value", G_CALLBACK(on_vp_vol_change), app);

    vp->btn_fs = gtk_button_new_from_icon_name("view-fullscreen-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(vp->btn_fs), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(vp->btn_fs, FALSE);
    gtk_widget_set_tooltip_text(vp->btn_fs, "Fullscreen Video (F)");
    gtk_style_context_add_class(gtk_widget_get_style_context(vp->btn_fs), "hg-icon-btn");
    g_signal_connect(vp->btn_fs, "clicked", G_CALLBACK(on_vp_fs_btn), app);

    gtk_box_pack_start(GTK_BOX(right_ctl), vp->btn_mute,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right_ctl), vp->vol_scale, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right_ctl),   vp->btn_fs,    FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(crow), left_ctl,  FALSE, FALSE, 0);
    gtk_box_set_center_widget(GTK_BOX(crow), mid_ctl);
    gtk_box_pack_end(GTK_BOX(crow),   right_ctl, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(dock), srow, FALSE, FALSE, 0);
    GtkWidget *crow_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(crow_sc), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(crow_sc), FALSE);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(crow_sc), TRUE);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(crow_sc), 120);
    gtk_container_add(GTK_CONTAINER(crow_sc), crow);
    gtk_box_pack_start(GTK_BOX(dock), crow_sc, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(vp->root_box), vp->fs_top_revealer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vp->root_box), vp->video_stage, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(vp->root_box), dock, FALSE, FALSE, 0);
    return vp->root_box;
}

void hg_video_stop(GalApp *app) {
    VideoPlayer *vp = &app->vp;
    if (vp->fs_poll_tid > 0) { g_source_remove(vp->fs_poll_tid); vp->fs_poll_tid = 0; }
    if (vp->fs_top_revealer) gtk_revealer_set_reveal_child(GTK_REVEALER(vp->fs_top_revealer), FALSE);
    if (vp->is_fs) {
        vp->is_fs = false;
        gtk_window_unfullscreen(GTK_WINDOW(app->win));
        if (app->viewer_hdr)   gtk_widget_show(app->viewer_hdr);
        if (app->filmstrip_sc) gtk_widget_show(app->filmstrip_sc);
    }
    if (vp->poll_tid > 0) { g_source_remove(vp->poll_tid); vp->poll_tid = 0; }
    if (vp->active) mpv_ipc_cmd(vp, "{\"command\":[\"quit\"]}\n", NULL, 0);
    if (vp->mpv_pid > 0) {
        kill(vp->mpv_pid, SIGTERM);
        waitpid(vp->mpv_pid, NULL, 0);
        vp->mpv_pid = 0;
    }
    if (vp->sock_path[0]) { unlink(vp->sock_path); vp->sock_path[0] = '\0'; }
    vp->active = false;
    vp->paused = false;
    vp->boost_2x = false;
    vp->pos = 0.0;
    vp->dur = 0.0;
    vp->track_count = 0;
}

void hg_video_play(GalApp *app, const char *filepath) {
    if (!filepath || !filepath[0]) return;
    VideoPlayer *vp = &app->vp;
    bool keep_fs = vp->is_fs;

    if (vp->poll_tid > 0) { g_source_remove(vp->poll_tid); vp->poll_tid = 0; }
    if (vp->active) mpv_ipc_cmd(vp, "{\"command\":[\"quit\"]}\n", NULL, 0);
    if (vp->mpv_pid > 0) { kill(vp->mpv_pid, SIGTERM); waitpid(vp->mpv_pid, NULL, 0); vp->mpv_pid = 0; }
    if (vp->sock_path[0]) { unlink(vp->sock_path); vp->sock_path[0] = '\0'; }
    vp->active = false;

    snprintf(vp->cur_file, sizeof(vp->cur_file), "%.1023s", filepath);
    const char *sl = strrchr(filepath, '/');
    if (vp->lbl_fs_title) gtk_label_set_text(GTK_LABEL(vp->lbl_fs_title), sl ? (sl + 1) : filepath);

    vp->pos = 0.0;
    vp->dur = 0.0;
    vp->paused = false;
    vp->boost_2x = false;
    vp->speed = 1.0;
    vp->pre_boost_speed = 1.0;
    gtk_button_set_label(GTK_BUTTON(vp->btn_speed), "1x");
    gtk_label_set_text(GTK_LABEL(vp->lbl_cur), "00:00");
    gtk_label_set_text(GTK_LABEL(vp->lbl_tot), "00:00");
    vp->ignore_seek = true;
    gtk_range_set_value(GTK_RANGE(vp->seek_scale), 0.0);
    vp->ignore_seek = false;
    vp_update_play_icon(vp);
    vp_update_mute_icon(vp);

    gtk_widget_show_all(vp->root_box);
    gtk_widget_realize(vp->video_stage);
    while (gtk_events_pending()) gtk_main_iteration_do(FALSE);

    GdkWindow *gw = gtk_widget_get_window(vp->video_stage);
    if (!gw || !GDK_IS_X11_WINDOW(gw)) {
        hg_launch_video_external_fallback(filepath);
        return;
    }

    unsigned long xid = (unsigned long)gdk_x11_window_get_xid(gw);
    snprintf(vp->sock_path, sizeof(vp->sock_path), "/tmp/hg-mpv-%d-%ld.sock", (int)getpid(), (long)time(NULL));
    unlink(vp->sock_path);

    char wid_arg[64], ipc_arg[320], vol_arg[48];
    snprintf(wid_arg, sizeof(wid_arg), "--wid=%lu", xid);
    snprintf(ipc_arg, sizeof(ipc_arg), "--input-ipc-server=%s", vp->sock_path);
    snprintf(vol_arg, sizeof(vol_arg), "--volume=%.0f", vp->volume);

    pid_t pid = fork();
    if (pid == 0) {
        FILE *dn = fopen("/dev/null", "w");
        if (dn) { dup2(fileno(dn), STDOUT_FILENO); dup2(fileno(dn), STDERR_FILENO); fclose(dn); }
        execlp("mpv", "mpv",
               wid_arg,
               ipc_arg,
               vol_arg,
               "--no-osc",
               "--no-osd-bar",
               "--osd-level=0",
               "--keep-open=yes",
               "--no-terminal",
               "--input-default-bindings=no",
               "--input-vo-keyboard=no",
               "--vo=x11,gpu",
               filepath, NULL);
        _exit(127);
    }

    if (pid > 0) {
        vp->mpv_pid = pid;
        vp->active = true;
        vp->poll_tid = g_timeout_add(220, on_vp_poll, app);
        if (keep_fs) {
            vp->is_fs = true;
            if (vp->fs_poll_tid == 0) vp->fs_poll_tid = g_timeout_add(80, on_fs_pointer_poll, app);
        }
    }
}
