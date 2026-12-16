#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <gdk/gdk.h>
#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#define ICON_DIR "/usr/share/icons/hicolor/scalable/apps"
#define PIN_W 88
#define PIN_H 94

typedef struct {
    bool is_trash;
    GtkWidget *win;
    GtkWidget *da;
    int x, y;
    bool hover;
    bool drop_hover;
    bool dragging;
    double press_rx, press_ry;
    int start_x, start_y;
    bool moved;
    GdkPixbuf *pb_main;
    GdkPixbuf *pb_full;
} PinItem;

typedef struct {
    PinItem mypc;
    PinItem trash;
    bool trash_full;
    char home_dir[512];
    char conf_path[600];
    char trash_files[640];
    int inotify_fd;
    int inotify_wd;
    GtkCssProvider *css;
} PinsApp;

static PinsApp g_app;

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0,           M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r, M_PI * 0.5,  M_PI);
    cairo_arc(cr, x + r,     y + r,     r, M_PI,        M_PI * 1.5);
    cairo_close_path(cr);
}

static void spawn_cmd(const char *cmd) {
    gchar *argv[] = { "/bin/sh", "-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static bool check_trash_full(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return false;
    struct dirent *de;
    bool full = false;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        full = true;
        break;
    }
    closedir(d);
    return full;
}

static GdkPixbuf *load_svg_icon(const char *name, int sz) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s.svg", ICON_DIR, name);
    if (access(p, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(p, sz, sz, TRUE, NULL);
        if (pb) return pb;
    }
    snprintf(p, sizeof(p), "%s/.local/share/icons/hicolor/scalable/apps/%s.svg", g_app.home_dir, name);
    if (access(p, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(p, sz, sz, TRUE, NULL);
        if (pb) return pb;
    }
    GtkIconTheme *th = gtk_icon_theme_get_default();
    if (th && gtk_icon_theme_has_icon(th, name)) {
        return gtk_icon_theme_load_icon(th, name, sz, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
    }
    return NULL;
}

static void get_primary_geo(GdkRectangle *out) {
    out->x = 0; out->y = 0; out->width = 1280; out->height = 720;
    GdkDisplay *dp = gdk_display_get_default();
    if (!dp) return;
    GdkMonitor *mn = gdk_display_get_primary_monitor(dp);
    if (!mn) mn = gdk_display_get_monitor(dp, 0);
    if (mn) gdk_monitor_get_geometry(mn, out);
}

static void clamp_pin_pos(int *x, int *y) {
    GdkRectangle g;
    get_primary_geo(&g);
    if (*x < g.x + 6) *x = g.x + 6;
    if (*y < g.y + 6) *y = g.y + 6;
    if (*x > g.x + g.width - PIN_W - 6) *x = g.x + g.width - PIN_W - 6;
    if (*y > g.y + g.height - PIN_H - 54) *y = g.y + g.height - PIN_H - 54;
}

static void load_positions(void) {
    GdkRectangle g;
    get_primary_geo(&g);
    /* Default clean top-right column so never overlaps XFCE left icons (freely draggable anywhere) */
    g_app.mypc.x  = g.x + g.width - PIN_W - 18;
    g_app.mypc.y  = g.y + 18;
    g_app.trash.x = g.x + g.width - PIN_W - 18;
    g_app.trash.y = g.y + 124;

    FILE *f = fopen(g_app.conf_path, "r");
    if (!f) return;
    char ln[128];
    while (fgets(ln, sizeof(ln), f)) {
        int v = 0;
        if (sscanf(ln, "mypc_x=%d",  &v) == 1) g_app.mypc.x  = v;
        if (sscanf(ln, "mypc_y=%d",  &v) == 1) g_app.mypc.y  = v;
        if (sscanf(ln, "trash_x=%d", &v) == 1) g_app.trash.x = v;
        if (sscanf(ln, "trash_y=%d", &v) == 1) g_app.trash.y = v;
    }
    fclose(f);
    clamp_pin_pos(&g_app.mypc.x,  &g_app.mypc.y);
    clamp_pin_pos(&g_app.trash.x, &g_app.trash.y);
}

static void save_positions(void) {
    char d1[560];
    snprintf(d1, sizeof(d1), "%s/.config/hikmah", g_app.home_dir);
    mkdir(d1, 0755);
    FILE *f = fopen(g_app.conf_path, "w");
    if (!f) return;
    fprintf(f, "mypc_x=%d\nmypc_y=%d\ntrash_x=%d\ntrash_y=%d\n",
            g_app.mypc.x, g_app.mypc.y, g_app.trash.x, g_app.trash.y);
    fclose(f);
}

static void apply_css(void) {
    static const char *css =
        "window.hp-win { background-color: transparent; }\n"
        "menu.hp-menu { background-color: #161b26; color: #f1f5f9;\n"
        "  border: 1px solid rgba(255,255,255,0.16); border-radius: 10px;\n"
        "  padding: 5px 0; min-width: 176px; }\n"
        "menu.hp-menu > menuitem { padding: 7px 14px; font-size: 12.5px; color: #f1f5f9; }\n"
        "menu.hp-menu > menuitem:hover { background-color: #0284c7; color: #ffffff; }\n"
        "menu.hp-menu > menuitem:disabled { color: rgba(148,163,184,0.48); }\n"
        "menu.hp-menu > separator { background-color: rgba(255,255,255,0.10);\n"
        "  min-height: 1px; margin: 4px 10px; }\n";
    g_app.css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(g_app.css, css, -1, NULL);
    GdkScreen *s = gdk_screen_get_default();
    if (s) gtk_style_context_add_provider_for_screen(
        s, GTK_STYLE_PROVIDER(g_app.css), GTK_STYLE_PROVIDER_PRIORITY_USER + 20);
}

/* ==================== CONTEXT MENUS (100% CLEAN, ZERO BLOAT) ==================== */
static void on_open_mypc(GtkMenuItem *m, gpointer d)  { (void)m; (void)d; spawn_cmd("nautilus --new-window computer:///"); }
static void on_manage_pc(GtkMenuItem *m, gpointer d)  { (void)m; (void)d; spawn_cmd("hikmah-monitor || xfce4-taskmanager"); }
static void on_settings(GtkMenuItem *m, gpointer d)   { (void)m; (void)d; spawn_cmd("hikmah-settings"); }
static void on_about_os(GtkMenuItem *m, gpointer d)   { (void)m; (void)d; spawn_cmd("hikmah-settings about"); }
static void on_open_trash(GtkMenuItem *m, gpointer d) { (void)m; (void)d; spawn_cmd("nautilus --new-window trash:///"); }
static void on_empty_trash(GtkMenuItem *m, gpointer d){ (void)m; (void)d; spawn_cmd("gio trash --empty"); }

static GtkWidget *add_mi(GtkWidget *menu, const char *lbl, GCallback cb, bool sens) {
    GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
    gtk_widget_set_sensitive(mi, sens);
    if (cb) g_signal_connect(mi, "activate", cb, NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static void popup_pin_menu(PinItem *pin, GdkEventButton *ev) {
    GtkWidget *menu = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(menu), FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(menu), "hp-menu");

    if (pin->is_trash) {
        g_app.trash_full = check_trash_full(g_app.trash_files);
        add_mi(menu, "Open",              G_CALLBACK(on_open_trash),  TRUE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_mi(menu, "Empty Recycle Bin", G_CALLBACK(on_empty_trash), g_app.trash_full);
    } else {
        add_mi(menu, "Open",            G_CALLBACK(on_open_mypc), TRUE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_mi(menu, "Manage",          G_CALLBACK(on_manage_pc), TRUE);
        add_mi(menu, "Settings",        G_CALLBACK(on_settings),  TRUE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_mi(menu, "About Hikmah OS", G_CALLBACK(on_about_os),  TRUE);
    }

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
}

/* ==================== RENDER PIN ICON + LABEL ==================== */
static gboolean on_pin_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    PinItem *pin = (PinItem *)d;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);

    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    if (pin->drop_hover) {
        rrect(cr, 2, 2, aw - 4, ah - 4, 10);
        cairo_set_source_rgba(cr, 0.06, 0.65, 0.91, 0.30);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.22, 0.78, 0.99, 0.85);
        cairo_set_line_width(cr, 1.6);
        cairo_stroke(cr);
    } else if (pin->hover) {
        rrect(cr, 2, 2, aw - 4, ah - 4, 10);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.14);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.26);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
    }

    GdkPixbuf *pb = (pin->is_trash && g_app.trash_full && pin->pb_full) ? pin->pb_full : pin->pb_main;
    if (pb) {
        int pw = gdk_pixbuf_get_width(pb), ph = gdk_pixbuf_get_height(pb);
        gdk_cairo_set_source_pixbuf(cr, pb, (aw - pw) * 0.5, 10.0 + (48.0 - ph) * 0.5);
        cairo_paint(cr);
    }

    const char *lbl = pin->is_trash ? "Trash" : "My PC";
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 12.0);
    cairo_text_extents_t ex;
    cairo_text_extents(cr, lbl, &ex);
    double tx = (aw - ex.width) * 0.5 - ex.x_bearing;
    double ty = 78.0;

    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.78);
    cairo_move_to(cr, tx + 1.0, ty + 1.2);
    cairo_show_text(cr, lbl);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.98);
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, lbl);
    return FALSE;
}

/* ==================== MOUSE + REPOSITION + DRAG-TO-TRASH ==================== */
static gboolean on_enter(GtkWidget *w, GdkEventCrossing *e, gpointer d) {
    (void)w; (void)e; PinItem *p = (PinItem *)d; p->hover = true; gtk_widget_queue_draw(p->da); return FALSE;
}
static gboolean on_leave(GtkWidget *w, GdkEventCrossing *e, gpointer d) {
    (void)w; (void)e; PinItem *p = (PinItem *)d; p->hover = false; gtk_widget_queue_draw(p->da); return FALSE;
}

static gboolean on_press(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    PinItem *p = (PinItem *)d;
    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        popup_pin_menu(p, ev);
        return TRUE;
    }
    if (ev->button == 1) {
        if (ev->type == GDK_2BUTTON_PRESS) {
            p->dragging = false;
            if (p->is_trash) on_open_trash(NULL, NULL);
            else on_open_mypc(NULL, NULL);
            return TRUE;
        }
        if (ev->type == GDK_BUTTON_PRESS) {
            p->dragging = true;
            p->moved = false;
            p->press_rx = ev->x_root;
            p->press_ry = ev->y_root;
            p->start_x = p->x;
            p->start_y = p->y;
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean on_motion(GtkWidget *w, GdkEventMotion *ev, gpointer d) {
    (void)w;
    PinItem *p = (PinItem *)d;
    if (!p->dragging) return FALSE;
    double dx = ev->x_root - p->press_rx;
    double dy = ev->y_root - p->press_ry;
    if (!p->moved && (fabs(dx) > 5.0 || fabs(dy) > 5.0)) p->moved = true;
    if (p->moved) {
        int nx = p->start_x + (int)dx;
        int ny = p->start_y + (int)dy;
        clamp_pin_pos(&nx, &ny);
        p->x = nx; p->y = ny;
        gtk_window_move(GTK_WINDOW(p->win), nx, ny);
    }
    return TRUE;
}

static gboolean on_release(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    PinItem *p = (PinItem *)d;
    if (ev->button == 1 && p->dragging) {
        p->dragging = false;
        if (p->moved) save_positions();
        return TRUE;
    }
    return FALSE;
}

static gboolean on_trash_drag_motion(GtkWidget *w, GdkDragContext *ctx, gint x, gint y, guint t, gpointer d) {
    (void)w; (void)x; (void)y;
    PinItem *p = (PinItem *)d;
    if (!p->drop_hover) { p->drop_hover = true; gtk_widget_queue_draw(p->da); }
    gdk_drag_status(ctx, GDK_ACTION_MOVE, t);
    return TRUE;
}

static void on_trash_drag_leave(GtkWidget *w, GdkDragContext *ctx, guint t, gpointer d) {
    (void)w; (void)ctx; (void)t;
    PinItem *p = (PinItem *)d;
    p->drop_hover = false;
    gtk_widget_queue_draw(p->da);
}

static void on_trash_drag_data(GtkWidget *w, GdkDragContext *ctx, gint x, gint y,
                               GtkSelectionData *sdata, guint info, guint t, gpointer d) {
    (void)w; (void)x; (void)y; (void)info;
    PinItem *p = (PinItem *)d;
    p->drop_hover = false;
    gtk_widget_queue_draw(p->da);

    gchar **uris = gtk_selection_data_get_uris(sdata);
    bool ok = false;
    if (uris && uris[0]) {
        GPtrArray *av = g_ptr_array_new();
        g_ptr_array_add(av, "gio");
        g_ptr_array_add(av, "trash");
        for (int i = 0; uris[i]; i++) {
            if (strstr(uris[i], "My%20PC.desktop") || strstr(uris[i], "Trash.desktop")) continue;
            g_ptr_array_add(av, uris[i]);
        }
        if (av->len > 2) {
            g_ptr_array_add(av, NULL);
            ok = g_spawn_async(NULL, (gchar **)av->pdata, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
        }
        g_ptr_array_free(av, TRUE);
        g_strfreev(uris);
    }
    gtk_drag_finish(ctx, ok, FALSE, t);
}

static void setup_pin_window(PinItem *p, bool is_trash) {
    p->is_trash = is_trash;
    if (is_trash) {
        p->pb_main = load_svg_icon("hikmah-trash-empty", 48);
        p->pb_full = load_svg_icon("hikmah-trash-full",  48);
    } else {
        p->pb_main = load_svg_icon("hikmah-mycomputer",  48);
    }

    p->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_style_context_add_class(gtk_widget_get_style_context(p->win), "hp-win");
    gtk_widget_set_app_paintable(p->win, TRUE);
    GdkScreen *scr = gtk_widget_get_screen(p->win);
    GdkVisual *vis = scr ? gdk_screen_get_rgba_visual(scr) : NULL;
    if (vis) gtk_widget_set_visual(p->win, vis);

    gtk_window_set_decorated(GTK_WINDOW(p->win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(p->win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(p->win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(p->win), TRUE);
    gtk_window_set_accept_focus(GTK_WINDOW(p->win), FALSE);
    gtk_window_set_keep_below(GTK_WINDOW(p->win), TRUE);
    gtk_window_stick(GTK_WINDOW(p->win));
    gtk_window_set_default_size(GTK_WINDOW(p->win), PIN_W, PIN_H);
    gtk_widget_set_size_request(p->win, PIN_W, PIN_H);

    p->da = gtk_drawing_area_new();
    gtk_widget_set_size_request(p->da, PIN_W, PIN_H);
    gtk_widget_add_events(p->da,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
        GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(p->da, "draw",                 G_CALLBACK(on_pin_draw), p);
    g_signal_connect(p->da, "enter-notify-event",   G_CALLBACK(on_enter),    p);
    g_signal_connect(p->da, "leave-notify-event",   G_CALLBACK(on_leave),    p);
    g_signal_connect(p->da, "button-press-event",   G_CALLBACK(on_press),    p);
    g_signal_connect(p->da, "motion-notify-event",  G_CALLBACK(on_motion),   p);
    g_signal_connect(p->da, "button-release-event", G_CALLBACK(on_release),  p);

    if (is_trash) {
        static const GtkTargetEntry targets[] = { { "text/uri-list", 0, 0 } };
        gtk_drag_dest_set(p->da, GTK_DEST_DEFAULT_DROP | GTK_DEST_DEFAULT_HIGHLIGHT,
                          targets, 1, GDK_ACTION_MOVE | GDK_ACTION_COPY);
        g_signal_connect(p->da, "drag-motion",        G_CALLBACK(on_trash_drag_motion), p);
        g_signal_connect(p->da, "drag-leave",         G_CALLBACK(on_trash_drag_leave),  p);
        g_signal_connect(p->da, "drag-data-received", G_CALLBACK(on_trash_drag_data),   p);
    }

    gtk_container_add(GTK_CONTAINER(p->win), p->da);
    gtk_window_move(GTK_WINDOW(p->win), p->x, p->y);
    gtk_widget_show_all(p->win);
    gtk_window_move(GTK_WINDOW(p->win), p->x, p->y);
}

static gboolean on_trash_poll(gpointer d) {
    (void)d;
    if (g_app.inotify_fd >= 0) {
        char buf[2048];
        while (read(g_app.inotify_fd, buf, sizeof(buf)) > 0) {}
    }
    bool nf = check_trash_full(g_app.trash_files);
    if (nf != g_app.trash_full) {
        g_app.trash_full = nf;
        gtk_widget_queue_draw(g_app.trash.da);
    }
    return G_SOURCE_CONTINUE;
}

static void ensure_dir(const char *p) {
    struct stat st;
    if (stat(p, &st) != 0) mkdir(p, 0700);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    memset(&g_app, 0, sizeof(g_app));
    g_app.inotify_fd = -1;

    const char *hd = g_get_home_dir();
    snprintf(g_app.home_dir, sizeof(g_app.home_dir), "%s", (hd && hd[0]) ? hd : "/home/raza");
    snprintf(g_app.conf_path, sizeof(g_app.conf_path), "%s/.config/hikmah/desktop-pins.conf", g_app.home_dir);

    char d1[560], d2[580], d3[600];
    snprintf(d1, sizeof(d1), "%s/.local", g_app.home_dir);             ensure_dir(d1);
    snprintf(d2, sizeof(d2), "%s/.local/share", g_app.home_dir);       ensure_dir(d2);
    snprintf(d3, sizeof(d3), "%s/.local/share/Trash", g_app.home_dir); ensure_dir(d3);
    snprintf(g_app.trash_files, sizeof(g_app.trash_files), "%s/files", d3); ensure_dir(g_app.trash_files);

    g_app.trash_full = check_trash_full(g_app.trash_files);
    g_app.inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (g_app.inotify_fd >= 0) {
        g_app.inotify_wd = inotify_add_watch(g_app.inotify_fd, g_app.trash_files,
            IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM);
    }

    apply_css();
    load_positions();
    setup_pin_window(&g_app.mypc,  false);
    setup_pin_window(&g_app.trash, true);

    g_timeout_add(500, on_trash_poll, NULL);
    gtk_main();
    return 0;
}
