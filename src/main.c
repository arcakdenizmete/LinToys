#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "style.h"
#include "sysinfo.h"

#define COLLAPSED_W 330
#define COLLAPSED_H 44
#define EXPANDED_W 960
#define EXPANDED_H 650
#define TOP_MARGIN 10
#define MAX_APPS 512
#define MAX_SERVICES 512
#define MAX_STARTUP 64

typedef struct {
    GtkWidget *window;
    GtkWidget *island_box;
    GtkWidget *telemetry_lbl;
    GtkWidget *chevron_lbl;
    GtkWidget *main_panel;
    GtkWidget *stack;
    GtkWidget *toast_lbl;
    GtkWidget *nav_btns[6];
    bool expanded;
    guint toast_source;

    /* Home */
    GtkWidget *score_lbl;
    GtkWidget *cpu_val, *cpu_sub, *cpu_bar;
    GtkWidget *ram_val, *ram_sub, *ram_bar;
    GtkWidget *disk_val, *disk_sub, *disk_bar;
    GtkWidget *net_val, *net_sub, *net_bar;
    GtkWidget *spec_os, *spec_kernel, *spec_desktop, *spec_cpu, *spec_gpu, *spec_host, *spec_uptime;

    /* Apps */
    GtkListStore *apps_store;
    GtkWidget *apps_tree;
    GtkWidget *apps_search;
    AppEntry apps[MAX_APPS];
    int apps_count;

    /* Services */
    GtkListStore *svc_store;
    GtkWidget *svc_tree;
    GtkWidget *svc_search;
    GtkWidget *svc_optional_only;
    ServiceEntry services[MAX_SERVICES];
    int services_count;

    /* Boost */
    GtkWidget *swap_lbl, *swap_scale;
    GtkWidget *vfs_lbl, *vfs_scale;
    GtkWidget *gov_lbl;
    StartupEntry startup[MAX_STARTUP];
    int startup_count;

    /* Health */
    GtkWidget *trash_lbl;
    GtkWidget *thumb_lbl;
    GtkWidget *failed_lbl;
    char trash_dir[512];
    char thumb_dir[512];
} AppState;

static AppState G;

static void add_class(GtkWidget *w, const char *cls) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

static gboolean hide_toast_cb(gpointer data) {
    (void)data;
    gtk_widget_hide(G.toast_lbl);
    G.toast_source = 0;
    return G_SOURCE_REMOVE;
}

static void show_toast(const char *msg) {
    gtk_label_set_text(GTK_LABEL(G.toast_lbl), msg);
    gtk_widget_show(G.toast_lbl);
    if (G.toast_source) g_source_remove(G.toast_source);
    G.toast_source = g_timeout_add(4000, hide_toast_cb, NULL);
}

static void position_top_center(int width, int height) {
    GdkDisplay *disp = gdk_display_get_default();
    GdkMonitor *mon = disp ? gdk_display_get_primary_monitor(disp) : NULL;
    if (!mon && disp) mon = gdk_display_get_monitor(disp, 0);
    GdkRectangle area = {0, 0, 1920, 1080};
    if (mon) gdk_monitor_get_workarea(mon, &area);
    int x = area.x + (area.width - width) / 2;
    int y = area.y + TOP_MARGIN;
    gtk_window_resize(GTK_WINDOW(G.window), width, height);
    gtk_window_move(GTK_WINDOW(G.window), x, y);
}

static void toggle_menu(void) {
    G.expanded = !G.expanded;
    GtkStyleContext *ctx = gtk_widget_get_style_context(G.island_box);
    if (G.expanded) {
        gtk_style_context_add_class(ctx, "expanded");
        gtk_label_set_text(GTK_LABEL(G.chevron_lbl), "▴");
        gtk_widget_show_all(G.main_panel);
        if (!G.toast_source) gtk_widget_hide(G.toast_lbl);
        position_top_center(EXPANDED_W, EXPANDED_H);
    } else {
        gtk_style_context_remove_class(ctx, "expanded");
        gtk_label_set_text(GTK_LABEL(G.chevron_lbl), "▾");
        gtk_widget_hide(G.main_panel);
        position_top_center(COLLAPSED_W, COLLAPSED_H);
    }
}

static gboolean on_island_click(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w; (void)data;
    if (ev->button == 1) {
        toggle_menu();
        return TRUE;
    }
    return FALSE;
}

static void on_close_dot_clicked(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    gtk_main_quit();
}

static GtkWidget *make_header(const char *title, const char *subtitle) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *t = gtk_label_new(title);
    GtkWidget *s = gtk_label_new(subtitle);
    gtk_widget_set_halign(t, GTK_ALIGN_START);
    gtk_widget_set_halign(s, GTK_ALIGN_START);
    add_class(t, "page-title");
    add_class(s, "page-subtitle");
    gtk_box_pack_start(GTK_BOX(box), t, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), s, FALSE, FALSE, 0);
    return box;
}

static GtkWidget *make_metric_card(const char *title, GtkWidget **val, GtkWidget **sub, GtkWidget **bar) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    add_class(card, "card");
    GtkWidget *t = gtk_label_new(title);
    gtk_widget_set_halign(t, GTK_ALIGN_START);
    add_class(t, "card-title");
    *val = gtk_label_new("0%");
    gtk_widget_set_halign(*val, GTK_ALIGN_START);
    add_class(*val, "card-value");
    *bar = gtk_progress_bar_new();
    *sub = gtk_label_new("—");
    gtk_widget_set_halign(*sub, GTK_ALIGN_START);
    add_class(*sub, "card-sub");
    gtk_box_pack_start(GTK_BOX(card), t, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), *val, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), *bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), *sub, FALSE, FALSE, 0);
    return card;
}

static void on_simple_action(GtkButton *b, gpointer data) {
    (void)b;
    bool (*fn)(char *, size_t) = (bool (*)(char *, size_t))data;
    char msg[160];
    fn(msg, sizeof(msg));
    show_toast(msg);
}

static GtkWidget *build_home_page(void) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(top), make_header("Home", "Wintoys-style Linux dashboard, score & live telemetry"), TRUE, TRUE, 0);
    G.score_lbl = gtk_label_new("Health Score: 100/100");
    add_class(G.score_lbl, "card");
    gtk_box_pack_end(GTK_BOX(top), G.score_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), top, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);

    gtk_grid_attach(GTK_GRID(grid), make_metric_card("CPU Usage", &G.cpu_val, &G.cpu_sub, &G.cpu_bar), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_metric_card("Memory", &G.ram_val, &G.ram_sub, &G.ram_bar), 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_metric_card("Root Storage", &G.disk_val, &G.disk_sub, &G.disk_bar), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_metric_card("Network I/O", &G.net_val, &G.net_sub, &G.net_bar), 1, 1, 1, 1);
    gtk_box_pack_start(GTK_BOX(page), grid, FALSE, FALSE, 0);

    GtkWidget *spec = gtk_grid_new();
    add_class(spec, "card");
    gtk_grid_set_row_spacing(GTK_GRID(spec), 7);
    gtk_grid_set_column_spacing(GTK_GRID(spec), 12);
    const char *labels[7] = {"OS", "Kernel", "Desktop", "CPU", "GPU", "Host / IP", "Uptime"};
    GtkWidget **targets[7] = {&G.spec_os, &G.spec_kernel, &G.spec_desktop, &G.spec_cpu, &G.spec_gpu, &G.spec_host, &G.spec_uptime};
    for (int i = 0; i < 7; i++) {
        GtkWidget *k = gtk_label_new(labels[i]);
        gtk_widget_set_halign(k, GTK_ALIGN_START);
        add_class(k, "card-title");
        *targets[i] = gtk_label_new("—");
        gtk_widget_set_halign(*targets[i], GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(*targets[i]), PANGO_ELLIPSIZE_END);
        gtk_grid_attach(GTK_GRID(spec), k, (i % 2) * 2, i / 2, 1, 1);
        gtk_grid_attach(GTK_GRID(spec), *targets[i], (i % 2) * 2 + 1, i / 2, 1, 1);
    }
    gtk_box_pack_start(GTK_BOX(page), spec, FALSE, FALSE, 0);

    GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *dns = gtk_button_new_with_label("Flush DNS");
    add_class(dns, "secondary-btn");
    g_signal_connect(dns, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_flush_dns);
    GtkWidget *ram = gtk_button_new_with_label("Drop RAM Caches");
    add_class(ram, "secondary-btn");
    g_signal_connect(ram, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_drop_ram_caches);
    GtkWidget *upd = gtk_button_new_with_label("Check Updates");
    add_class(upd, "primary-btn");
    g_signal_connect(upd, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_check_updates);
    gtk_box_pack_start(GTK_BOX(act), dns, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(act), ram, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(act), upd, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), act, FALSE, FALSE, 0);
    return page;
}

static void render_apps_list(void) {
    gtk_list_store_clear(G.apps_store);
    const char *q = gtk_entry_get_text(GTK_ENTRY(G.apps_search));
    for (int i = 0; i < G.apps_count; i++) {
        if (q && *q && !strcasestr(G.apps[i].name, q) && !strcasestr(G.apps[i].comment, q) && !strcasestr(G.apps[i].source, q)) continue;
        GtkTreeIter iter;
        gtk_list_store_append(G.apps_store, &iter);
        gtk_list_store_set(G.apps_store, &iter,
                           0, G.apps[i].name,
                           1, G.apps[i].source,
                           2, G.apps[i].comment,
                           3, i, -1);
    }
}

static void on_apps_reload(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    G.apps_count = sysinfo_list_apps(G.apps, MAX_APPS);
    render_apps_list();
}

static void on_apps_search_changed(GtkEditable *e, gpointer d) {
    (void)e; (void)d;
    render_apps_list();
}

static int selected_app_index(void) {
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(G.apps_tree));
    GtkTreeModel *model = NULL;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) return -1;
    int idx = -1;
    gtk_tree_model_get(model, &iter, 3, &idx, -1);
    return idx;
}

static void on_app_launch(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    int idx = selected_app_index();
    if (idx < 0 || idx >= G.apps_count) { show_toast("Select an application first."); return; }
    char msg[128];
    sysinfo_launch_app(G.apps[idx].exec_cmd, msg, sizeof(msg));
    show_toast(msg);
}

static void on_app_uninstall(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    int idx = selected_app_index();
    if (idx < 0 || idx >= G.apps_count) { show_toast("Select an application first."); return; }
    char msg[160];
    if (sysinfo_uninstall_app(&G.apps[idx], msg, sizeof(msg))) {
        on_apps_reload(NULL, NULL);
    }
    show_toast(msg);
}

static GtkWidget *build_apps_page(void) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Apps", "Search, launch, and uninstall Linux apps (System, User, Flatpak, Snap)"), FALSE, FALSE, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.apps_search = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(G.apps_search), "Search apps by name or source...");
    g_signal_connect(G.apps_search, "changed", G_CALLBACK(on_apps_search_changed), NULL);
    GtkWidget *ref = gtk_button_new_with_label("Refresh");
    add_class(ref, "secondary-btn");
    g_signal_connect(ref, "clicked", G_CALLBACK(on_apps_reload), NULL);
    GtkWidget *run = gtk_button_new_with_label("Launch");
    add_class(run, "primary-btn");
    g_signal_connect(run, "clicked", G_CALLBACK(on_app_launch), NULL);
    GtkWidget *rem = gtk_button_new_with_label("Uninstall");
    add_class(rem, "danger-btn");
    g_signal_connect(rem, "clicked", G_CALLBACK(on_app_uninstall), NULL);
    gtk_box_pack_start(GTK_BOX(bar), G.apps_search, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), ref, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), run, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), rem, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), bar, FALSE, FALSE, 0);

    G.apps_store = gtk_list_store_new(4, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT);
    G.apps_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(G.apps_store));
    const char *cols[3] = {"Application", "Source", "Description"};
    for (int i = 0; i < 3; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(cols[i], r, "text", i, NULL);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(G.apps_tree), c);
    }
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sw), G.apps_tree);
    gtk_box_pack_start(GTK_BOX(page), sw, TRUE, TRUE, 0);

    G.apps_count = sysinfo_list_apps(G.apps, MAX_APPS);
    render_apps_list();
    return page;
}

static void render_services_list(void) {
    gtk_list_store_clear(G.svc_store);
    const char *q = gtk_entry_get_text(GTK_ENTRY(G.svc_search));
    bool opt_only = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(G.svc_optional_only));
    for (int i = 0; i < G.services_count; i++) {
        if (opt_only && !G.services[i].is_optional) continue;
        if (q && *q && !strcasestr(G.services[i].unit, q) && !strcasestr(G.services[i].description, q)) continue;
        GtkTreeIter iter;
        gtk_list_store_append(G.svc_store, &iter);
        gtk_list_store_set(G.svc_store, &iter,
                           0, G.services[i].unit,
                           1, G.services[i].active,
                           2, G.services[i].is_optional ? "Optional" : "Core",
                           3, G.services[i].description, -1);
    }
}

static void on_svc_reload(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    G.services_count = sysinfo_list_services(G.services, MAX_SERVICES);
    render_services_list();
}

static void on_svc_filter_changed(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    render_services_list();
}

static void on_svc_action(GtkButton *b, gpointer data) {
    (void)b;
    const char *action = (const char *)data;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(G.svc_tree));
    GtkTreeModel *model = NULL;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(sel, &model, &iter)) {
        show_toast("Select a service first.");
        return;
    }
    char *unit = NULL;
    gtk_tree_model_get(model, &iter, 0, &unit, -1);
    char msg[160];
    sysinfo_control_service(unit, action, msg, sizeof(msg));
    g_free(unit);
    show_toast(msg);
    on_svc_reload(NULL, NULL);
}

static GtkWidget *build_services_page(void) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Services", "Inspect systemd units, filter optional background services & control boot state"), FALSE, FALSE, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.svc_search = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(G.svc_search), "Filter systemd units...");
    g_signal_connect(G.svc_search, "changed", G_CALLBACK(on_svc_filter_changed), NULL);
    G.svc_optional_only = gtk_check_button_new_with_label("Optional only");
    g_signal_connect(G.svc_optional_only, "toggled", G_CALLBACK(on_svc_filter_changed), NULL);
    GtkWidget *ref = gtk_button_new_with_label("Refresh");
    add_class(ref, "secondary-btn");
    g_signal_connect(ref, "clicked", G_CALLBACK(on_svc_reload), NULL);
    gtk_box_pack_start(GTK_BOX(bar), G.svc_search, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), G.svc_optional_only, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), ref, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), bar, FALSE, FALSE, 0);

    G.svc_store = gtk_list_store_new(4, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    G.svc_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(G.svc_store));
    const char *cols[4] = {"Service Unit", "State", "Type", "Description"};
    for (int i = 0; i < 4; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(cols[i], r, "text", i, NULL);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(G.svc_tree), c);
    }
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sw), G.svc_tree);
    gtk_box_pack_start(GTK_BOX(page), sw, TRUE, TRUE, 0);

    GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *lbls[5] = {"Start", "Restart", "Stop", "Enable Boot", "Disable Boot"};
    const char *acts[5] = {"start", "restart", "stop", "enable", "disable"};
    const char *clss[5] = {"primary-btn", "secondary-btn", "danger-btn", "secondary-btn", "danger-btn"};
    for (int i = 0; i < 5; i++) {
        GtkWidget *btn = gtk_button_new_with_label(lbls[i]);
        add_class(btn, clss[i]);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_svc_action), (gpointer)acts[i]);
        gtk_box_pack_start(GTK_BOX(act), btn, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(page), act, FALSE, FALSE, 0);

    G.services_count = sysinfo_list_services(G.services, MAX_SERVICES);
    render_services_list();
    return page;
}

static void on_profile_clicked(GtkButton *b, gpointer data) {
    (void)b;
    char msg[128];
    sysinfo_set_power_profile((const char *)data, msg, sizeof(msg));
    show_toast(msg);
}

static void on_gov_clicked(GtkButton *b, gpointer data) {
    (void)b;
    char msg[128], gov[64];
    sysinfo_set_cpu_governor((const char *)data, msg, sizeof(msg));
    sysinfo_get_cpu_governor(gov, sizeof(gov));
    char buf[96];
    snprintf(buf, sizeof(buf), "CPU Governor (Current: %s)", gov);
    gtk_label_set_text(GTK_LABEL(G.gov_lbl), buf);
    show_toast(msg);
}

static void on_swap_changed(GtkRange *r, gpointer d) {
    (void)d;
    char buf[64];
    snprintf(buf, sizeof(buf), "Kernel Swappiness (vm.swappiness): %d", (int)gtk_range_get_value(r));
    gtk_label_set_text(GTK_LABEL(G.swap_lbl), buf);
}

static void on_swap_apply(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    char msg[128];
    sysinfo_set_swappiness((int)gtk_range_get_value(GTK_RANGE(G.swap_scale)), msg, sizeof(msg));
    show_toast(msg);
}

static void on_vfs_changed(GtkRange *r, gpointer d) {
    (void)d;
    char buf[72];
    snprintf(buf, sizeof(buf), "VFS Cache Pressure (vm.vfs_cache_pressure): %d", (int)gtk_range_get_value(r));
    gtk_label_set_text(GTK_LABEL(G.vfs_lbl), buf);
}

static void on_vfs_apply(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    char msg[128];
    sysinfo_set_vfs_cache_pressure((int)gtk_range_get_value(GTK_RANGE(G.vfs_scale)), msg, sizeof(msg));
    show_toast(msg);
}

static void on_startup_toggled(GtkToggleButton *tb, gpointer data) {
    char msg[128];
    sysinfo_toggle_startup((const char *)data, gtk_toggle_button_get_active(tb), msg, sizeof(msg));
    show_toast(msg);
}

static GtkWidget *build_boost_page(void) {
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Boost", "Ultimate Performance, CPU governor, Gaming Mode, VM tuning & Startup"), FALSE, FALSE, 0);

    GtkWidget *pwr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add_class(pwr, "card");
    char cur[32]; sysinfo_get_power_profile(cur, sizeof(cur));
    GtkWidget *pl = gtk_label_new("Power Plan");
    gtk_widget_set_halign(pl, GTK_ALIGN_START);
    add_class(pl, "card-title");
    gtk_box_pack_start(GTK_BOX(pwr), pl, TRUE, TRUE, 0);
    const char *profs[3] = {"power-saver", "balanced", "performance"};
    const char *pnames[3] = {"Power Saver", "Balanced", "Ultimate Performance"};
    for (int i = 0; i < 3; i++) {
        GtkWidget *btn = gtk_button_new_with_label(pnames[i]);
        add_class(btn, strcmp(cur, profs[i]) == 0 ? "primary-btn" : "secondary-btn");
        g_signal_connect(btn, "clicked", G_CALLBACK(on_profile_clicked), (gpointer)profs[i]);
        gtk_box_pack_start(GTK_BOX(pwr), btn, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(page), pwr, FALSE, FALSE, 0);

    GtkWidget *gov = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add_class(gov, "card");
    char cgov[64], gbuf[96];
    sysinfo_get_cpu_governor(cgov, sizeof(cgov));
    snprintf(gbuf, sizeof(gbuf), "CPU Governor (Current: %s) · GameMode: %s", cgov, sysinfo_gamemode_available() ? "Installed" : "Not installed");
    G.gov_lbl = gtk_label_new(gbuf);
    gtk_widget_set_halign(G.gov_lbl, GTK_ALIGN_START);
    add_class(G.gov_lbl, "card-title");
    gtk_box_pack_start(GTK_BOX(gov), G.gov_lbl, TRUE, TRUE, 0);
    const char *govs[3] = {"powersave", "schedutil", "performance"};
    for (int i = 0; i < 3; i++) {
        GtkWidget *btn = gtk_button_new_with_label(govs[i]);
        add_class(btn, "secondary-btn");
        g_signal_connect(btn, "clicked", G_CALLBACK(on_gov_clicked), (gpointer)govs[i]);
        gtk_box_pack_start(GTK_BOX(gov), btn, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(page), gov, FALSE, FALSE, 0);

    /* Virtual Memory (Swappiness + VFS Cache Pressure) */
    GtkWidget *vmcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    add_class(vmcard, "card");
    int sw = sysinfo_get_swappiness();
    char swbuf[64]; snprintf(swbuf, sizeof(swbuf), "Kernel Swappiness (vm.swappiness): %d", sw);
    G.swap_lbl = gtk_label_new(swbuf);
    gtk_widget_set_halign(G.swap_lbl, GTK_ALIGN_START);
    add_class(G.swap_lbl, "card-title");
    GtkWidget *swrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.swap_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_scale_set_draw_value(GTK_SCALE(G.swap_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(G.swap_scale), sw);
    g_signal_connect(G.swap_scale, "value-changed", G_CALLBACK(on_swap_changed), NULL);
    GtkWidget *swapp = gtk_button_new_with_label("Apply");
    add_class(swapp, "primary-btn");
    g_signal_connect(swapp, "clicked", G_CALLBACK(on_swap_apply), NULL);
    gtk_box_pack_start(GTK_BOX(swrow), G.swap_scale, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(swrow), swapp, FALSE, FALSE, 0);

    int vfs = sysinfo_get_vfs_cache_pressure();
    char vbuf[72]; snprintf(vbuf, sizeof(vbuf), "VFS Cache Pressure (vm.vfs_cache_pressure): %d", vfs);
    G.vfs_lbl = gtk_label_new(vbuf);
    gtk_widget_set_halign(G.vfs_lbl, GTK_ALIGN_START);
    add_class(G.vfs_lbl, "card-title");
    GtkWidget *vrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.vfs_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 10, 200, 5);
    gtk_scale_set_draw_value(GTK_SCALE(G.vfs_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(G.vfs_scale), vfs);
    g_signal_connect(G.vfs_scale, "value-changed", G_CALLBACK(on_vfs_changed), NULL);
    GtkWidget *vapp = gtk_button_new_with_label("Apply");
    add_class(vapp, "primary-btn");
    g_signal_connect(vapp, "clicked", G_CALLBACK(on_vfs_apply), NULL);
    gtk_box_pack_start(GTK_BOX(vrow), G.vfs_scale, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vrow), vapp, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(vmcard), G.swap_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vmcard), swrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vmcard), G.vfs_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vmcard), vrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), vmcard, FALSE, FALSE, 0);

    GtkWidget *stcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    add_class(stcard, "card");
    GtkWidget *stl = gtk_label_new("Startup Applications (~/.config/autostart)");
    gtk_widget_set_halign(stl, GTK_ALIGN_START);
    add_class(stl, "card-title");
    gtk_box_pack_start(GTK_BOX(stcard), stl, FALSE, FALSE, 0);
    G.startup_count = sysinfo_list_startup(G.startup, MAX_STARTUP);
    if (G.startup_count == 0) {
        GtkWidget *empty = gtk_label_new("No user autostart entries found.");
        gtk_widget_set_halign(empty, GTK_ALIGN_START);
        add_class(empty, "card-sub");
        gtk_box_pack_start(GTK_BOX(stcard), empty, FALSE, FALSE, 0);
    } else {
        for (int i = 0; i < G.startup_count && i < 8; i++) {
            GtkWidget *cb = gtk_check_button_new_with_label(G.startup[i].name);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cb), G.startup[i].enabled);
            g_signal_connect(cb, "toggled", G_CALLBACK(on_startup_toggled), G.startup[i].path);
            gtk_box_pack_start(GTK_BOX(stcard), cb, FALSE, FALSE, 0);
        }
    }
    gtk_box_pack_start(GTK_BOX(page), stcard, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(scroll), page);
    return scroll;
}

static void refresh_health(void) {
    char sz1[32], sz2[32], b1[96], b2[96], b3[96];
    sysinfo_format_bytes(sysinfo_dir_size(G.trash_dir), sz1, sizeof(sz1));
    sysinfo_format_bytes(sysinfo_dir_size(G.thumb_dir), sz2, sizeof(sz2));
    snprintf(b1, sizeof(b1), "Current size: %s", sz1);
    snprintf(b2, sizeof(b2), "Current size: %s", sz2);
    gtk_label_set_text(GTK_LABEL(G.trash_lbl), b1);
    gtk_label_set_text(GTK_LABEL(G.thumb_lbl), b2);
    int failed = sysinfo_failed_units_count();
    if (failed == 0) snprintf(b3, sizeof(b3), "Systemd Status: All units healthy (0 failed)");
    else snprintf(b3, sizeof(b3), "Systemd Status: %d failed unit(s) detected", failed);
    gtk_label_set_text(GTK_LABEL(G.failed_lbl), b3);
}

static void on_clean_dir_clicked(GtkButton *b, gpointer data) {
    (void)b;
    char msg[128];
    sysinfo_clear_dir((const char *)data, msg, sizeof(msg));
    show_toast(msg);
    refresh_health();
}

static void on_health_rescan(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    refresh_health();
    show_toast("Health scan completed");
}

static GtkWidget *make_clean_card(const char *title, const char *btn_lbl, const char *dir_path, GtkWidget **sub_out) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    add_class(card, "card");
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *t = gtk_label_new(title);
    gtk_widget_set_halign(t, GTK_ALIGN_START);
    add_class(t, "card-title");
    *sub_out = gtk_label_new("Calculating...");
    gtk_widget_set_halign(*sub_out, GTK_ALIGN_START);
    add_class(*sub_out, "card-sub");
    gtk_box_pack_start(GTK_BOX(col), t, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), *sub_out, FALSE, FALSE, 0);
    GtkWidget *btn = gtk_button_new_with_label(btn_lbl);
    add_class(btn, "danger-btn");
    g_signal_connect(btn, "clicked", G_CALLBACK(on_clean_dir_clicked), (gpointer)dir_path);
    gtk_box_pack_start(GTK_BOX(card), col, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(card), btn, FALSE, FALSE, 0);
    return card;
}

static GtkWidget *build_health_page(void) {
    const char *home = getenv("HOME");
    snprintf(G.trash_dir, sizeof(G.trash_dir), "%s/.local/share/Trash/files", home ? home : "");
    snprintf(G.thumb_dir, sizeof(G.thumb_dir), "%s/.cache/thumbnails", home ? home : "");

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Health", "Junk cleaner, SSD TRIM, Package Integrity (SFC), Icon Rebuild & Repair"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), make_clean_card("User Trash", "Empty Trash", G.trash_dir, &G.trash_lbl), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), make_clean_card("Thumbnail Cache", "Clear Thumbnails", G.thumb_dir, &G.thumb_lbl), FALSE, FALSE, 0);

    /* Repair & Maintenance Tools Grid (Wintoys Health equivalents) */
    GtkWidget *repair = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    add_class(repair, "card");
    GtkWidget *rt = gtk_label_new("Repair, TRIM & System Maintenance");
    gtk_widget_set_halign(rt, GTK_ALIGN_START);
    add_class(rt, "card-title");
    gtk_box_pack_start(GTK_BOX(repair), rt, FALSE, FALSE, 0);

    GtkWidget *rgrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(rgrid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(rgrid), 8);
    gtk_grid_set_column_homogeneous(GTK_GRID(rgrid), TRUE);

    struct { const char *lbl; bool (*fn)(char *, size_t); const char *cls; } tools[6] = {
        {"Verify Packages (SFC)", sysinfo_check_pkg_integrity, "primary-btn"},
        {"Optimize SSD (TRIM)", sysinfo_run_fstrim, "primary-btn"},
        {"Vacuum Journal Logs", sysinfo_vacuum_journal, "secondary-btn"},
        {"Clean Package Cache", sysinfo_clean_pkg_cache, "secondary-btn"},
        {"Rebuild Icon Cache", sysinfo_rebuild_icon_cache, "secondary-btn"},
        {"Check System Updates", sysinfo_check_updates, "secondary-btn"},
    };
    for (int i = 0; i < 6; i++) {
        GtkWidget *b = gtk_button_new_with_label(tools[i].lbl);
        add_class(b, tools[i].cls);
        g_signal_connect(b, "clicked", G_CALLBACK(on_simple_action), (gpointer)tools[i].fn);
        gtk_grid_attach(GTK_GRID(rgrid), b, i % 2, i / 2, 1, 1);
    }
    gtk_box_pack_start(GTK_BOX(repair), rgrid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), repair, FALSE, FALSE, 0);

    GtkWidget *diag = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add_class(diag, "card");
    G.failed_lbl = gtk_label_new("Systemd Status: Checking...");
    gtk_widget_set_halign(G.failed_lbl, GTK_ALIGN_START);
    add_class(G.failed_lbl, "card-title");
    GtkWidget *rescan = gtk_button_new_with_label("Re-scan");
    add_class(rescan, "secondary-btn");
    g_signal_connect(rescan, "clicked", G_CALLBACK(on_health_rescan), NULL);
    GtkWidget *dns = gtk_button_new_with_label("Flush DNS");
    add_class(dns, "primary-btn");
    g_signal_connect(dns, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_flush_dns);
    gtk_box_pack_start(GTK_BOX(diag), G.failed_lbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(diag), rescan, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(diag), dns, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), diag, FALSE, FALSE, 0);

    refresh_health();
    gtk_container_add(GTK_CONTAINER(scroll), page);
    return scroll;
}

typedef struct {
    const char *label;
    const char *schema;
    const char *key;
    const char *on_val;
    const char *off_val;
} GSettingBinding;

static GSettingBinding TWEAKS[8] = {
    {"Enable Dark Mode (color-scheme)", "org.gnome.desktop.interface", "color-scheme", "'prefer-dark'", "'default'"},
    {"Show seconds in top bar clock", "org.gnome.desktop.interface", "clock-show-seconds", "true", "false"},
    {"Enable desktop animations", "org.gnome.desktop.interface", "enable-animations", "true", "false"},
    {"Enable Hot Corners", "org.gnome.desktop.interface", "enable-hot-corners", "true", "false"},
    {"Flat Mouse Acceleration (Gaming / Precision)", "org.gnome.desktop.peripherals.mouse", "accel-profile", "'flat'", "'default'"},
    {"Show Hidden Files in File Manager", "org.gtk.Settings.FileChooser", "show-hidden", "true", "false"},
    {"Remember recent files (Privacy)", "org.gnome.desktop.privacy", "remember-recent-files", "true", "false"},
    {"Send technical crash telemetry (Privacy)", "org.gnome.desktop.privacy", "report-technical-problems", "true", "false"},
};

static void on_tweak_toggled(GtkToggleButton *tb, gpointer data) {
    GSettingBinding *b = (GSettingBinding *)data;
    char msg[128];
    sysinfo_gsettings_set(b->schema, b->key, gtk_toggle_button_get_active(tb) ? b->on_val : b->off_val, msg, sizeof(msg));
    show_toast(msg);
}

static GtkWidget *build_tweaks_page(void) {
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Tweaks", "Desktop personalization, privacy, telemetry & configuration profiles"), FALSE, FALSE, 0);

    GtkWidget *desk = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    add_class(desk, "card");
    GtkWidget *dt = gtk_label_new("Desktop, Gaming Input & Privacy (GNOME / GTK)");
    gtk_widget_set_halign(dt, GTK_ALIGN_START);
    add_class(dt, "card-title");
    gtk_box_pack_start(GTK_BOX(desk), dt, FALSE, FALSE, 0);

    for (int i = 0; i < 8; i++) {
        GtkWidget *cb = gtk_check_button_new_with_label(TWEAKS[i].label);
        char cur[64] = {0};
        if (sysinfo_gsettings_get(TWEAKS[i].schema, TWEAKS[i].key, cur, sizeof(cur))) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(cb), strcmp(cur, TWEAKS[i].on_val) == 0);
        }
        g_signal_connect(cb, "toggled", G_CALLBACK(on_tweak_toggled), &TWEAKS[i]);
        gtk_box_pack_start(GTK_BOX(desk), cb, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(page), desk, FALSE, FALSE, 0);

    /* Wintoys Configuration Mode (Profiles) */
    GtkWidget *prof = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add_class(prof, "card");
    GtkWidget *pl = gtk_label_new("Configuration Profile (~/.config/lintoys/profile.conf)");
    gtk_widget_set_halign(pl, GTK_ALIGN_START);
    add_class(pl, "card-title");
    GtkWidget *exp_btn = gtk_button_new_with_label("Export Profile");
    add_class(exp_btn, "primary-btn");
    g_signal_connect(exp_btn, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_export_profile);
    GtkWidget *imp_btn = gtk_button_new_with_label("Restore Profile");
    add_class(imp_btn, "secondary-btn");
    g_signal_connect(imp_btn, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_import_profile);
    gtk_box_pack_start(GTK_BOX(prof), pl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(prof), exp_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(prof), imp_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), prof, FALSE, FALSE, 0);

    GtkWidget *sec = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    add_class(sec, "card");
    GtkWidget *st = gtk_label_new("Security & Firewall");
    gtk_widget_set_halign(st, GTK_ALIGN_START);
    add_class(st, "card-title");
    char fw[128];
    sysinfo_firewall_status(fw, sizeof(fw));
    GtkWidget *fwl = gtk_label_new(fw);
    gtk_widget_set_halign(fwl, GTK_ALIGN_START);
    add_class(fwl, "card-sub");
    gtk_box_pack_start(GTK_BOX(sec), st, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sec), fwl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), sec, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(scroll), page);
    return scroll;
}

static void select_tab(int idx) {
    const char *names[6] = {"home", "apps", "services", "boost", "health", "tweaks"};
    gtk_stack_set_visible_child_name(GTK_STACK(G.stack), names[idx]);
    for (int i = 0; i < 6; i++) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(G.nav_btns[i]);
        if (i == idx) gtk_style_context_add_class(ctx, "active");
        else gtk_style_context_remove_class(ctx, "active");
    }
}

static void on_nav_clicked(GtkButton *b, gpointer data) {
    (void)b;
    select_tab(GPOINTER_TO_INT(data));
}

static gboolean refresh_stats_cb(gpointer data) {
    (void)data;
    SystemStats st;
    sysinfo_snapshot(&st);

    char buf[192];
    snprintf(buf, sizeof(buf), "CPU %.0f%% · RAM %.0f%%", st.cpu_percent, st.ram_percent);
    gtk_label_set_text(GTK_LABEL(G.telemetry_lbl), buf);

    snprintf(buf, sizeof(buf), "Health Score: %d/100", st.health_score);
    gtk_label_set_text(GTK_LABEL(G.score_lbl), buf);

    snprintf(buf, sizeof(buf), "%.0f%%", st.cpu_percent);
    gtk_label_set_text(GTK_LABEL(G.cpu_val), buf);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(G.cpu_bar), st.cpu_percent / 100.0);
    if (st.has_temp) snprintf(buf, sizeof(buf), "%d threads · %.1f°C", st.cpu_cores, st.cpu_temp_c);
    else snprintf(buf, sizeof(buf), "%d threads", st.cpu_cores);
    gtk_label_set_text(GTK_LABEL(G.cpu_sub), buf);

    snprintf(buf, sizeof(buf), "%.0f%%", st.ram_percent);
    gtk_label_set_text(GTK_LABEL(G.ram_val), buf);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(G.ram_bar), st.ram_percent / 100.0);
    snprintf(buf, sizeof(buf), "%.1f / %.1f GB (Swap %.1f GB)", st.ram_used_gb, st.ram_total_gb, st.swap_used_gb);
    gtk_label_set_text(GTK_LABEL(G.ram_sub), buf);

    snprintf(buf, sizeof(buf), "%.0f%%", st.disk_percent);
    gtk_label_set_text(GTK_LABEL(G.disk_val), buf);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(G.disk_bar), st.disk_percent / 100.0);
    snprintf(buf, sizeof(buf), "%.1f / %.1f GB used", st.disk_used_gb, st.disk_total_gb);
    gtk_label_set_text(GTK_LABEL(G.disk_sub), buf);

    snprintf(buf, sizeof(buf), "↓ %.0f KB/s", st.net_rx_kbs);
    gtk_label_set_text(GTK_LABEL(G.net_val), buf);
    double net_frac = (st.net_rx_kbs + st.net_tx_kbs) / 2000.0;
    if (net_frac > 1.0) net_frac = 1.0;
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(G.net_bar), net_frac);
    snprintf(buf, sizeof(buf), "↑ %.0f KB/s", st.net_tx_kbs);
    gtk_label_set_text(GTK_LABEL(G.net_sub), buf);

    gtk_label_set_text(GTK_LABEL(G.spec_os), st.os_name);
    gtk_label_set_text(GTK_LABEL(G.spec_kernel), st.kernel);
    gtk_label_set_text(GTK_LABEL(G.spec_desktop), st.desktop_env);
    gtk_label_set_text(GTK_LABEL(G.spec_cpu), st.cpu_model);
    gtk_label_set_text(GTK_LABEL(G.spec_gpu), st.gpu_model);
    snprintf(buf, sizeof(buf), "%s (%s)", st.hostname, st.ip_address);
    gtk_label_set_text(GTK_LABEL(G.spec_host), buf);
    if (st.has_battery) snprintf(buf, sizeof(buf), "%s · Bat %d%%%s", st.uptime_str, st.battery_percent, st.battery_charging ? " ⚡" : "");
    else snprintf(buf, sizeof(buf), "%s", st.uptime_str);
    gtk_label_set_text(GTK_LABEL(G.spec_uptime), buf);

    return G_SOURCE_CONTINUE;
}

int main(int argc, char **argv) {
    bool start_expanded = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--expanded") == 0) start_expanded = true;
        if (strcmp(argv[i], "--version") == 0) {
            printf("LinToys 1.1.0 (Pure C / GTK3)\n");
            return 0;
        }
    }

    gtk_init(&argc, &argv);
    sysinfo_init();

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, LINTOYS_CSS, -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                              GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    G.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(G.window), "LinToys");
    gtk_window_set_decorated(GTK_WINDOW(G.window), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(G.window), TRUE);
    gtk_window_stick(GTK_WINDOW(G.window));
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(G.window), TRUE);
    gtk_widget_set_app_paintable(G.window, TRUE);

    GdkScreen *scr = gtk_widget_get_screen(G.window);
    GdkVisual *vis = gdk_screen_get_rgba_visual(scr);
    if (vis) gtk_widget_set_visual(G.window, vis);

    g_signal_connect(G.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(G.window), root);

    /* Top Dynamic Island Pill */
    G.island_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(G.island_box, "island-pill");
    gtk_widget_set_size_request(G.island_box, COLLAPSED_W, COLLAPSED_H);

    GtkWidget *click_area = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(click_area), FALSE);
    g_signal_connect(click_area, "button-press-event", G_CALLBACK(on_island_click), NULL);

    GtkWidget *island_inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *brand = gtk_label_new("◆ LinToys");
    gtk_widget_set_name(brand, "island-brand");
    G.telemetry_lbl = gtk_label_new("CPU 0% · RAM 0%");
    gtk_widget_set_name(G.telemetry_lbl, "island-telemetry");
    G.chevron_lbl = gtk_label_new("▾");
    gtk_widget_set_name(G.chevron_lbl, "island-chevron");

    gtk_box_pack_start(GTK_BOX(island_inner), brand, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(island_inner), G.telemetry_lbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(island_inner), G.chevron_lbl, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(click_area), island_inner);

    /* Signature Red Circle Close Button on the Dynamic Island */
    GtkWidget *close_dot = gtk_button_new_with_label("×");
    gtk_widget_set_name(close_dot, "red-close-dot");
    gtk_widget_set_tooltip_text(close_dot, "Close LinToys");
    gtk_widget_set_valign(close_dot, GTK_ALIGN_CENTER);
    g_signal_connect(close_dot, "clicked", G_CALLBACK(on_close_dot_clicked), NULL);

    gtk_box_pack_start(GTK_BOX(G.island_box), click_area, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(G.island_box), close_dot, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), G.island_box, FALSE, FALSE, 0);

    /* Expandable Wintoys-style panel */
    G.main_panel = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(G.main_panel, "main-panel");

    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(sidebar, "sidebar");
    gtk_widget_set_size_request(sidebar, 180, -1);

    const char *nav_labels[6] = {"⌂  Home", "⊞  Apps", "⚙  Services", "⚡  Boost", "♥  Health", "✦  Tweaks"};
    for (int i = 0; i < 6; i++) {
        G.nav_btns[i] = gtk_button_new_with_label(nav_labels[i]);
        gtk_widget_set_halign(G.nav_btns[i], GTK_ALIGN_FILL);
        add_class(G.nav_btns[i], "nav-btn");
        g_signal_connect(G.nav_btns[i], "clicked", G_CALLBACK(on_nav_clicked), GINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(sidebar), G.nav_btns[i], FALSE, FALSE, 0);
    }
    GtkWidget *hint = gtk_label_new("Click island to collapse\nRed circle to exit");
    add_class(hint, "card-sub");
    gtk_label_set_justify(GTK_LABEL(hint), GTK_JUSTIFY_CENTER);
    gtk_box_pack_end(GTK_BOX(sidebar), hint, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(G.main_panel), sidebar, FALSE, FALSE, 0);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    G.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(G.stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_add_named(GTK_STACK(G.stack), build_home_page(), "home");
    gtk_stack_add_named(GTK_STACK(G.stack), build_apps_page(), "apps");
    gtk_stack_add_named(GTK_STACK(G.stack), build_services_page(), "services");
    gtk_stack_add_named(GTK_STACK(G.stack), build_boost_page(), "boost");
    gtk_stack_add_named(GTK_STACK(G.stack), build_health_page(), "health");
    gtk_stack_add_named(GTK_STACK(G.stack), build_tweaks_page(), "tweaks");
    gtk_box_pack_start(GTK_BOX(right), G.stack, TRUE, TRUE, 0);

    G.toast_lbl = gtk_label_new("");
    gtk_widget_set_name(G.toast_lbl, "toast-label");
    gtk_widget_set_halign(G.toast_lbl, GTK_ALIGN_START);
    gtk_widget_set_margin_start(G.toast_lbl, 18);
    gtk_widget_set_margin_bottom(G.toast_lbl, 10);
    gtk_box_pack_start(GTK_BOX(right), G.toast_lbl, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(G.main_panel), right, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), G.main_panel, TRUE, TRUE, 0);

    select_tab(0);
    refresh_stats_cb(NULL);
    g_timeout_add(1500, refresh_stats_cb, NULL);

    gtk_widget_show_all(G.window);
    gtk_widget_hide(G.main_panel);
    gtk_widget_hide(G.toast_lbl);
    position_top_center(COLLAPSED_W, COLLAPSED_H);

    if (start_expanded) toggle_menu();

    gtk_main();
    return 0;
}
