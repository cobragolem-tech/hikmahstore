#include "hikmah-store.h"

typedef struct { const char *id, *name, *cat, *desc; } FpCurated;

static const FpCurated g_recommended[] = {
    { "org.mozilla.firefox",             "Firefox",            "Internet",         "Fast, private open-source web browser from Mozilla" },
    { "com.brave.Browser",               "Brave Browser",      "Internet",         "Privacy-focused browser with built-in ad & tracker blocker" },
    { "org.telegram.desktop",            "Telegram Desktop",   "Internet",         "Fast, cloud-synced messaging for desktop" },
    { "org.videolan.VLC",                "VLC Media Player",   "Media & Graphics", "Plays almost any video, audio, or network stream" },
    { "com.obsproject.Studio",           "OBS Studio",         "Media & Graphics", "Free screen recording and live streaming studio" },
    { "org.gimp.GIMP",                   "GIMP",               "Media & Graphics", "Pro-grade open-source image editor" },
    { "org.kde.krita",                   "Krita",              "Media & Graphics", "Digital painting, illustration & 2D animation" },
    { "org.inkscape.Inkscape",           "Inkscape",           "Media & Graphics", "Vector graphics editor for logos, icons & UI" },
    { "org.libreoffice.LibreOffice",     "LibreOffice",        "Productivity",     "Complete office suite: Writer, Calc, Impress & PDF" },
    { "md.obsidian.Obsidian",            "Obsidian",           "Productivity",     "Private local-first Markdown notes & knowledge base" },
    { "com.visualstudio.code",           "Visual Studio Code", "Developer",        "Code editor with Git, debugging & extensions" },
    { "org.localsend.localsend_app",     "LocalSend",          "Utilities",        "Share files offline over Wi-Fi (Android / iOS / PC)" },
    { "com.bitwarden.desktop",           "Bitwarden",          "Utilities",        "Open-source password manager & encrypted vault" },
    { "com.github.tchx84.Flatseal",      "Flatseal",           "Utilities",        "Manage permissions cleanly for all Flatpak apps" },
    { "com.valvesoftware.Steam",         "Steam",              "Games",            "PC gaming store, launcher & Proton hub" }
};

bool hstore_flatpak_available(void) {
    return (access("/usr/bin/flatpak", X_OK) == 0 || access("/bin/flatpak", X_OK) == 0);
}

static void trim_nl(char *s) {
    if (!s) return;
    size_t l = strlen(s);
    while (l > 0 && (s[l - 1] == '\n' || s[l - 1] == '\r' || s[l - 1] == ' ' || s[l - 1] == '\t'))
        s[--l] = '\0';
}

void hstore_fp_build_index(StoreApp *app) {
    app->fp_index_total = 0;
    if (access("/usr/local/bin/hikmah-flathub-api", X_OK) != 0) return;
    FILE *fp = popen("/usr/local/bin/hikmah-flathub-api index 2>/dev/null", "r");
    if (!fp) return;
    char ln[128];
    if (fgets(ln, sizeof(ln), fp) && strncmp(ln, "COUNT\t", 6) == 0)
        app->fp_index_total = atoi(ln + 6);
    pclose(fp);
}

void hstore_fp_load_featured(StoreApp *app) {
    app->fp_feat_cnt = 0;
    size_t n = sizeof(g_recommended) / sizeof(g_recommended[0]);
    for (size_t i = 0; i < n && app->fp_feat_cnt < 64; i++) {
        StoreAppEntry *e = &app->fp_featured[app->fp_feat_cnt++];
        memset(e, 0, sizeof(*e));
        e->is_flatpak = true;
        snprintf(e->flatpak_id, sizeof(e->flatpak_id), "%s", g_recommended[i].id);
        snprintf(e->id,         sizeof(e->id),         "%.63s", g_recommended[i].id);
        snprintf(e->name,       sizeof(e->name),       "%s", g_recommended[i].name);
        snprintf(e->category,   sizeof(e->category),   "%s", g_recommended[i].cat);
        snprintf(e->desc,       sizeof(e->desc),       "%s", g_recommended[i].desc);
        snprintf(e->version,    sizeof(e->version),    "Flathub");
    }
    hstore_fp_sync_flags_on_list(app, app->fp_featured, app->fp_feat_cnt);
}

static StoreAppEntry *find_inst_fp(StoreApp *app, const char *fp_id) {
    for (int i = 0; i < app->fp_inst_cnt; i++)
        if (strcmp(app->fp_installed[i].flatpak_id, fp_id) == 0) return &app->fp_installed[i];
    return NULL;
}

void hstore_fp_sync_flags_on_list(StoreApp *app, StoreAppEntry *arr, int cnt) {
    for (int i = 0; i < cnt; i++) {
        StoreAppEntry *in = find_inst_fp(app, arr[i].flatpak_id);
        if (in) {
            arr[i].installed = true;
            arr[i].update_avail = in->update_avail;
            snprintf(arr[i].installed_ver, sizeof(arr[i].installed_ver), "%.31s", in->installed_ver);
            if (in->version[0] && strcmp(in->version, "Flathub") != 0)
                snprintf(arr[i].version, sizeof(arr[i].version), "%.31s", in->version);
        } else {
            arr[i].installed = false;
            arr[i].update_avail = false;
            arr[i].installed_ver[0] = '\0';
        }
    }
}

void hstore_fp_refresh_installed(StoreApp *app) {
    app->fp_inst_cnt = 0;
    if (!hstore_flatpak_available()) return;

    FILE *fp = popen("flatpak list --app --columns=application,version,name,description 2>/dev/null", "r");
    if (fp) {
        char line[768];
        while (fgets(line, sizeof(line), fp) && app->fp_inst_cnt < 256) {
            trim_nl(line);
            if (!line[0]) continue;
            char *t1 = strchr(line, '\t'); if (!t1) continue; *t1++ = '\0';
            char *t2 = strchr(t1, '\t');
            char *ver = t1, *name = line, *desc = "";
            if (t2) {
                *t2++ = '\0'; name = t2;
                char *t3 = strchr(t2, '\t');
                if (t3) { *t3++ = '\0'; desc = t3; }
            }
            StoreAppEntry *e = &app->fp_installed[app->fp_inst_cnt++];
            memset(e, 0, sizeof(*e));
            e->is_flatpak = true; e->installed = true;
            snprintf(e->flatpak_id,    sizeof(e->flatpak_id),    "%.127s", line);
            snprintf(e->id,            sizeof(e->id),            "%.63s",  line);
            snprintf(e->name,          sizeof(e->name),          "%.95s",  name[0] ? name : line);
            snprintf(e->category,      sizeof(e->category),      "Flatpak");
            snprintf(e->desc,          sizeof(e->desc),          "%.319s", desc[0] ? desc : "Installed Flatpak application");
            snprintf(e->installed_ver, sizeof(e->installed_ver), "%.31s",  ver[0] ? ver : "installed");
            snprintf(e->version,       sizeof(e->version),       "%.31s",  ver[0] ? ver : "Flatpak");
        }
        pclose(fp);
    }

    FILE *up = popen("flatpak remote-ls --updates --app --columns=application,version 2>/dev/null", "r");
    if (up) {
        char line[256];
        while (fgets(line, sizeof(line), up)) {
            trim_nl(line);
            if (!line[0]) continue;
            char *tab = strchr(line, '\t'); char *nver = "";
            if (tab) { *tab++ = '\0'; nver = tab; }
            StoreAppEntry *e = find_inst_fp(app, line);
            if (e) { e->update_avail = true; if (nver[0]) snprintf(e->version, sizeof(e->version), "%.31s", nver); }
        }
        pclose(up);
    }

    hstore_fp_sync_flags_on_list(app, app->fp_featured, app->fp_feat_cnt);
    hstore_fp_sync_flags_on_list(app, app->fp_view,     app->fp_view_cnt);
}

static void parse_api_rows_into_view(StoreApp *app, FILE *fp) {
    app->fp_view_cnt = 0;
    app->fp_view_total = 0;
    if (!fp) return;
    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        trim_nl(line);
        if (!line[0]) continue;
        if (strncmp(line, "TOTAL\t", 6) == 0) { app->fp_view_total = atoi(line + 6); continue; }
        if (app->fp_view_cnt >= HSTORE_MAX_FP_APPS) continue;
        char *p1 = strchr(line, '\t'); if (!p1) continue; *p1++ = '\0';
        char *p2 = strchr(p1,   '\t'); if (!p2) continue; *p2++ = '\0';
        char *p3 = strchr(p2,   '\t'); if (!p3) continue; *p3++ = '\0';
        char *p4 = strchr(p3,   '\t');
        char *ver = "Flathub";
        if (p4) { *p4++ = '\0'; if (*p4) ver = p4; }
        StoreAppEntry *e = &app->fp_view[app->fp_view_cnt++];
        memset(e, 0, sizeof(*e));
        e->is_flatpak = true;
        snprintf(e->flatpak_id, sizeof(e->flatpak_id), "%.127s", line);
        snprintf(e->id,         sizeof(e->id),         "%.63s",  line);
        snprintf(e->name,       sizeof(e->name),       "%.95s",  p1);
        snprintf(e->category,   sizeof(e->category),   "%.47s",  p2);
        snprintf(e->desc,       sizeof(e->desc),       "%.319s", p3);
        snprintf(e->version,    sizeof(e->version),    "%.31s",  ver);
    }
    hstore_fp_sync_flags_on_list(app, app->fp_view, app->fp_view_cnt);
}

void hstore_fp_load_category(StoreApp *app, const char *cat, int limit) {
    if (limit < 12) limit = 36;
    if (limit > HSTORE_MAX_FP_APPS) limit = HSTORE_MAX_FP_APPS;
    gchar *qc = g_shell_quote(cat ? cat : "All");
    gchar *cmd = g_strdup_printf("/usr/local/bin/hikmah-flathub-api category %s 0 %d 2>/dev/null", qc, limit);
    g_free(qc);
    FILE *fp = popen(cmd, "r");
    g_free(cmd);
    parse_api_rows_into_view(app, fp);
    if (fp) pclose(fp);
}

void hstore_fp_search(StoreApp *app, const char *query) {
    app->fp_view_cnt = 0; app->fp_view_total = 0;
    if (!query || !query[0]) return;
    gchar *q = g_shell_quote(query);
    if (access("/usr/local/bin/hikmah-flathub-api", X_OK) == 0) {
        gchar *cmd = g_strdup_printf("/usr/local/bin/hikmah-flathub-api search %s 60 2>/dev/null", q);
        FILE *fp = popen(cmd, "r"); g_free(cmd);
        parse_api_rows_into_view(app, fp);
        if (fp) pclose(fp);
    }
    if (app->fp_view_cnt == 0 && hstore_flatpak_available()) {
        gchar *cmd = g_strdup_printf(
            "flatpak search --columns=application,name,description,version %s 2>/dev/null | head -n 45", q);
        FILE *fp = popen(cmd, "r"); g_free(cmd);
        if (fp) {
            char line[768];
            while (fgets(line, sizeof(line), fp) && app->fp_view_cnt < HSTORE_MAX_FP_APPS) {
                trim_nl(line);
                if (!line[0] || strstr(line, "No matches found")) continue;
                char *t1 = strchr(line, '\t'); if (!t1) continue; *t1++ = '\0';
                char *name = t1, *desc = "", *ver = "Flathub";
                char *t2 = strchr(t1, '\t');
                if (t2) {
                    *t2++ = '\0'; desc = t2;
                    char *t3 = strchr(t2, '\t');
                    if (t3) { *t3++ = '\0'; if (*t3) ver = t3; }
                }
                if (!strchr(line, '.')) continue;
                StoreAppEntry *e = &app->fp_view[app->fp_view_cnt++];
                memset(e, 0, sizeof(*e));
                e->is_flatpak = true;
                snprintf(e->flatpak_id, sizeof(e->flatpak_id), "%.127s", line);
                snprintf(e->id,         sizeof(e->id),         "%.63s",  line);
                snprintf(e->name,       sizeof(e->name),       "%.95s",  name);
                snprintf(e->category,   sizeof(e->category),   "App");
                snprintf(e->desc,       sizeof(e->desc),       "%.319s", desc);
                snprintf(e->version,    sizeof(e->version),    "%.31s",  ver);
            }
            pclose(fp);
            app->fp_view_total = app->fp_view_cnt;
            hstore_fp_sync_flags_on_list(app, app->fp_view, app->fp_view_cnt);
        }
    }
    g_free(q);
}

bool hstore_fp_install_or_update(const StoreAppEntry *e, bool is_update, char *err_buf, size_t err_n) {
    if (!e || !e->flatpak_id[0]) return false;
    gchar *qid = g_shell_quote(e->flatpak_id);
    gchar *cmd = is_update
        ? g_strdup_printf("flatpak update -y --noninteractive %s 2>&1", qid)
        : g_strdup_printf("flatpak install -y --noninteractive flathub %s 2>&1", qid);
    g_free(qid);
    FILE *fp = popen(cmd, "r"); g_free(cmd);
    if (!fp) { snprintf(err_buf, err_n, "Failed to start flatpak"); return false; }
    char last[256] = "", line[256];
    while (fgets(line, sizeof(line), fp)) { trim_nl(line); if (line[0]) snprintf(last, sizeof(last), "%.255s", line); }
    int st = pclose(fp);
    bool ok = (WIFEXITED(st) && WEXITSTATUS(st) == 0);
    if (!ok) snprintf(err_buf, err_n, "%s", last[0] ? last : "Flatpak install/update failed");
    return ok;
}

bool hstore_fp_remove(const StoreAppEntry *e, char *err_buf, size_t err_n) {
    if (!e || !e->flatpak_id[0]) return false;
    gchar *qid = g_shell_quote(e->flatpak_id);
    gchar *cmd = g_strdup_printf("flatpak uninstall -y --noninteractive %s 2>&1", qid);
    g_free(qid);
    FILE *fp = popen(cmd, "r"); g_free(cmd);
    if (!fp) { snprintf(err_buf, err_n, "Failed to start flatpak uninstall"); return false; }
    char last[256] = "", line[256];
    while (fgets(line, sizeof(line), fp)) { trim_nl(line); if (line[0]) snprintf(last, sizeof(last), "%.255s", line); }
    int st = pclose(fp);
    bool ok = (WIFEXITED(st) && WEXITSTATUS(st) == 0);
    if (!ok) snprintf(err_buf, err_n, "%s", last[0] ? last : "Flatpak uninstall failed");
    return ok;
}

void hstore_fp_launch(const StoreAppEntry *e) {
    if (!e || !e->flatpak_id[0]) return;
    gchar *argv[] = { (gchar *)"flatpak", (gchar *)"run", (gchar *)e->flatpak_id, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

void hstore_fp_fetch_full_detail(const char *app_id, StoreDetailData *out) {
    memset(out, 0, sizeof(*out));
    if (!app_id || !app_id[0]) return;
    snprintf(out->app_id, sizeof(out->app_id), "%.127s", app_id);
    gchar *q = g_shell_quote(app_id);

    if (hstore_flatpak_available()) {
        gchar *cmd = g_strdup_printf("flatpak remote-info flathub %s 2>/dev/null", q);
        FILE *fp = popen(cmd, "r"); g_free(cmd);
        if (fp) {
            char ln[320];
            while (fgets(ln, sizeof(ln), fp)) {
                trim_nl(ln);
                char *p = ln; while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "Version:", 8) == 0)       { p += 8; while (*p == ' ') p++; snprintf(out->version, sizeof(out->version), "%.63s", p); }
                else if (strncmp(p, "Download:", 9) == 0) { p += 9; while (*p == ' ') p++; snprintf(out->download_size, sizeof(out->download_size), "%.63s", p); }
                else if (strncmp(p, "License:", 8) == 0)  { p += 8; while (*p == ' ') p++; snprintf(out->license, sizeof(out->license), "%.95s", p); }
                else if (strncmp(p, "Runtime:", 8) == 0)  { p += 8; while (*p == ' ') p++; snprintf(out->runtime, sizeof(out->runtime), "%.127s", p); }
            }
            pclose(fp);
        }
    }

    if (access("/usr/local/bin/hikmah-flathub-api", X_OK) == 0) {
        gchar *cmd = g_strdup_printf("/usr/local/bin/hikmah-flathub-api detail %s 2>/dev/null", q);
        FILE *fp = popen(cmd, "r"); g_free(cmd);
        if (fp) {
            char ln[1500];
            while (fgets(ln, sizeof(ln), fp)) {
                trim_nl(ln);
                if (strncmp(ln, "DESC\t", 5) == 0)      snprintf(out->full_desc, sizeof(out->full_desc), "%.1279s", ln + 5);
                else if (strncmp(ln, "VER\t", 4) == 0 && !out->version[0]) snprintf(out->version, sizeof(out->version), "%.63s", ln + 4);
                else if (strncmp(ln, "LIC\t", 4) == 0 && !out->license[0]) snprintf(out->license, sizeof(out->license), "%.95s", ln + 4);
                else if (strncmp(ln, "RATING\t", 7) == 0) sscanf(ln + 7, "%lf\t%d", &out->avg_stars, &out->total_ratings);
                else if (strncmp(ln, "SHOT\t", 5) == 0 && out->shot_cnt < HSTORE_MAX_SHOTS)
                    snprintf(out->shot_paths[out->shot_cnt++], 320, "%.319s", ln + 5);
                else if (strncmp(ln, "REV\t", 4) == 0 && out->rev_cnt < HSTORE_MAX_REVIEWS) {
                    char *s1 = ln + 4;
                    char *s2 = strchr(s1, '\t'); if (!s2) continue; *s2++ = '\0';
                    char *s3 = strchr(s2, '\t'); if (!s3) continue; *s3++ = '\0';
                    char *s4 = strchr(s3, '\t');
                    StoreReview *rv = &out->reviews[out->rev_cnt++];
                    rv->stars = atoi(s1);
                    snprintf(rv->user, sizeof(rv->user), "%.63s", s2);
                    if (s4) { *s4++ = '\0'; snprintf(rv->summary, sizeof(rv->summary), "%.127s", s3); snprintf(rv->body, sizeof(rv->body), "%.339s", s4); }
                    else    { snprintf(rv->summary, sizeof(rv->summary), "%.127s", s3); rv->body[0] = '\0'; }
                }
            }
            pclose(fp);
        }
    }
    g_free(q);
    out->loaded = true;
}

GtkWidget *hstore_make_fp_icon(const StoreApp *app, const StoreAppEntry *e, int px) {
    if (e && e->flatpak_id[0]) {
        const char *dirs[] = {
            "/var/lib/flatpak/appstream/flathub/x86_64/active/icons/128x128",
            "/var/lib/flatpak/appstream/flathub/x86_64/active/icons/64x64",
            "/var/lib/flatpak/exports/share/icons/hicolor/128x128/apps",
            "/var/lib/flatpak/exports/share/icons/hicolor/scalable/apps"
        };
        char path[512];
        for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
            snprintf(path, sizeof(path), "%s/%s.png", dirs[i], e->flatpak_id);
            if (access(path, R_OK) == 0) {
                GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, px, px, TRUE, NULL);
                if (pb) { GtkWidget *img = gtk_image_new_from_pixbuf(pb); g_object_unref(pb); return img; }
            }
            snprintf(path, sizeof(path), "%s/%s.svg", dirs[i], e->flatpak_id);
            if (access(path, R_OK) == 0) {
                GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, px, px, TRUE, NULL);
                if (pb) { GtkWidget *img = gtk_image_new_from_pixbuf(pb); g_object_unref(pb); return img; }
            }
        }
    }
    return hstore_make_app_badge_icon(app, e ? e->id : "", e ? e->category : "Utilities");
}


static int fp_extract_pct(const char *s) {
    int last = -1;
    for (const char *p = s; *p; p++) {
        if (*p == '%' && p > s && isdigit((unsigned char)p[-1])) {
            const char *q = p - 1;
            while (q > s && isdigit((unsigned char)q[-1])) q--;
            int v = 0;
            while (q < p) { v = v * 10 + (*q - '0'); q++; }
            if (v >= 0 && v <= 100) last = v;
        }
    }
    return last;
}

static void fp_extract_stage(const char *s, char *out, size_t n) {
    out[0] = '\0';
    for (const char *p = s; *p; p++) {
        if (*p == '/' && p > s && isdigit((unsigned char)p[-1]) && isdigit((unsigned char)p[1])) {
            const char *a = p - 1;
            while (a > s && isdigit((unsigned char)a[-1])) a--;
            const char *b = p + 1;
            while (isdigit((unsigned char)*b)) b++;
            size_t len = (size_t)(b - a);
            if (len > 0 && len < 16) {
                snprintf(out, n, "step %.*s", (int)len, a);
                return;
            }
        }
    }
    if (strstr(s, "Download")) snprintf(out, n, "Downloading");
    else if (strstr(s, "Install")) snprintf(out, n, "Installing");
    else if (strstr(s, "Updat")) snprintf(out, n, "Updating");
}

bool hstore_fp_install_or_update_prog(const StoreAppEntry *e, bool is_update,
                                      StoreProgCb cb, void *ud, char *err_buf, size_t err_n) {
    if (!e || !e->flatpak_id[0]) return false;
    gchar *qid = g_shell_quote(e->flatpak_id);
    gchar *inner = is_update
        ? g_strdup_printf("flatpak update -y %s", qid)
        : g_strdup_printf("flatpak install -y flathub %s", qid);
    g_free(qid);

    gchar *cmd = NULL;
    if (access("/usr/bin/script", X_OK) == 0) {
        gchar *qi = g_shell_quote(inner);
        cmd = g_strdup_printf("script -qefc %s /dev/null < /dev/null 2>&1", qi);
        g_free(qi);
    } else {
        cmd = g_strdup_printf("%s --noninteractive < /dev/null 2>&1", inner);
    }
    g_free(inner);

    FILE *fp = popen(cmd, "r");
    g_free(cmd);
    if (!fp) { snprintf(err_buf, err_n, "Failed to start flatpak"); return false; }

    char chunk[512], last_err[256] = "";
    size_t pos = 0;
    int ch;
    while ((ch = fgetc(fp)) != EOF) {
        if (ch == '\r' || ch == '\n') {
            chunk[pos] = '\0';
            if (pos > 0) {
                int pct = fp_extract_pct(chunk);
                if (pct >= 0 && cb) {
                    char stg[64];
                    fp_extract_stage(chunk, stg, sizeof(stg));
                    cb(pct, stg, ud);
                } else if (strstr(chunk, "error:") || strstr(chunk, "Error") || strstr(chunk, "Failed")) {
                    snprintf(last_err, sizeof(last_err), "%.255s", chunk);
                }
            }
            pos = 0;
        } else if (pos + 1 < sizeof(chunk)) {
            chunk[pos++] = (char)ch;
        }
    }
    int st = pclose(fp);
    bool ok = (WIFEXITED(st) && WEXITSTATUS(st) == 0);
    if (ok && cb) cb(100, "Complete", ud);
    if (!ok) snprintf(err_buf, err_n, "%s", last_err[0] ? last_err : "Flatpak install/update failed");
    return ok;
}
