#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "icons.h"
#include "style.h"
#include "sysinfo.h"
#include "yt_engine.h"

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
    GtkWidget *chevron_img;
    GtkWidget *main_panel;
    GtkWidget *stack;
    GtkWidget *toast_lbl;
    GtkWidget *nav_btns[9];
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

    /* Editor */
    GtkWidget *ed_path;
    GtkWidget *ed_text;

    /* Media & YouTube */
    GtkWidget *vol_lbl;
    GtkWidget *vol_scale;
    GtkWidget *yt_url;
    GtkWidget *yt_client;
    GtkListStore *yt_store;
    GtkWidget *yt_tree;
    YtVideoItem yt_items[16];
    int yt_count;
    char yt_last_id[32];
    char yt_last_title[192];

    /* Games */
    GtkWidget *ttt_btns[9];
    GtkWidget *ttt_status;
    char ttt_board[9];
    bool ttt_over;
    GtkWidget *guess_entry;
    GtkWidget *guess_status;
    int guess_target;
    int guess_tries;
    GtkWidget *react_btn;
    GtkWidget *react_status;
    int react_state; /* 0=idle, 1=waiting, 2=go */
    gint64 react_go_us;
    guint react_timer;
} AppState;

static AppState G;

static void add_class(GtkWidget *w, const char *cls) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), cls);
}

static GdkPixbuf *svg_to_pixbuf(const char *svg, int size) {
    GdkPixbufLoader *loader = gdk_pixbuf_loader_new_with_type("svg", NULL);
    if (!loader) return NULL;
    gdk_pixbuf_loader_set_size(loader, size, size);
    gdk_pixbuf_loader_write(loader, (const guchar *)svg, strlen(svg), NULL);
    gdk_pixbuf_loader_close(loader, NULL);
    GdkPixbuf *pb = gdk_pixbuf_loader_get_pixbuf(loader);
    if (pb) g_object_ref(pb);
    g_object_unref(loader);
    return pb;
}

static GtkWidget *make_svg_image(const char *svg, int size) {
    GdkPixbuf *pb = svg_to_pixbuf(svg, size);
    if (!pb) return gtk_image_new();
    GtkWidget *img = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);
    return img;
}

static GtkWidget *make_icon_button(const char *svg, const char *label, const char *cls) {
    GtkWidget *btn = gtk_button_new();
    if (cls) add_class(btn, cls);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(box), make_svg_image(svg, 15), FALSE, FALSE, 0);
    if (label && *label) {
        GtkWidget *lbl = gtk_label_new(label);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(box), lbl, TRUE, TRUE, 0);
    }
    gtk_container_add(GTK_CONTAINER(btn), box);
    return btn;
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
    GdkPixbuf *pb = svg_to_pixbuf(G.expanded ? SVG_CHEVRON_UP : SVG_CHEVRON_DOWN, 14);
    if (pb) {
        gtk_image_set_from_pixbuf(GTK_IMAGE(G.chevron_img), pb);
        g_object_unref(pb);
    }
    if (G.expanded) {
        gtk_style_context_add_class(ctx, "expanded");
        gtk_widget_show_all(G.main_panel);
        if (!G.toast_source) gtk_widget_hide(G.toast_lbl);
        position_top_center(EXPANDED_W, EXPANDED_H);
    } else {
        gtk_style_context_remove_class(ctx, "expanded");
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
    char dummy[64];
    sysinfo_youtube_stop(dummy, sizeof(dummy));
    gtk_main_quit();
}

static GtkWidget *make_header(const char *title) {
    GtkWidget *t = gtk_label_new(title);
    gtk_widget_set_halign(t, GTK_ALIGN_START);
    add_class(t, "page-title");
    return t;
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
    gtk_box_pack_start(GTK_BOX(top), make_header("Home"), TRUE, TRUE, 0);
    G.score_lbl = gtk_label_new("Score: 100/100");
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
    gtk_box_pack_start(GTK_BOX(page), make_header("Apps"), FALSE, FALSE, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.apps_search = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(G.apps_search), "Filter apps");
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
    gtk_box_pack_start(GTK_BOX(page), make_header("Services"), FALSE, FALSE, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.svc_search = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(G.svc_search), "Filter units");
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
    gtk_box_pack_start(GTK_BOX(page), make_header("Boost"), FALSE, FALSE, 0);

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
    gtk_box_pack_start(GTK_BOX(page), make_header("Health"), FALSE, FALSE, 0);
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
    gtk_box_pack_start(GTK_BOX(page), make_header("Tweaks"), FALSE, FALSE, 0);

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
    const char *names[9] = {"home", "apps", "services", "boost", "health", "tweaks", "editor", "media", "games"};
    gtk_stack_set_visible_child_name(GTK_STACK(G.stack), names[idx]);
    for (int i = 0; i < 9; i++) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(G.nav_btns[i]);
        if (i == idx) gtk_style_context_add_class(ctx, "active");
        else gtk_style_context_remove_class(ctx, "active");
    }
}

/* ==================== Editor Page ==================== */

static void on_ed_open(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    const char *p = gtk_entry_get_text(GTK_ENTRY(G.ed_path));
    char msg[160];
    char *txt = sysinfo_read_file(p, msg, sizeof(msg));
    if (txt) {
        GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(G.ed_text));
        gtk_text_buffer_set_text(buf, txt, -1);
        free(txt);
    }
    show_toast(msg);
}

static void on_ed_save(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    const char *p = gtk_entry_get_text(GTK_ENTRY(G.ed_path));
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(G.ed_text));
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(buf, &s, &e);
    char *txt = gtk_text_buffer_get_text(buf, &s, &e, FALSE);
    char msg[160];
    sysinfo_write_file(p, txt, msg, sizeof(msg));
    g_free(txt);
    show_toast(msg);
}

static GtkWidget *build_editor_page(void) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Editor"), FALSE, FALSE, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.ed_path = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(G.ed_path), "/tmp/lintoys_note.txt");
    GtkWidget *open_b = gtk_button_new_with_label("Open");
    add_class(open_b, "secondary-btn");
    g_signal_connect(open_b, "clicked", G_CALLBACK(on_ed_open), NULL);
    GtkWidget *save_b = gtk_button_new_with_label("Save");
    add_class(save_b, "primary-btn");
    g_signal_connect(save_b, "clicked", G_CALLBACK(on_ed_save), NULL);
    gtk_box_pack_start(GTK_BOX(bar), G.ed_path, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), open_b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), save_b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), bar, FALSE, FALSE, 0);

    G.ed_text = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(G.ed_text), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(G.ed_text), GTK_WRAP_WORD_CHAR);
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sw), G.ed_text);
    gtk_box_pack_start(GTK_BOX(page), sw, TRUE, TRUE, 0);
    return page;
}

/* ==================== Media & YouTube Client Page ==================== */

static void sync_vol_ui(int v) {
    char buf[48];
    snprintf(buf, sizeof(buf), "Master Volume: %d%%", v);
    gtk_label_set_text(GTK_LABEL(G.vol_lbl), buf);
    gtk_range_set_value(GTK_RANGE(G.vol_scale), v);
}

static void on_vol_delta(GtkButton *b, gpointer d) {
    (void)b;
    char msg[128];
    sysinfo_adjust_volume(GPOINTER_TO_INT(d), msg, sizeof(msg));
    sync_vol_ui(sysinfo_get_volume());
    show_toast(msg);
}

static void on_vol_apply(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    char msg[128];
    int v = (int)gtk_range_get_value(GTK_RANGE(G.vol_scale));
    sysinfo_set_volume(v, msg, sizeof(msg));
    sync_vol_ui(v);
    show_toast(msg);
}

static void render_yt_items(void) {
    gtk_list_store_clear(G.yt_store);
    for (int i = 0; i < G.yt_count; i++) {
        GtkTreeIter iter;
        gtk_list_store_append(G.yt_store, &iter);
        gtk_list_store_set(G.yt_store, &iter,
                           0, G.yt_items[i].title,
                           1, G.yt_items[i].channel,
                           2, G.yt_items[i].duration,
                           3, i, -1);
    }
}

static int selected_yt_idx(void) {
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(G.yt_tree));
    GtkTreeModel *m = NULL;
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(sel, &m, &iter)) return -1;
    int idx = -1;
    gtk_tree_model_get(m, &iter, 3, &idx, -1);
    return idx;
}

static void on_yt_search_clicked(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    const char *q = gtk_entry_get_text(GTK_ENTRY(G.yt_url));
    if (!q || !*q) { show_toast("Enter a search query first."); return; }
    show_toast("Searching YouTube...");
    while (gtk_events_pending()) gtk_main_iteration();
    G.yt_count = yt_engine_search(q, G.yt_items, 12);
    render_yt_items();
    char msg[96];
    snprintf(msg, sizeof(msg), "Found %d video(s) for '%s'", G.yt_count, q);
    show_toast(msg);
}

static void on_yt_home_clicked(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    show_toast("Loading YouTube Home Feed...");
    while (gtk_events_pending()) gtk_main_iteration();
    G.yt_count = yt_engine_home_feed(G.yt_items, 12);
    render_yt_items();
    char msg[64];
    snprintf(msg, sizeof(msg), "Home Feed loaded (%d videos)", G.yt_count);
    show_toast(msg);
}

static void on_yt_rec_clicked(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    int idx = selected_yt_idx();
    const char *id = (idx >= 0 && idx < G.yt_count) ? G.yt_items[idx].id : G.yt_last_id;
    const char *title = (idx >= 0 && idx < G.yt_count) ? G.yt_items[idx].title : G.yt_last_title;
    show_toast("Loading Recommended videos...");
    while (gtk_events_pending()) gtk_main_iteration();
    G.yt_count = yt_engine_recommended(id, title, G.yt_items, 12);
    render_yt_items();
    char msg[64];
    snprintf(msg, sizeof(msg), "Loaded %d recommended video(s)", G.yt_count);
    show_toast(msg);
}

static void on_yt_play_clicked(GtkButton *b, gpointer d) {
    (void)b;
    bool audio_only = GPOINTER_TO_INT(d) != 0;
    int idx = selected_yt_idx();
    const char *target = gtk_entry_get_text(GTK_ENTRY(G.yt_url));
    if (idx >= 0 && idx < G.yt_count) {
        target = G.yt_items[idx].id;
        snprintf(G.yt_last_id, sizeof(G.yt_last_id), "%s", G.yt_items[idx].id);
        snprintf(G.yt_last_title, sizeof(G.yt_last_title), "%s", G.yt_items[idx].title);
    }
    char *client = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(G.yt_client));
    char msg[160];
    sysinfo_youtube_play(target, client ? client : "android", audio_only, msg, sizeof(msg));
    if (client) g_free(client);
    show_toast(msg);
}

static void on_yt_stop_clicked(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    char msg[128];
    sysinfo_youtube_stop(msg, sizeof(msg));
    show_toast(msg);
}

static GtkWidget *build_media_page(void) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Media"), FALSE, FALSE, 0);

    GtkWidget *vcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    add_class(vcard, "card");
    int cur_v = sysinfo_get_volume();
    char vbuf[48]; snprintf(vbuf, sizeof(vbuf), "Master Volume: %d%%", cur_v);
    G.vol_lbl = gtk_label_new(vbuf);
    gtk_widget_set_halign(G.vol_lbl, GTK_ALIGN_START);
    add_class(G.vol_lbl, "card-title");
    G.vol_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_scale_set_draw_value(GTK_SCALE(G.vol_scale), FALSE);
    gtk_range_set_value(GTK_RANGE(G.vol_scale), cur_v);

    GtkWidget *vrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b_dn = gtk_button_new_with_label("Vol -10%"); add_class(b_dn, "secondary-btn");
    GtkWidget *b_up = gtk_button_new_with_label("Vol +10%"); add_class(b_up, "secondary-btn");
    GtkWidget *b_mt = gtk_button_new_with_label("Mute / Unmute"); add_class(b_mt, "danger-btn");
    GtkWidget *b_ap = gtk_button_new_with_label("Set Slider"); add_class(b_ap, "primary-btn");
    g_signal_connect(b_dn, "clicked", G_CALLBACK(on_vol_delta), GINT_TO_POINTER(-10));
    g_signal_connect(b_up, "clicked", G_CALLBACK(on_vol_delta), GINT_TO_POINTER(10));
    g_signal_connect(b_mt, "clicked", G_CALLBACK(on_simple_action), (gpointer)sysinfo_toggle_mute);
    g_signal_connect(b_ap, "clicked", G_CALLBACK(on_vol_apply), NULL);
    gtk_box_pack_start(GTK_BOX(vrow), b_dn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vrow), b_up, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vrow), b_mt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vrow), b_ap, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vcard), G.vol_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vcard), G.vol_scale, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vcard), vrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), vcard, FALSE, FALSE, 0);

    GtkWidget *ycard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    add_class(ycard, "card");
    GtkWidget *yt = gtk_label_new("YouTube");
    gtk_widget_set_halign(yt, GTK_ALIGN_START);
    add_class(yt, "card-title");
    GtkWidget *yrow1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.yt_url = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(G.yt_url), "Search or URL");
    G.yt_client = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(G.yt_client), "android");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(G.yt_client), "ios");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(G.yt_client), "web");
    gtk_combo_box_set_active(GTK_COMBO_BOX(G.yt_client), 0);
    gtk_box_pack_start(GTK_BOX(yrow1), G.yt_url, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(yrow1), G.yt_client, FALSE, FALSE, 0);

    GtkWidget *yrow2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *b_src = make_icon_button(SVG_SEARCH, "Search", "primary-btn");
    GtkWidget *b_hom = make_icon_button(SVG_HOME, "Home", "secondary-btn");
    GtkWidget *b_rec = make_icon_button(SVG_RELATED, "Related", "secondary-btn");
    GtkWidget *b_vid = make_icon_button(SVG_MEDIA, "Video", "primary-btn");
    GtkWidget *b_aud = make_icon_button(SVG_MUSIC, "Music", "secondary-btn");
    GtkWidget *b_stp = make_icon_button(SVG_STOP, "Stop", "danger-btn");
    g_signal_connect(b_src, "clicked", G_CALLBACK(on_yt_search_clicked), NULL);
    g_signal_connect(b_hom, "clicked", G_CALLBACK(on_yt_home_clicked), NULL);
    g_signal_connect(b_rec, "clicked", G_CALLBACK(on_yt_rec_clicked), NULL);
    g_signal_connect(b_vid, "clicked", G_CALLBACK(on_yt_play_clicked), GINT_TO_POINTER(0));
    g_signal_connect(b_aud, "clicked", G_CALLBACK(on_yt_play_clicked), GINT_TO_POINTER(1));
    g_signal_connect(b_stp, "clicked", G_CALLBACK(on_yt_stop_clicked), NULL);
    gtk_box_pack_start(GTK_BOX(yrow2), b_src, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(yrow2), b_hom, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(yrow2), b_rec, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(yrow2), b_vid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(yrow2), b_aud, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(yrow2), b_stp, FALSE, FALSE, 0);

    G.yt_store = gtk_list_store_new(4, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT);
    G.yt_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(G.yt_store));
    const char *ycols[3] = {"Video Title", "Channel", "Duration"};
    for (int i = 0; i < 3; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *c = gtk_tree_view_column_new_with_attributes(ycols[i], r, "text", i, NULL);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_append_column(GTK_TREE_VIEW(G.yt_tree), c);
    }
    GtkWidget *ysw = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(ysw), G.yt_tree);

    gtk_box_pack_start(GTK_BOX(ycard), yt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ycard), yrow1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ycard), yrow2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ycard), ysw, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(page), ycard, TRUE, TRUE, 0);
    return page;
}

/* ==================== Built-in Mini Games Page ==================== */

static char ttt_winner(void) {
    static const int lines[8][3] = {
        {0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}
    };
    for (int i = 0; i < 8; i++) {
        char a = G.ttt_board[lines[i][0]];
        if (a && a == G.ttt_board[lines[i][1]] && a == G.ttt_board[lines[i][2]]) return a;
    }
    return 0;
}

static void ttt_reset(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    memset(G.ttt_board, 0, sizeof(G.ttt_board));
    G.ttt_over = false;
    for (int i = 0; i < 9; i++) gtk_button_set_label(GTK_BUTTON(G.ttt_btns[i]), " ");
    gtk_label_set_text(GTK_LABEL(G.ttt_status), "Your turn (X)");
}

static void on_ttt_cell(GtkButton *b, gpointer d) {
    (void)b;
    int idx = GPOINTER_TO_INT(d);
    if (G.ttt_over || G.ttt_board[idx]) return;
    G.ttt_board[idx] = 'X';
    gtk_button_set_label(GTK_BUTTON(G.ttt_btns[idx]), "X");
    if (ttt_winner() == 'X') { G.ttt_over = true; gtk_label_set_text(GTK_LABEL(G.ttt_status), "You Win"); return; }

    int empty[9], ec = 0;
    for (int i = 0; i < 9; i++) if (!G.ttt_board[i]) empty[ec++] = i;
    if (ec == 0) { G.ttt_over = true; gtk_label_set_text(GTK_LABEL(G.ttt_status), "Draw!"); return; }
    int cpu = empty[rand() % ec];
    G.ttt_board[cpu] = 'O';
    gtk_button_set_label(GTK_BUTTON(G.ttt_btns[cpu]), "O");
    if (ttt_winner() == 'O') { G.ttt_over = true; gtk_label_set_text(GTK_LABEL(G.ttt_status), "CPU Wins!"); }
}

static void on_guess_submit(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    int val = atoi(gtk_entry_get_text(GTK_ENTRY(G.guess_entry)));
    if (val < 1 || val > 100) { gtk_label_set_text(GTK_LABEL(G.guess_status), "Enter a number between 1 and 100"); return; }
    G.guess_tries++;
    char buf[96];
    if (val == G.guess_target) {
        snprintf(buf, sizeof(buf), "Correct! %d in %d tries! New number ready.", val, G.guess_tries);
        G.guess_target = (rand() % 100) + 1;
        G.guess_tries = 0;
    } else if (val < G.guess_target) {
        snprintf(buf, sizeof(buf), "Higher (Tries: %d)", G.guess_tries);
    } else {
        snprintf(buf, sizeof(buf), "Lower (Tries: %d)", G.guess_tries);
    }
    gtk_label_set_text(GTK_LABEL(G.guess_status), buf);
}

static gboolean react_go_cb(gpointer d) {
    (void)d;
    G.react_timer = 0;
    G.react_state = 2;
    G.react_go_us = g_get_monotonic_time();
    gtk_button_set_label(GTK_BUTTON(G.react_btn), "CLICK NOW");
    gtk_label_set_text(GTK_LABEL(G.react_status), "GO");
    return G_SOURCE_REMOVE;
}

static void on_react_click(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (G.react_state == 0) {
        G.react_state = 1;
        gtk_button_set_label(GTK_BUTTON(G.react_btn), "Wait...");
        gtk_label_set_text(GTK_LABEL(G.react_status), "Ready...");
        G.react_timer = g_timeout_add(1200 + (rand() % 1800), react_go_cb, NULL);
    } else if (G.react_state == 1) {
        if (G.react_timer) { g_source_remove(G.react_timer); G.react_timer = 0; }
        G.react_state = 0;
        gtk_button_set_label(GTK_BUTTON(G.react_btn), "Start");
        gtk_label_set_text(GTK_LABEL(G.react_status), "Too early");
    } else {
        gint64 ms = (g_get_monotonic_time() - G.react_go_us) / 1000;
        char buf[64];
        snprintf(buf, sizeof(buf), "%ld ms", (long)ms);
        G.react_state = 0;
        gtk_button_set_label(GTK_BUTTON(G.react_btn), "Retry");
        gtk_label_set_text(GTK_LABEL(G.react_status), buf);
    }
}

static GtkWidget *build_games_page(void) {
    srand((unsigned int)g_get_real_time());
    G.guess_target = (rand() % 100) + 1;
    G.guess_tries = 0;
    G.react_state = 0;

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(page), 18);
    gtk_box_pack_start(GTK_BOX(page), make_header("Games"), FALSE, FALSE, 0);

    /* XOX */
    GtkWidget *tcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    add_class(tcard, "card");
    GtkWidget *th = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.ttt_status = gtk_label_new("Tic-Tac-Toe (XOX) — Your turn (X)");
    gtk_widget_set_halign(G.ttt_status, GTK_ALIGN_START);
    add_class(G.ttt_status, "card-title");
    GtkWidget *tres = gtk_button_new_with_label("Reset");
    add_class(tres, "secondary-btn");
    g_signal_connect(tres, "clicked", G_CALLBACK(ttt_reset), NULL);
    gtk_box_pack_start(GTK_BOX(th), G.ttt_status, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(th), tres, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tcard), th, FALSE, FALSE, 0);

    GtkWidget *tgrid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(tgrid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(tgrid), 6);
    for (int i = 0; i < 9; i++) {
        G.ttt_btns[i] = gtk_button_new_with_label(" ");
        gtk_widget_set_size_request(G.ttt_btns[i], 54, 42);
        add_class(G.ttt_btns[i], "secondary-btn");
        g_signal_connect(G.ttt_btns[i], "clicked", G_CALLBACK(on_ttt_cell), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(tgrid), G.ttt_btns[i], i % 3, i / 3, 1, 1);
    }
    gtk_box_pack_start(GTK_BOX(tcard), tgrid, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), tcard, FALSE, FALSE, 0);

    /* Number Guess */
    GtkWidget *gcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    add_class(gcard, "card");
    G.guess_status = gtk_label_new("Number Guess (1–100): Take a guess!");
    gtk_widget_set_halign(G.guess_status, GTK_ALIGN_START);
    add_class(G.guess_status, "card-title");
    GtkWidget *grow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    G.guess_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(G.guess_entry), "1 - 100");
    GtkWidget *gbtn = gtk_button_new_with_label("Guess");
    add_class(gbtn, "primary-btn");
    g_signal_connect(gbtn, "clicked", G_CALLBACK(on_guess_submit), NULL);
    gtk_box_pack_start(GTK_BOX(grow), G.guess_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(grow), gbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gcard), G.guess_status, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gcard), grow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), gcard, FALSE, FALSE, 0);

    /* Reaction Timer */
    GtkWidget *rcard = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    add_class(rcard, "card");
    G.react_status = gtk_label_new("Reaction Speed Test — Click Start");
    gtk_widget_set_halign(G.react_status, GTK_ALIGN_START);
    add_class(G.react_status, "card-title");
    G.react_btn = gtk_button_new_with_label("Start Reaction Test");
    add_class(G.react_btn, "primary-btn");
    g_signal_connect(G.react_btn, "clicked", G_CALLBACK(on_react_click), NULL);
    gtk_box_pack_start(GTK_BOX(rcard), G.react_status, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(rcard), G.react_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(page), rcard, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(scroll), page);
    return scroll;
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

    snprintf(buf, sizeof(buf), "RX %.0f KB/s", st.net_rx_kbs);
    gtk_label_set_text(GTK_LABEL(G.net_val), buf);
    double net_frac = (st.net_rx_kbs + st.net_tx_kbs) / 2000.0;
    if (net_frac > 1.0) net_frac = 1.0;
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(G.net_bar), net_frac);
    snprintf(buf, sizeof(buf), "TX %.0f KB/s", st.net_tx_kbs);
    gtk_label_set_text(GTK_LABEL(G.net_sub), buf);

    gtk_label_set_text(GTK_LABEL(G.spec_os), st.os_name);
    gtk_label_set_text(GTK_LABEL(G.spec_kernel), st.kernel);
    gtk_label_set_text(GTK_LABEL(G.spec_desktop), st.desktop_env);
    gtk_label_set_text(GTK_LABEL(G.spec_cpu), st.cpu_model);
    gtk_label_set_text(GTK_LABEL(G.spec_gpu), st.gpu_model);
    snprintf(buf, sizeof(buf), "%s (%s)", st.hostname, st.ip_address);
    gtk_label_set_text(GTK_LABEL(G.spec_host), buf);
    if (st.has_battery) snprintf(buf, sizeof(buf), "%s · Bat %d%%%s", st.uptime_str, st.battery_percent, st.battery_charging ? " (Charging)" : "");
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

    GtkWidget *island_inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *logo = make_svg_image(SVG_LOGO, 15);
    GtkWidget *brand = gtk_label_new("LinToys");
    gtk_widget_set_name(brand, "island-brand");
    G.telemetry_lbl = gtk_label_new("CPU 0% · RAM 0%");
    gtk_widget_set_name(G.telemetry_lbl, "island-telemetry");
    G.chevron_img = make_svg_image(SVG_CHEVRON_DOWN, 14);

    gtk_box_pack_start(GTK_BOX(island_inner), logo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(island_inner), brand, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(island_inner), G.telemetry_lbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(island_inner), G.chevron_img, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(click_area), island_inner);

    /* Signature Red Circle Close Button on the Dynamic Island */
    GtkWidget *close_dot = gtk_button_new();
    gtk_container_add(GTK_CONTAINER(close_dot), make_svg_image(SVG_CLOSE, 9));
    gtk_widget_set_name(close_dot, "red-close-dot");
    gtk_widget_set_tooltip_text(close_dot, "Close");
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
    gtk_widget_set_size_request(sidebar, 165, -1);

    const char *nav_labels[9] = {"Home", "Apps", "Services", "Boost", "Health", "Tweaks", "Editor", "Media", "Games"};
    const char *nav_svgs[9] = {SVG_HOME, SVG_APPS, SVG_SERVICES, SVG_BOOST, SVG_HEALTH, SVG_TWEAKS, SVG_EDITOR, SVG_MEDIA, SVG_GAMES};
    for (int i = 0; i < 9; i++) {
        G.nav_btns[i] = make_icon_button(nav_svgs[i], nav_labels[i], "nav-btn");
        gtk_widget_set_halign(G.nav_btns[i], GTK_ALIGN_FILL);
        g_signal_connect(G.nav_btns[i], "clicked", G_CALLBACK(on_nav_clicked), GINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(sidebar), G.nav_btns[i], FALSE, FALSE, 0);
    }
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
    gtk_stack_add_named(GTK_STACK(G.stack), build_editor_page(), "editor");
    gtk_stack_add_named(GTK_STACK(G.stack), build_media_page(), "media");
    gtk_stack_add_named(GTK_STACK(G.stack), build_games_page(), "games");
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
