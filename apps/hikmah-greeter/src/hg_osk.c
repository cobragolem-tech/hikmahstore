#include "hikmah-greeter.h"
#include <pwd.h>

void hg_add_cls(GtkWidget *w, const char *c) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), c);
}

/* ==================== BUILT-IN DARK ON-SCREEN KEYBOARD ==================== */
static void update_osk_labels(GreeterApp *a) {
    static const char *sym[26] = {
        "!","@","#","$","%","^","&","*","(",")",
        "-","_","=","+","[","]","{","}",";",":",
        "'","\"",",",".","/","?"
    };
    for (int i = 0; i < 26; i++) {
        if (!a->osk_letter_btns[i]) continue;
        char lb[4];
        if (a->osk_sym) snprintf(lb, sizeof(lb), "%s", sym[i]);
        else snprintf(lb, sizeof(lb), "%c", (a->osk_shift ? 'A' : 'a') + i);
        gtk_button_set_label(GTK_BUTTON(a->osk_letter_btns[i]), lb);
    }
}

static void on_osk_key(GtkButton *b, gpointer d) {
    GreeterApp *a = (GreeterApp *)d;
    a->last_activity = time(NULL);
    const char *ac = (const char *)g_object_get_data(G_OBJECT(b), "ka");
    if (ac) {
        if (!strcmp(ac, "BK")) {
            int n = gtk_entry_get_text_length(GTK_ENTRY(a->pass_entry));
            if (n > 0) gtk_editable_delete_text(GTK_EDITABLE(a->pass_entry), n - 1, n);
        } else if (!strcmp(ac, "EN")) {
            hg_submit_password(a);
        } else if (!strcmp(ac, "SH")) {
            a->osk_shift = !a->osk_shift;
            if (a->osk_shift) hg_add_cls(GTK_WIDGET(b), "hg-key-on");
            else gtk_style_context_remove_class(gtk_widget_get_style_context(GTK_WIDGET(b)), "hg-key-on");
            update_osk_labels(a);
        } else if (!strcmp(ac, "SY")) {
            a->osk_sym = !a->osk_sym;
            gtk_button_set_label(b, a->osk_sym ? "ABC" : "!@#");
            update_osk_labels(a);
        } else if (!strcmp(ac, "SP")) {
            gint p = -1;
            gtk_editable_insert_text(GTK_EDITABLE(a->pass_entry), " ", 1, &p);
            gtk_editable_set_position(GTK_EDITABLE(a->pass_entry), -1);
        }
        return;
    }
    const char *tx = gtk_button_get_label(b);
    if (tx && tx[0]) {
        gint p = -1;
        gtk_editable_insert_text(GTK_EDITABLE(a->pass_entry), tx, (gint)strlen(tx), &p);
        gtk_editable_set_position(GTK_EDITABLE(a->pass_entry), -1);
    }
}

static GtkWidget *mk_key(const char *l, const char *ac, int mw, GreeterApp *a) {
    GtkWidget *b = gtk_button_new_with_label(l);
    gtk_widget_set_can_focus(b, FALSE);
    hg_add_cls(b, "hg-key");
    gtk_widget_set_size_request(b, mw, 38);
    if (ac) g_object_set_data(G_OBJECT(b), "ka", (gpointer)ac);
    g_signal_connect(b, "clicked", G_CALLBACK(on_osk_key), a);
    return b;
}

GtkWidget *hg_build_osk(GreeterApp *a) {
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_halign(vb, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(vb, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(vb, 68);
    hg_add_cls(vb, "hg-osk");

    GtkWidget *r0 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    const char *nums = "1234567890";
    for (int i = 0; nums[i]; i++) {
        char s[2] = { nums[i], 0 };
        gtk_box_pack_start(GTK_BOX(r0), mk_key(s, NULL, 42, a), FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(r0), mk_key("Bksp", "BK", 68, a), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), r0, FALSE, FALSE, 0);

    const char *rows[3] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" };
    for (int r = 0; r < 3; r++) {
        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        gtk_widget_set_halign(hb, GTK_ALIGN_CENTER);
        if (r == 2) gtk_box_pack_start(GTK_BOX(hb), mk_key("Shift", "SH", 64, a), FALSE, FALSE, 0);
        for (int i = 0; rows[r][i]; i++) {
            char c = rows[r][i], s[2] = { c, 0 };
            GtkWidget *kb = mk_key(s, NULL, 42, a);
            a->osk_letter_btns[c - 'a'] = kb;
            gtk_box_pack_start(GTK_BOX(hb), kb, FALSE, FALSE, 0);
        }
        if (r == 1) gtk_box_pack_start(GTK_BOX(hb), mk_key("Enter", "EN", 74, a), FALSE, FALSE, 0);
        if (r == 2) {
            gtk_box_pack_start(GTK_BOX(hb), mk_key("!@#",   "SY", 56, a), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(hb), mk_key("Space", "SP", 86, a), FALSE, FALSE, 0);
        }
        gtk_box_pack_start(GTK_BOX(vb), hb, FALSE, FALSE, 0);
    }
    return vb;
}

/* ==================== POPOVER & BUTTON HELPERS ==================== */
GtkWidget *hg_make_pop_item(HgIconKind ic, const char *tx, bool danger, GreeterApp *a) {
    GtkWidget *b = gtk_button_new();
    gtk_widget_set_can_focus(b, FALSE);
    hg_add_cls(b, "hg-pitem");
    if (danger) hg_add_cls(b, "hg-pdanger");
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(hb), hg_make_icon_widget(ic, 16, a), FALSE, FALSE, 0);
    GtkWidget *lb = gtk_label_new(tx);
    gtk_label_set_xalign(GTK_LABEL(lb), 0.0f);
    gtk_box_pack_start(GTK_BOX(hb), lb, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(b), hb);
    return b;
}

GtkWidget *hg_make_bar_icon_btn(HgIconKind ic, int px, const char *tip, GreeterApp *a) {
    GtkWidget *b = gtk_button_new();
    gtk_widget_set_can_focus(b, FALSE);
    hg_add_cls(b, "hg-bbtn");
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    gtk_container_add(GTK_CONTAINER(b), hg_make_icon_widget(ic, px, a));
    return b;
}

/* ==================== USERS & SESSIONS LOADER ==================== */
void hg_load_users_and_sessions(GreeterApp *a, bool preview_mode) {
    a->user_cnt = 0;
    a->sess_cnt = 0;

    if (preview_mode) {
        struct passwd *pw = getpwuid(getuid());
        HgUserInfo *u = &a->users[a->user_cnt++];
        memset(u, 0, sizeof(*u));
        snprintf(u->username, sizeof(u->username), "%s", pw ? pw->pw_name : "raza");
        snprintf(u->display_name, sizeof(u->display_name), "%s",
                 (pw && pw->pw_gecos && pw->pw_gecos[0]) ? pw->pw_gecos : u->username);
        char *c = strchr(u->display_name, ',');
        if (c) *c = '\0';
        snprintf(u->image_path, sizeof(u->image_path), "%s/.face", pw ? pw->pw_dir : "");
        snprintf(a->sessions[0].key,  sizeof(a->sessions[0].key),  "xfce");
        snprintf(a->sessions[0].name, sizeof(a->sessions[0].name), "Hikmah OS (XFCE)");
        a->sess_cnt = 1;
        return;
    }

    LightDMUserList *ul = lightdm_user_list_get_instance();
    for (const GList *l = ul ? lightdm_user_list_get_users(ul) : NULL; l && a->user_cnt < HG_MAX_USERS; l = l->next) {
        LightDMUser *lu = LIGHTDM_USER(l->data);
        HgUserInfo *u = &a->users[a->user_cnt++];
        memset(u, 0, sizeof(*u));
        const char *un = lightdm_user_get_name(lu);
        const char *dn = lightdm_user_get_display_name(lu);
        const char *im = lightdm_user_get_image(lu);
        const char *bg = lightdm_user_get_background(lu);
        const char *sk = lightdm_user_get_session(lu);
        snprintf(u->username,     sizeof(u->username),     "%s", un ? un : "user");
        snprintf(u->display_name, sizeof(u->display_name), "%s", (dn && dn[0]) ? dn : u->username);
        if (im) snprintf(u->image_path,  sizeof(u->image_path),  "%s", im);
        if (bg) snprintf(u->bg_path,     sizeof(u->bg_path),     "%s", bg);
        if (sk) snprintf(u->session_key, sizeof(u->session_key), "%s", sk);
    }

    for (const GList *l = lightdm_get_sessions(); l && a->sess_cnt < HG_MAX_SESSIONS; l = l->next) {
        LightDMSession *ls = LIGHTDM_SESSION(l->data);
        HgSessionInfo *s = &a->sessions[a->sess_cnt++];
        snprintf(s->key,  sizeof(s->key),  "%s", lightdm_session_get_key(ls));
        snprintf(s->name, sizeof(s->name), "%s", lightdm_session_get_name(ls));
    }
}
