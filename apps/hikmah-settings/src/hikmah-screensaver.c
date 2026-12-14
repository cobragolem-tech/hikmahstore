/*
 * Hikmah Screen Saver (/usr/bin/hikmah-screensaver)
 */
#include <gtk/gtk.h>
#include <string.h>
#include <time.h>

typedef struct {
    GtkWidget *win;
    GtkWidget *time_lbl;
    GtkWidget *date_lbl;
    GtkCssProvider *prov;
    int mode;
    int tick;
    int motion_cnt;
} SaverApp;

static gboolean on_exit_ev(GtkWidget *w, GdkEvent *ev, gpointer d) {
    (void)w; (void)ev; (void)d;
    gtk_main_quit();
    return TRUE;
}

static gboolean on_motion_ev(GtkWidget *w, GdkEventMotion *ev, gpointer d) {
    (void)w; (void)ev;
    SaverApp *sa = (SaverApp *)d;
    if (++sa->motion_cnt > 4) gtk_main_quit();
    return FALSE;
}

static gboolean on_tick(gpointer d) {
    SaverApp *sa = (SaverApp *)d;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm && sa->time_lbl && sa->date_lbl) {
        char tb[32], db[64];
        strftime(tb, sizeof(tb), "%I:%M:%S %p", tm);
        strftime(db, sizeof(db), "%A, %d %B %Y", tm);
        gtk_label_set_text(GTK_LABEL(sa->time_lbl), tb);
        gtk_label_set_text(GTK_LABEL(sa->date_lbl), db);
    }
    if (sa->mode == 2 && sa->prov) {
        const char *bgs[4] = {
            "linear-gradient(135deg, #0f172a, #1e3a8a)",
            "linear-gradient(135deg, #1e1b4b, #6d28d9)",
            "linear-gradient(135deg, #042f2e, #0f766e)",
            "linear-gradient(135deg, #1f1024, #9f1239)"
        };
        gchar *css = g_strdup_printf(
            "#hs-saver { background-image: %s; color: #ffffff; }\n"
            ".sv-time { font-size: 74px; font-weight: 700; color: #ffffff; }\n"
            ".sv-date { font-size: 20px; color: rgba(255,255,255,0.82); }\n"
            ".sv-hint { font-size: 13px; color: rgba(255,255,255,0.50); }\n",
            bgs[(sa->tick / 3) % 4]);
        gtk_css_provider_load_from_data(sa->prov, css, -1, NULL);
        g_free(css);
    }
    sa->tick++;
    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    SaverApp sa;
    memset(&sa, 0, sizeof(sa));
    sa.mode = (argc > 1 && strcmp(argv[1], "colours") == 0) ? 2 : 1;

    sa.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sa.win, "hs-saver");
    gtk_window_set_decorated(GTK_WINDOW(sa.win), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(sa.win), TRUE);
    gtk_window_fullscreen(GTK_WINDOW(sa.win));
    gtk_widget_add_events(sa.win, GDK_KEY_PRESS_MASK | GDK_BUTTON_PRESS_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(sa.win, "key-press-event",     G_CALLBACK(on_exit_ev),   &sa);
    g_signal_connect(sa.win, "button-press-event",  G_CALLBACK(on_exit_ev),   &sa);
    g_signal_connect(sa.win, "motion-notify-event", G_CALLBACK(on_motion_ev), &sa);
    g_signal_connect(sa.win, "destroy",             G_CALLBACK(gtk_main_quit), NULL);

    sa.prov = gtk_css_provider_new();
    const char *base_css =
        "#hs-saver { background-color: #070a0f; color: #ffffff; }\n"
        ".sv-time { font-size: 74px; font-weight: 700; color: #ffffff; }\n"
        ".sv-date { font-size: 20px; color: #9aa7b8; }\n"
        ".sv-hint { font-size: 13px; color: #64748b; }\n";
    gtk_css_provider_load_from_data(sa.prov, base_css, -1, NULL);
    GdkScreen *scr = gdk_screen_get_default();
    if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(sa.prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    sa.time_lbl = gtk_label_new("12:00:00 PM");
    sa.date_lbl = gtk_label_new("Hikmah OS 2.0");
    GtkWidget *hint = gtk_label_new("Press any key or click to exit Screen Saver");
    gtk_style_context_add_class(gtk_widget_get_style_context(sa.time_lbl), "sv-time");
    gtk_style_context_add_class(gtk_widget_get_style_context(sa.date_lbl), "sv-date");
    gtk_style_context_add_class(gtk_widget_get_style_context(hint),        "sv-hint");
    gtk_box_pack_start(GTK_BOX(box), sa.time_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), sa.date_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), hint,        FALSE, FALSE, 24);
    gtk_container_add(GTK_CONTAINER(sa.win), box);

    on_tick(&sa);
    g_timeout_add_seconds(1, on_tick, &sa);
    gtk_widget_show_all(sa.win);
    gtk_main();
    return 0;
}
