#include "hikmah-store.h"

static void parse_hex_rgb(const char *hex, double *r, double *g, double *b) {
    *r = 0.0; *g = 0.47; *b = 0.84;
    if (!hex || hex[0] != '#') return;
    unsigned int rv = 0, gv = 0, bv = 0;
    if (strlen(hex) == 7 && sscanf(hex + 1, "%02x%02x%02x", &rv, &gv, &bv) == 3) {
        *r = rv / 255.0; *g = gv / 255.0; *b = bv / 255.0;
    }
}

void hstore_load_theme(StoreApp *app) {
    app->sys_dark = true;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", HSTORE_DEFAULT_ACCENT);
    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char ln[256];
        while (fgets(ln, sizeof(ln), f)) {
            ln[strcspn(ln, "\r\n")] = '\0';
            if (strncmp(ln, "THEME=", 6) == 0)
                app->sys_dark = (strcasecmp(ln + 6, "light") != 0);
            else if (strncmp(ln, "ACCENT_COLOR=", 13) == 0 && ln[13] == '#' && strlen(ln + 13) >= 7)
                snprintf(app->accent_hex, sizeof(app->accent_hex), "%.15s", ln + 13);
        }
        fclose(f);
    }
    parse_hex_rgb(app->accent_hex, &app->acc_r, &app->acc_g, &app->acc_b);
    double lum = 0.299 * app->acc_r + 0.587 * app->acc_g + 0.114 * app->acc_b;
    app->accent_is_light = (lum > 0.58);
}

static void add_prot(StoreApp *app, const char *pkg) {
    if (!pkg || !pkg[0] || app->prot_cnt >= HSTORE_MAX_PROT) return;
    for (int i = 0; i < app->prot_cnt; i++) {
        if (strcmp(app->prot_pkgs[i], pkg) == 0) return;
    }
    snprintf(app->prot_pkgs[app->prot_cnt++], 64, "%.63s", pkg);
}

void hstore_load_protected_list(StoreApp *app) {
    app->prot_cnt = 0;
    static const char *defaults[] = {
        "hikmah-core-assets", "hikmah-taskbar", "hikmah-startmenu",
        "hikmah-controlcenter", "hikmah-settings", "hikmah-clipboard",
        "hikmah-store", "markaz"
    };
    for (size_t i = 0; i < sizeof(defaults) / sizeof(defaults[0]); i++) add_prot(app, defaults[i]);

    FILE *f = fopen("/usr/share/hikmah/core/protected-packages.list", "r");
    if (!f) return;
    char ln[128];
    while (fgets(ln, sizeof(ln), f)) {
        ln[strcspn(ln, "\r\n")] = '\0';
        char *p = ln;
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || *p == '#') continue;
        char *e = p + strlen(p);
        while (e > p && isspace((unsigned char)e[-1])) *--e = '\0';
        add_prot(app, p);
    }
    fclose(f);
}

bool hstore_is_protected(const StoreApp *app, const char *pkg_id) {
    if (!pkg_id || !pkg_id[0]) return false;
    for (int i = 0; i < app->prot_cnt; i++) {
        if (strcmp(app->prot_pkgs[i], pkg_id) == 0) return true;
    }
    return false;
}

int hstore_ver_cmp(const char *v1, const char *v2) {
    if (!v1) v1 = "";
    if (!v2) v2 = "";
    while (*v1 || *v2) {
        while (*v1 && !isdigit((unsigned char)*v1)) v1++;
        while (*v2 && !isdigit((unsigned char)*v2)) v2++;
        long n1 = strtol(v1, (char **)&v1, 10);
        long n2 = strtol(v2, (char **)&v2, 10);
        if (n1 != n2) return (n1 < n2) ? -1 : 1;
    }
    return 0;
}

void hstore_refresh_installed_state(StoreApp *app) {
    for (int i = 0; i < app->app_cnt; i++) {
        app->apps[i].installed = false;
        app->apps[i].update_avail = false;
        app->apps[i].installed_ver[0] = '\0';
        app->apps[i].is_protected = hstore_is_protected(app, app->apps[i].id);
    }

    FILE *fp = popen("dpkg-query -W -f='${Package}\\t${Status}\\t${Version}\\t${Essential}\\t${Protected}\\n' 2>/dev/null", "r");
    if (!fp) return;

    char ln[512];
    while (fgets(ln, sizeof(ln), fp)) {
        ln[strcspn(ln, "\r\n")] = '\0';
        char *pkg = ln;
        char *t1 = strchr(pkg, '\t'); if (!t1) continue; *t1++ = '\0';
        char *t2 = strchr(t1,  '\t'); if (!t2) continue; *t2++ = '\0';
        char *t3 = strchr(t2,  '\t'); if (!t3) continue; *t3++ = '\0';
        char *t4 = strchr(t3,  '\t'); if (!t4) continue; *t4++ = '\0';

        if (!strstr(t1, "install ok installed")) continue;

        for (int i = 0; i < app->app_cnt; i++) {
            if (strcmp(app->apps[i].id, pkg) == 0) {
                app->apps[i].installed = true;
                snprintf(app->apps[i].installed_ver, sizeof(app->apps[i].installed_ver), "%.31s", t2);
                if (strcasecmp(t3, "yes") == 0 || strcasecmp(t4, "yes") == 0)
                    app->apps[i].is_protected = true;
                if (hstore_ver_cmp(t2, app->apps[i].version) < 0)
                    app->apps[i].update_avail = true;
                break;
            }
        }
    }
    pclose(fp);
}

/* ==================== FLEXIBLE PURE-C JSON CATALOG PARSER ==================== */
static bool json_extract_val(const char *obj, size_t len, const char *key, char *out, size_t out_n) {
    char pat[80];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    size_t plen = strlen(pat);

    const char *p = obj;
    const char *end = obj + len;
    while (p + plen < end) {
        const char *hit = strstr(p, pat);
        if (!hit || hit >= end) return false;
        const char *q = hit + plen;
        while (q < end && isspace((unsigned char)*q)) q++;
        if (q >= end || *q != ':') { p = hit + 1; continue; }
        q++;
        while (q < end && isspace((unsigned char)*q)) q++;
        if (q >= end) return false;

        size_t j = 0;
        if (*q == '"') {
            q++;
            while (q < end && *q != '"' && j + 1 < out_n) {
                if (*q == '\\' && q + 1 < end) {
                    q++;
                    if (*q == 'n') out[j++] = ' ';
                    else out[j++] = *q;
                } else {
                    out[j++] = *q;
                }
                q++;
            }
            out[j] = '\0';
            return true;
        } else {
            while (q < end && *q != ',' && *q != '}' && *q != ']' && !isspace((unsigned char)*q) && j + 1 < out_n) {
                out[j++] = *q++;
            }
            out[j] = '\0';
            return (j > 0 && strcmp(out, "null") != 0);
        }
    }
    return false;
}

static bool extract_prev_key(const char *buf, const char *brace_pos, char *out, size_t out_n) {
    const char *p = brace_pos - 1;
    while (p > buf && isspace((unsigned char)*p)) p--;
    if (p <= buf || *p != ':') return false;
    p--;
    while (p > buf && isspace((unsigned char)*p)) p--;
    if (p <= buf || *p != '"') return false;
    const char *q2 = p;
    p--;
    while (p > buf && *p != '"') p--;
    if (*p != '"') return false;
    size_t n = (size_t)(q2 - (p + 1));
    if (n == 0 || n >= out_n) return false;
    memcpy(out, p + 1, n);
    out[n] = '\0';
    return true;
}

static void format_size_str(const char *raw, char *out, size_t n) {
    if (!raw || !raw[0]) { snprintf(out, n, ""); return; }
    if (strcasestr(raw, "KB") || strcasestr(raw, "MB") || strcasestr(raw, "B")) {
        snprintf(out, n, "%s", raw);
        return;
    }
    long v = atol(raw);
    if (v >= 1048576)      snprintf(out, n, "%.1f MB", v / 1048576.0);
    else if (v >= 1024)    snprintf(out, n, "%ld KB",  (v + 512) / 1024);
    else if (v > 0)        snprintf(out, n, "%ld KB",  v);
    else                   snprintf(out, n, "");
}

static int parse_catalog_json(StoreApp *app, const char *buf) {
    app->app_cnt = 0;
    const char *p = buf;

    while ((p = strchr(p, '{')) != NULL && app->app_cnt < HSTORE_MAX_APPS) {
        const char *start = p;
        int depth = 0;
        bool in_str = false;
        bool has_nested_obj = false;
        const char *q = start;

        while (*q) {
            if (*q == '"' && (q == start || q[-1] != '\\')) in_str = !in_str;
            else if (!in_str) {
                if (*q == '{') { depth++; if (depth > 1) has_nested_obj = true; }
                else if (*q == '}') { depth--; if (depth == 0) break; }
            }
            q++;
        }
        if (*q != '}') break;

        if (has_nested_obj) {
            p = start + 1;
            continue;
        }

        size_t olen = (size_t)(q - start + 1);
        char ver[32] = "", id[64] = "", name[96] = "";
        if (!json_extract_val(start, olen, "version", ver, sizeof(ver)) &&
            !json_extract_val(start, olen, "ver",     ver, sizeof(ver))) {
            p = q + 1;
            continue;
        }

        if (!json_extract_val(start, olen, "id",      id, sizeof(id)) &&
            !json_extract_val(start, olen, "package", id, sizeof(id)) &&
            !json_extract_val(start, olen, "pkg",     id, sizeof(id)) &&
            !json_extract_val(start, olen, "pkg_id",  id, sizeof(id))) {
            extract_prev_key(buf, start, id, sizeof(id));
        }

        if (!id[0] || strcmp(id, "apps") == 0 || strcmp(id, "packages") == 0) {
            p = q + 1;
            continue;
        }

        int slot = -1;
        for (int i = 0; i < app->app_cnt; i++) {
            if (strcmp(app->apps[i].id, id) == 0) {
                if (hstore_ver_cmp(app->apps[i].version, ver) >= 0) slot = -2;
                else slot = i;
                break;
            }
        }
        if (slot == -2) { p = q + 1; continue; }
        if (slot < 0) slot = app->app_cnt++;

        StoreAppEntry *e = &app->apps[slot];
        memset(e, 0, sizeof(*e));
        snprintf(e->id,      sizeof(e->id),      "%.63s", id);
        snprintf(e->version, sizeof(e->version), "%.31s", ver);

        if (!json_extract_val(start, olen, "name",  name, sizeof(name)) &&
            !json_extract_val(start, olen, "title", name, sizeof(name))) {
            snprintf(name, sizeof(name), "%s", id);
        }
        snprintf(e->name, sizeof(e->name), "%.95s", name);

        if (!json_extract_val(start, olen, "category", e->category, sizeof(e->category)) &&
            !json_extract_val(start, olen, "cat",      e->category, sizeof(e->category))) {
            snprintf(e->category, sizeof(e->category), "Utilities");
        }

        if (!json_extract_val(start, olen, "description", e->desc, sizeof(e->desc)) &&
            !json_extract_val(start, olen, "desc",        e->desc, sizeof(e->desc)) &&
            !json_extract_val(start, olen, "summary",     e->desc, sizeof(e->desc))) {
            snprintf(e->desc, sizeof(e->desc), "Native Hikmah OS 2.0 application.");
        }

        if (!json_extract_val(start, olen, "file",         e->hik_file, sizeof(e->hik_file)) &&
            !json_extract_val(start, olen, "hik",          e->hik_file, sizeof(e->hik_file)) &&
            !json_extract_val(start, olen, "package_file", e->hik_file, sizeof(e->hik_file)) &&
            !json_extract_val(start, olen, "url",          e->hik_file, sizeof(e->hik_file))) {
            snprintf(e->hik_file, sizeof(e->hik_file), "pool/%s_%s_amd64.hik", e->id, e->version);
        }

        if (!json_extract_val(start, olen, "deb",      e->deb_file, sizeof(e->deb_file)) &&
            !json_extract_val(start, olen, "deb_file", e->deb_file, sizeof(e->deb_file))) {
            snprintf(e->deb_file, sizeof(e->deb_file), "deb/%s_%s_amd64.deb", e->id, e->version);
        }

        char szraw[48] = "";
        if (json_extract_val(start, olen, "size_str", szraw, sizeof(szraw)) ||
            json_extract_val(start, olen, "size",     szraw, sizeof(szraw)) ||
            json_extract_val(start, olen, "size_kb",  szraw, sizeof(szraw))) {
            format_size_str(szraw, e->size_str, sizeof(e->size_str));
        }

        json_extract_val(start, olen, "depends", e->deps, sizeof(e->deps));
        p = q + 1;
    }

    for (int i = 0; i < app->app_cnt - 1; i++) {
        for (int j = i + 1; j < app->app_cnt; j++) {
            if (strcasecmp(app->apps[i].name, app->apps[j].name) > 0) {
                StoreAppEntry tmp = app->apps[i];
                app->apps[i] = app->apps[j];
                app->apps[j] = tmp;
            }
        }
    }
    return app->app_cnt;
}

static char *read_whole_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    buf[nr] = '\0';
    fclose(f);
    return buf;
}


static void hstore_cache_missing_icons(const StoreApp *app) {
    char idir[700];
    snprintf(idir, sizeof(idir), "%s/icons", app->cache_dir);
    mkdir(idir, 0755);

    for (int i = 0; i < app->app_cnt; i++) {
        const char *id = app->apps[i].id;
        char sys1[256], csvg[768];
        snprintf(sys1, sizeof(sys1), "/usr/share/icons/hicolor/scalable/apps/%s.svg", id);
        snprintf(csvg, sizeof(csvg), "%s/%s.svg", idir, id);
        if (access(sys1, R_OK) == 0 || access(csvg, R_OK) == 0) continue;

        char cmd[1024];
        snprintf(cmd, sizeof(cmd),
                 "curl -fsSL --connect-timeout 3 --max-time 6 '%s/apps/%s/src/%s.svg' -o '%s.tmp' 2>/dev/null "
                 "&& grep -qi '<svg' '%s.tmp' 2>/dev/null && mv -f '%s.tmp' '%s' || rm -f '%s.tmp'",
                 HSTORE_REPO_RAW, id, id, csvg, csvg, csvg, csvg, csvg);
        (void)system(cmd);
    }
}

bool hstore_fetch_catalog(StoreApp *app, char *err_buf, size_t err_n) {
    mkdir(app->cache_dir, 0755);
    char cache_json[700], tmp_json[720], local_json[700];
    snprintf(cache_json, sizeof(cache_json), "%s/catalog.json", app->cache_dir);
    snprintf(tmp_json,   sizeof(tmp_json),   "%s/catalog.tmp",  app->cache_dir);
    snprintf(local_json, sizeof(local_json), "%s/catalog.json", app->local_store);

    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
             "curl -fsSL -H 'Cache-Control: no-cache' --connect-timeout 8 --max-time 15 '%s/catalog.json?t=%ld' -o '%s' 2>/dev/null",
             HSTORE_REPO_RAW, (long)time(NULL), tmp_json);
    bool online_ok = (system(cmd) == 0 && access(tmp_json, R_OK) == 0);

    char *raw = NULL;
    if (online_ok) {
        rename(tmp_json, cache_json);
        raw = read_whole_file(cache_json);
    } else {
        unlink(tmp_json);
        if (access(local_json, R_OK) == 0)      raw = read_whole_file(local_json);
        else if (access(cache_json, R_OK) == 0) raw = read_whole_file(cache_json);
    }

    if (!raw) {
        if (err_buf) snprintf(err_buf, err_n, "Offline & no cached catalog.json found");
        return false;
    }

    int cnt = parse_catalog_json(app, raw);
    free(raw);
    if (cnt <= 0) {
        if (err_buf) snprintf(err_buf, err_n, "Catalog loaded but 0 valid apps parsed");
        return false;
    }

    hstore_refresh_installed_state(app);
    if (online_ok) hstore_cache_missing_icons(app);
    if (err_buf) snprintf(err_buf, err_n, online_ok ? "Synced live from GitHub" : "Loaded offline catalog");
    return true;
}

static bool is_valid_pkg_id(const char *id) {
    if (!id || !id[0]) return false;
    for (const char *p = id; *p; p++) {
        if (!isalnum((unsigned char)*p) && *p != '-' && *p != '.' && *p != '+') return false;
    }
    return true;
}

static bool file_is_deb_ar(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char hdr[8] = {0};
    size_t n = fread(hdr, 1, 8, f);
    fclose(f);
    return (n == 8 && memcmp(hdr, "!<arch>\n", 8) == 0);
}

bool hstore_install_or_update(StoreApp *app, const StoreAppEntry *e, char *err_buf, size_t err_n) {
    if (!e || !is_valid_pkg_id(e->id)) {
        if (err_buf) snprintf(err_buf, err_n, "Invalid package ID");
        return false;
    }

    char tmp_deb[256];
    snprintf(tmp_deb, sizeof(tmp_deb), "/tmp/hikmah-store-%s.deb", e->id);
    unlink(tmp_deb);

    bool got_deb = false;
    char cmd[1024];

    char loc1[768], loc2[768];
    snprintf(loc1, sizeof(loc1), "%s/%s", app->local_store, e->deb_file);
    snprintf(loc2, sizeof(loc2), "%s/deb/%s_%s_all.deb", app->local_store, e->id, e->version);
    if (access(loc1, R_OK) == 0 && file_is_deb_ar(loc1)) {
        snprintf(cmd, sizeof(cmd), "cp -f '%s' '%s'", loc1, tmp_deb);
        got_deb = (system(cmd) == 0);
    } else if (access(loc2, R_OK) == 0 && file_is_deb_ar(loc2)) {
        snprintf(cmd, sizeof(cmd), "cp -f '%s' '%s'", loc2, tmp_deb);
        got_deb = (system(cmd) == 0);
    }

    if (!got_deb) {
        snprintf(cmd, sizeof(cmd), "curl -fsSL --connect-timeout 10 --max-time 60 '%s/%s' -o '%s' 2>/dev/null",
                 HSTORE_REPO_RAW, e->deb_file, tmp_deb);
        if (system(cmd) == 0 && file_is_deb_ar(tmp_deb)) got_deb = true;
    }
    if (!got_deb) {
        snprintf(cmd, sizeof(cmd), "curl -fsSL --connect-timeout 10 --max-time 60 '%s/deb/%s_%s_all.deb' -o '%s' 2>/dev/null",
                 HSTORE_REPO_RAW, e->id, e->version, tmp_deb);
        if (system(cmd) == 0 && file_is_deb_ar(tmp_deb)) got_deb = true;
    }
    if (!got_deb && e->hik_file[0]) {
        snprintf(cmd, sizeof(cmd), "curl -fsSL --connect-timeout 10 --max-time 60 '%s/%s' -o '%s' 2>/dev/null",
                 HSTORE_REPO_RAW, e->hik_file, tmp_deb);
        if (system(cmd) == 0 && file_is_deb_ar(tmp_deb)) got_deb = true;
    }

    if (!got_deb) {
        unlink(tmp_deb);
        if (err_buf) snprintf(err_buf, err_n, "Package download failed for %s v%s", e->id, e->version);
        return false;
    }

    const char *elev = (system("command -v pkexec >/dev/null 2>&1") == 0) ? "pkexec" : "sudo";
    snprintf(cmd, sizeof(cmd),
             "%s sh -c 'DEBIAN_FRONTEND=noninteractive apt-get install -y --reinstall \"$1\" >/dev/null 2>&1 || "
             "(dpkg -i --force-overwrite \"$1\" >/dev/null 2>&1 && apt-get install -f -y >/dev/null 2>&1)' -- '%s'",
             elev, tmp_deb);
    int rc = system(cmd);
    unlink(tmp_deb);

    if (rc != 0) {
        if (err_buf) snprintf(err_buf, err_n, "Install cancelled or failed for %s", e->name);
        return false;
    }

    hstore_refresh_installed_state(app);
    if (err_buf) snprintf(err_buf, err_n, "%s v%s installed successfully!", e->name, e->version);
    return true;
}

bool hstore_remove_pkg(StoreApp *app, const StoreAppEntry *e, char *err_buf, size_t err_n) {
    if (!e || !is_valid_pkg_id(e->id)) return false;
    if (e->is_protected || hstore_is_protected(app, e->id)) {
        if (err_buf) snprintf(err_buf, err_n, "%s is a protected Core System package", e->name);
        return false;
    }

    const char *elev = (system("command -v pkexec >/dev/null 2>&1") == 0) ? "pkexec" : "sudo";
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "%s sh -c 'DEBIAN_FRONTEND=noninteractive apt-get remove -y \"$1\" >/dev/null 2>&1' -- '%s'",
             elev, e->id);
    int rc = system(cmd);
    if (rc != 0) {
        if (err_buf) snprintf(err_buf, err_n, "Uninstall cancelled or failed for %s", e->name);
        return false;
    }

    hstore_refresh_installed_state(app);
    if (err_buf) snprintf(err_buf, err_n, "%s removed.", e->name);
    return true;
}
