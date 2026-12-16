#include "hikmah-store.h"

typedef struct {
    const char *id;
    const char *name;
    const char *cat;
    const char *desc;
} FpCurated;

static const FpCurated g_featured[] = {
    { "org.mozilla.firefox",               "Firefox",              "Internet",         "Fast, private and open-source web browser from Mozilla" },
    { "com.brave.Browser",                 "Brave Browser",        "Internet",         "Privacy-focused Chromium browser with built-in ad blocker" },
    { "com.google.Chrome",                 "Google Chrome",        "Internet",         "Fast, secure web browser from Google (Flathub)" },
    { "org.telegram.desktop",              "Telegram Desktop",     "Internet",         "Fast, synced cloud messaging app for desktop" },
    { "com.discordapp.Discord",            "Discord",              "Internet",         "Voice, video, and text communication for communities" },
    { "org.mozilla.Thunderbird",           "Thunderbird",          "Internet",         "Free open-source email, calendar, and contacts client" },
    { "org.videolan.VLC",                  "VLC Media Player",     "Media & Graphics", "Plays almost any video, audio, disc, or network stream" },
    { "com.obsproject.Studio",             "OBS Studio",           "Media & Graphics", "Free and open-source screen recording and live streaming" },
    { "org.gimp.GIMP",                     "GIMP",                 "Media & Graphics", "Pro-grade open-source image editor and photo manipulation" },
    { "org.kde.krita",                     "Krita",                "Media & Graphics", "Digital painting, illustration, and 2D animation studio" },
    { "org.inkscape.Inkscape",             "Inkscape",             "Media & Graphics", "Vector graphics editor for logos, SVG icons, and UI design" },
    { "org.blender.Blender",               "Blender",              "Media & Graphics", "Free 3D modeling, sculpting, rendering, and VFX suite" },
    { "org.audacityteam.Audacity",         "Audacity",             "Media & Graphics", "Multi-track audio editor and voice recorder" },
    { "org.kde.kdenlive",                  "Kdenlive",             "Media & Graphics", "Non-linear video editor for YouTube and pro projects" },
    { "com.spotify.Client",                "Spotify",              "Media & Graphics", "Stream music and podcasts on desktop" },
    { "org.libreoffice.LibreOffice",       "LibreOffice",          "Productivity",     "Complete office suite: Writer, Calc, Impress & PDF export" },
    { "org.onlyoffice.desktopeditors",     "ONLYOFFICE Editors",   "Productivity",     "Modern MS Office-compatible documents, sheets & slides" },
    { "md.obsidian.Obsidian",              "Obsidian",             "Productivity",     "Private, local-first Markdown knowledge base and notes" },
    { "com.bitwarden.desktop",             "Bitwarden",            "Utilities",        "Open-source password manager and encrypted vault" },
    { "com.visualstudio.code",             "Visual Studio Code",   "Developer",        "Lightweight code editor with Git, debugging & extensions" },
    { "com.vscodium.codium",               "VSCodium",             "Developer",        "Free open-source telemetry-free build of VS Code" },
    { "com.getpostman.Postman",            "Postman",              "Developer",        "API testing and development platform" },
    { "io.github.shiftey.Desktop",         "GitHub Desktop",       "Developer",        "Visual Git client for repositories, branches & commits" },
    { "org.localsend.localsend_app",       "LocalSend",            "Utilities",        "Share files offline over local Wi-Fi (Android/iOS/PC)" },
    { "com.github.tchx84.Flatseal",        "Flatseal",             "Utilities",        "Manage permissions cleanly for all installed Flatpak apps" },
    { "org.qbittorrent.qBittorrent",       "qBittorrent",          "Utilities",        "Clean, lightweight, ad-free BitTorrent client" },
    { "com.anydesk.Anydesk",               "AnyDesk",              "Utilities",        "Fast remote desktop access and IT support tool" },
    { "com.valvesoftware.Steam",           "Steam",                "Games",            "PC gaming store, launcher, and Proton compatibility hub" },
    { "net.lutris.Lutris",                 "Lutris",               "Games",            "Open gaming platform for Linux & Windows games" },
    { "org.prismlauncher.PrismLauncher",   "Prism Launcher",       "Games",            "Custom open-source Minecraft launcher with mod support" }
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

static StoreAppEntry *find_fp_by_id(StoreApp *app, const char *fp_id) {
    for (int i = 0; i < app->fp_cnt; i++) {
        if (strcmp(app->fp_apps[i].flatpak_id, fp_id) == 0) return &app->fp_apps[i];
    }
    return NULL;
}

static StoreAppEntry *add_fp_entry(StoreApp *app, const char *fp_id, const char *name,
                                   const char *cat, const char *desc, const char *ver) {
    if (!fp_id || !fp_id[0]) return NULL;
    StoreAppEntry *ex = find_fp_by_id(app, fp_id);
    if (ex) {
        if (ver && ver[0] && !ex->version[0]) snprintf(ex->version, sizeof(ex->version), "%.31s", ver);
        return ex;
    }
    if (app->fp_cnt >= HSTORE_MAX_FP_APPS) return NULL;
    StoreAppEntry *e = &app->fp_apps[app->fp_cnt++];
    memset(e, 0, sizeof(*e));
    e->is_flatpak = true;
    snprintf(e->flatpak_id, sizeof(e->flatpak_id), "%.127s", fp_id);
    snprintf(e->id,         sizeof(e->id),         "%.63s",  fp_id);
    snprintf(e->name,       sizeof(e->name),       "%.95s",  (name && name[0]) ? name : fp_id);
    snprintf(e->category,   sizeof(e->category),   "%.47s",  (cat && cat[0]) ? cat : "Flathub");
    snprintf(e->desc,       sizeof(e->desc),       "%.319s", (desc && desc[0]) ? desc : "Flathub Linux application");
    snprintf(e->version,    sizeof(e->version),    "%.31s",  (ver && ver[0]) ? ver : "Flathub");
    return e;
}

void hstore_fp_load_featured(StoreApp *app) {
    app->fp_cnt = 0;
    size_t n = sizeof(g_featured) / sizeof(g_featured[0]);
    for (size_t i = 0; i < n; i++) {
        add_fp_entry(app, g_featured[i].id, g_featured[i].name,
                     g_featured[i].cat, g_featured[i].desc, "Flathub");
    }
}

void hstore_fp_refresh_installed(StoreApp *app) {
    for (int i = 0; i < app->fp_cnt; i++) {
        app->fp_apps[i].installed = false;
        app->fp_apps[i].update_avail = false;
        app->fp_apps[i].installed_ver[0] = '\0';
    }
    if (!hstore_flatpak_available()) return;

    FILE *fp = popen("flatpak list --app --columns=application,version,name,description 2>/dev/null", "r");
    if (fp) {
        char line[768];
        while (fgets(line, sizeof(line), fp)) {
            trim_nl(line);
            if (!line[0]) continue;
            char *t1 = strchr(line, '\t');
            if (!t1) continue;
            *t1++ = '\0';
            char *t2 = strchr(t1, '\t');
            char *ver = t1, *name = line, *desc = "";
            if (t2) {
                *t2++ = '\0';
                name = t2;
                char *t3 = strchr(t2, '\t');
                if (t3) { *t3++ = '\0'; desc = t3; }
            }
            StoreAppEntry *e = find_fp_by_id(app, line);
            if (!e) e = add_fp_entry(app, line, name, "Installed", desc, ver[0] ? ver : "Flatpak");
            if (e) {
                e->installed = true;
                snprintf(e->installed_ver, sizeof(e->installed_ver), "%.31s", ver[0] ? ver : "installed");
                if (ver[0] && (strcmp(e->version, "Flathub") == 0 || !e->version[0]))
                    snprintf(e->version, sizeof(e->version), "%.31s", ver);
            }
        }
        pclose(fp);
    }

    FILE *up = popen("flatpak remote-ls --updates --app --columns=application,version 2>/dev/null", "r");
    if (up) {
        char line[256];
        while (fgets(line, sizeof(line), up)) {
            trim_nl(line);
            if (!line[0]) continue;
            char *tab = strchr(line, '\t');
            char *nver = "";
            if (tab) { *tab++ = '\0'; nver = tab; }
            StoreAppEntry *e = find_fp_by_id(app, line);
            if (e && e->installed) {
                e->update_avail = true;
                if (nver[0]) snprintf(e->version, sizeof(e->version), "%.31s", nver);
            }
        }
        pclose(up);
    }
}

void hstore_fp_search(StoreApp *app, const char *query) {
    if (!hstore_flatpak_available() || !query || strlen(query) < 2) return;
    gchar *q = g_shell_quote(query);
    gchar *cmd = g_strdup_printf(
        "flatpak search --columns=application,name,description,version %s 2>/dev/null | head -n 45", q);
    g_free(q);

    FILE *fp = popen(cmd, "r");
    g_free(cmd);
    if (!fp) return;

    char line[768];
    while (fgets(line, sizeof(line), fp)) {
        trim_nl(line);
        if (!line[0] || strstr(line, "No matches found")) continue;
        char *t1 = strchr(line, '\t');
        if (!t1) continue;
        *t1++ = '\0';
        char *name = t1, *desc = "", *ver = "Flathub";
        char *t2 = strchr(t1, '\t');
        if (t2) {
            *t2++ = '\0';
            desc = t2;
            char *t3 = strchr(t2, '\t');
            if (t3) { *t3++ = '\0'; if (*t3) ver = t3; }
        }
        if (!strchr(line, '.')) continue;
        add_fp_entry(app, line, name, "Flathub", desc, ver);
    }
    pclose(fp);
    hstore_fp_refresh_installed(app);
}

bool hstore_fp_install_or_update(const StoreAppEntry *e, bool is_update, char *err_buf, size_t err_n) {
    if (!e || !e->flatpak_id[0]) return false;
    gchar *qid = g_shell_quote(e->flatpak_id);
    gchar *cmd = is_update
        ? g_strdup_printf("flatpak update -y --noninteractive %s 2>&1", qid)
        : g_strdup_printf("flatpak install -y --noninteractive flathub %s 2>&1", qid);
    g_free(qid);

    FILE *fp = popen(cmd, "r");
    g_free(cmd);
    if (!fp) { snprintf(err_buf, err_n, "Failed to start flatpak process"); return false; }

    char last[256] = "", line[256];
    while (fgets(line, sizeof(line), fp)) {
        trim_nl(line);
        if (line[0]) snprintf(last, sizeof(last), "%.255s", line);
    }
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

    FILE *fp = popen(cmd, "r");
    g_free(cmd);
    if (!fp) { snprintf(err_buf, err_n, "Failed to start flatpak uninstall"); return false; }

    char last[256] = "", line[256];
    while (fgets(line, sizeof(line), fp)) {
        trim_nl(line);
        if (line[0]) snprintf(last, sizeof(last), "%.255s", line);
    }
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

bool hstore_fp_fetch_info(const char *app_id, char *ver_out, size_t vn,
                          char *dl_out, size_t dn, char *lic_out, size_t ln,
                          char *rt_out, size_t rn) {
    if (!hstore_flatpak_available() || !app_id || !app_id[0]) return false;
    gchar *q = g_shell_quote(app_id);
    gchar *cmd = g_strdup_printf("flatpak remote-info flathub %s 2>/dev/null", q);
    g_free(q);
    FILE *fp = popen(cmd, "r");
    g_free(cmd);
    if (!fp) return false;

    char line[320];
    bool any = false;
    while (fgets(line, sizeof(line), fp)) {
        trim_nl(line);
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, "Version:", 8) == 0 && ver_out) {
            p += 8; while (*p == ' ') p++;
            snprintf(ver_out, vn, "%s", p); any = true;
        } else if (strncmp(p, "Download:", 9) == 0 && dl_out) {
            p += 9; while (*p == ' ') p++;
            snprintf(dl_out, dn, "%s", p); any = true;
        } else if (strncmp(p, "License:", 8) == 0 && lic_out) {
            p += 8; while (*p == ' ') p++;
            snprintf(lic_out, ln, "%s", p); any = true;
        } else if (strncmp(p, "Runtime:", 8) == 0 && rt_out) {
            p += 8; while (*p == ' ') p++;
            snprintf(rt_out, rn, "%s", p); any = true;
        }
    }
    pclose(fp);
    return any;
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
                if (pb) {
                    GtkWidget *img = gtk_image_new_from_pixbuf(pb);
                    g_object_unref(pb);
                    return img;
                }
            }
            snprintf(path, sizeof(path), "%s/%s.svg", dirs[i], e->flatpak_id);
            if (access(path, R_OK) == 0) {
                GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, px, px, TRUE, NULL);
                if (pb) {
                    GtkWidget *img = gtk_image_new_from_pixbuf(pb);
                    g_object_unref(pb);
                    return img;
                }
            }
        }
    }
    return hstore_make_app_badge_icon(app, e ? e->id : "", e ? e->category : "Utilities");
}
