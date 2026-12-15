#ifndef HIKMAH_MONITOR_H
#define HIKMAH_MONITOR_H

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <ifaddrs.h>
#include <math.h>
#include <netinet/in.h>
#include <pwd.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>

#define HM_VER            "1.0.1"
#define HM_DEFAULT_ACCENT "#0078d7"
#define HM_MAX_PROCS      1024
#define HM_MAX_CORES      64
#define HM_HIST_LEN       60
#define HM_MAX_STARTUP    128
#define HM_MAX_SERVICES   512

typedef enum {
    NAV_PROCESSES = 0,
    NAV_PERF      = 1,
    NAV_STARTUP   = 2,
    NAV_DETAILS   = 3,
    NAV_SERVICES  = 4
} MonTab;

typedef enum {
    PERF_CPU  = 0,
    PERF_MEM  = 1,
    PERF_DISK = 2,
    PERF_NET  = 3,
    PERF_GPU  = 4
} PerfKind;

typedef struct {
    int pid;
    int ppid;
    int threads;
    int nice_val;
    uid_t uid;
    char name[128];
    char user[64];
    char state_str[24];
    char cmdline[512];
    char exe_path[512];
    char state_ch;
    bool is_gui_app;
    bool is_system;
    double cpu_pct;
    double mem_mb;
    double disk_kbps;
    unsigned long long cpu_ticks;
    unsigned long long io_bytes;
} ProcEntry;

typedef struct {
    int pid;
    unsigned long long cpu_ticks;
    unsigned long long io_bytes;
} PrevProcSample;

typedef struct {
    /* CPU */
    char cpu_model[160];
    char cpu_cache[64];
    char cpu_virt[32];
    int phys_cores;
    int logical_cores;
    int total_procs;
    int total_threads;
    double cpu_pct;
    double cpu_ghz;
    double cpu_base_ghz;
    double cpu_temp_c;
    double uptime_sec;
    double core_pct[HM_MAX_CORES];
    unsigned long long prev_cpu_total;
    unsigned long long prev_cpu_idle;
    unsigned long long prev_core_total[HM_MAX_CORES];
    unsigned long long prev_core_idle[HM_MAX_CORES];
    double hist_cpu[HM_HIST_LEN];
    double hist_core[HM_MAX_CORES][HM_HIST_LEN];

    /* Memory */
    double mem_total_gb;
    double mem_used_gb;
    double mem_avail_gb;
    double mem_cached_gb;
    double mem_buffers_gb;
    double swap_total_gb;
    double swap_used_gb;
    double mem_pct;
    double hist_mem[HM_HIST_LEN];

    /* Primary Disk */
    char disk_dev[64];
    char disk_model[128];
    char disk_type[16];
    double disk_cap_gb;
    double disk_used_gb;
    double disk_free_gb;
    double disk_read_mbs;
    double disk_write_mbs;
    double disk_active_pct;
    unsigned long long prev_disk_rsec;
    unsigned long long prev_disk_wsec;
    unsigned long long prev_disk_iotime;
    double hist_disk[HM_HIST_LEN];

    /* Primary Network */
    char net_iface[64];
    char net_type[24];
    char net_ipv4[64];
    char net_mac[32];
    char net_link[32];
    double net_rx_kbps;
    double net_tx_kbps;
    double net_tot_rx_mb;
    double net_tot_tx_mb;
    unsigned long long prev_net_rx;
    unsigned long long prev_net_tx;
    double hist_net_rx[HM_HIST_LEN];
    double hist_net_tx[HM_HIST_LEN];

    /* GPU (Optional) */
    bool has_gpu;
    char gpu_name[160];
    char gpu_driver[64];
    double gpu_pct;
    double gpu_vram_used_mb;
    double gpu_vram_tot_mb;
    double gpu_temp_c;
    double gpu_mhz;
    double gpu_max_mhz;
    double hist_gpu[HM_HIST_LEN];

    double last_sample_time;
    int hist_count;
} PerfState;

typedef struct {
    char name[128];
    char exec_cmd[512];
    char desktop_path[640];
    char filename[160];
    bool enabled;
    bool is_system;
} StartupItem;

typedef struct {
    char name[160];
    char active_state[32];
    char sub_state[32];
    char desc[256];
} ServiceItem;

typedef struct {
    GtkWidget *win;
    GtkWidget *overlay;
    GtkWidget *main_hbox;
    GtkWidget *left_spacer;
    GtkWidget *drawer_scrim;
    GtkWidget *sidebar_revealer;
    GtkWidget *sidebar_box;
    GtkWidget *btn_drawer_close;
    GtkWidget *nav_btns[5];

    GtkWidget *right_vbox;
    GtkWidget *btn_menu;
    GtkWidget *lbl_header;
    GtkWidget *lbl_subhdr;
    GtkWidget *search_entry;
    GtkWidget *btn_run_task;
    GtkWidget *btn_end_task;
    GtkWidget *btn_more;
    GtkWidget *page_stack;

    GtkWidget *lbl_foot_procs;
    GtkWidget *lbl_foot_cpu;
    GtkWidget *lbl_foot_mem;
    GtkWidget *lbl_foot_speed;

    /* Tab 0: Processes */
    GtkListStore *proc_store;
    GtkWidget *proc_tree;
    GtkWidget *proc_cat_btns[4];
    int proc_filter_cat;
    int proc_sort_col;
    bool proc_sort_desc;
    int selected_pid;

    /* Tab 1: Performance */
    GtkWidget *perf_root;
    GtkWidget *perf_cards[5];
    GtkWidget *perf_sparks[5];
    GtkWidget *perf_card_sub[5];
    GtkWidget *perf_lbl_title;
    GtkWidget *perf_lbl_hw;
    GtkWidget *perf_btn_cores;
    GtkWidget *perf_big_canvas;
    GtkWidget *perf_mem_bar;
    GtkWidget *perf_stats_grid;
    PerfKind perf_sel;
    bool cpu_logical_view;
    int perf_stats_cols;
    GtkWidget *perf_left_sc;

    /* Tab 2: Startup Apps */
    GtkListStore *startup_store;
    GtkWidget *startup_tree;

    /* Tab 3: Details */
    GtkListStore *detail_store;
    GtkWidget *detail_tree;
    int det_sort_col;
    bool det_sort_desc;

    /* Tab 4: Services */
    GtkListStore *svc_store;
    GtkWidget *svc_tree;

    GtkCssProvider *css_prov;

    MonTab active_nav;
    bool is_wide;
    bool is_narrow_hdr;
    bool always_on_top;
    bool paused;
    int update_ms;
    guint tick_tid;
    guint resp_tid;
    int tick_counter;
    int min_win_w;
    int min_win_h;

    char home_dir[512];
    char sys_conf[640];
    time_t sys_mtime;
    bool sys_dark;
    char accent_hex[16];

    PerfState perf;
    ProcEntry procs[HM_MAX_PROCS];
    int proc_count;
    PrevProcSample prev_procs[HM_MAX_PROCS];
    int prev_proc_count;
    unsigned long long prev_proc_total_jiffies;

    StartupItem startups[HM_MAX_STARTUP];
    int startup_count;

    ServiceItem services[HM_MAX_SERVICES];
    int service_count;
} MonApp;

extern volatile sig_atomic_t g_hm_reload_sys;

void hm_read_sys_theme(MonApp *app);
void hm_init_hw_info(MonApp *app);
void hm_sample_perf(MonApp *app);
void hm_sample_procs(MonApp *app);
bool hm_proc_signal(int pid, int sig);
bool hm_proc_set_nice(int pid, int nice_val);
void hm_open_file_location(const char *path);
void hm_scan_startup(MonApp *app);
bool hm_toggle_startup(MonApp *app, int idx);
bool hm_add_startup_app(MonApp *app, const char *name, const char *exec_cmd);
void hm_scan_services(MonApp *app);
void hm_control_service(const char *unit, const char *action);
void hm_fmt_uptime(double sec, char *out, size_t n);
void hm_fmt_speed_kbps(double kbps, char *out, size_t n);

GtkWidget *hm_perf_build_ui(MonApp *app);
void hm_perf_refresh_ui(MonApp *app);
void hm_perf_update_layout(MonApp *app, int content_w);

#endif
