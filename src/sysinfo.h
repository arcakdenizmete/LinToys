#ifndef LINTOYS_SYSINFO_H
#define LINTOYS_SYSINFO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double cpu_percent;
    int cpu_cores;
    char cpu_model[128];
    char gpu_model[128];
    double cpu_temp_c;
    bool has_temp;

    double ram_used_gb;
    double ram_total_gb;
    double ram_percent;
    double swap_used_gb;
    double swap_total_gb;

    double disk_used_gb;
    double disk_total_gb;
    double disk_percent;

    double net_rx_kbs;
    double net_tx_kbs;

    int health_score;
    int failed_units;

    char uptime_str[64];
    char os_name[128];
    char kernel[64];
    char desktop_env[64];
    char hostname[64];
    char ip_address[64];

    int battery_percent;
    bool has_battery;
    bool battery_charging;
} SystemStats;

typedef struct {
    char name[128];
    char exec_cmd[256];
    char comment[256];
    char source[32];
    char desktop_path[512];
} AppEntry;

typedef struct {
    char unit[128];
    char active[32];
    char sub[32];
    char description[256];
    bool is_optional;
} ServiceEntry;

typedef struct {
    char name[128];
    char path[512];
    char exec_cmd[256];
    bool enabled;
} StartupEntry;

void sysinfo_init(void);
void sysinfo_snapshot(SystemStats *out);

/* Apps */
int sysinfo_list_apps(AppEntry *out, int max_count);
bool sysinfo_launch_app(const char *exec_cmd, char *msg, size_t msg_len);
bool sysinfo_uninstall_app(const AppEntry *app, char *msg, size_t msg_len);

/* Services */
int sysinfo_list_services(ServiceEntry *out, int max_count);
bool sysinfo_control_service(const char *unit, const char *action, char *msg, size_t msg_len);

/* Boost */
void sysinfo_get_power_profile(char *out, size_t out_len);
bool sysinfo_set_power_profile(const char *profile, char *msg, size_t msg_len);
void sysinfo_get_cpu_governor(char *out, size_t out_len);
bool sysinfo_set_cpu_governor(const char *gov, char *msg, size_t msg_len);
int sysinfo_get_swappiness(void);
bool sysinfo_set_swappiness(int value, char *msg, size_t msg_len);
int sysinfo_get_vfs_cache_pressure(void);
bool sysinfo_set_vfs_cache_pressure(int value, char *msg, size_t msg_len);
bool sysinfo_gamemode_available(void);
int sysinfo_list_startup(StartupEntry *out, int max_count);
bool sysinfo_toggle_startup(const char *path, bool enabled, char *msg, size_t msg_len);

/* Health & Repair */
uint64_t sysinfo_dir_size(const char *dir_path);
void sysinfo_format_bytes(uint64_t bytes, char *out, size_t out_len);
bool sysinfo_clear_dir(const char *dir_path, char *msg, size_t msg_len);
bool sysinfo_vacuum_journal(char *msg, size_t msg_len);
bool sysinfo_clean_pkg_cache(char *msg, size_t msg_len);
bool sysinfo_run_fstrim(char *msg, size_t msg_len);
bool sysinfo_check_pkg_integrity(char *msg, size_t msg_len);
bool sysinfo_rebuild_icon_cache(char *msg, size_t msg_len);
bool sysinfo_check_updates(char *msg, size_t msg_len);
bool sysinfo_drop_ram_caches(char *msg, size_t msg_len);
bool sysinfo_flush_dns(char *msg, size_t msg_len);
int sysinfo_failed_units_count(void);

/* Tweaks & Profiles */
bool sysinfo_gsettings_get(const char *schema, const char *key, char *out, size_t out_len);
bool sysinfo_gsettings_set(const char *schema, const char *key, const char *val, char *msg, size_t msg_len);
void sysinfo_firewall_status(char *out, size_t out_len);
bool sysinfo_export_profile(char *msg, size_t msg_len);
bool sysinfo_import_profile(char *msg, size_t msg_len);

/* File Editor */
char *sysinfo_read_file(const char *path, char *msg, size_t msg_len);
bool sysinfo_write_file(const char *path, const char *content, char *msg, size_t msg_len);

/* Audio / Volume */
int sysinfo_get_volume(void);
bool sysinfo_set_volume(int percent, char *msg, size_t msg_len);
bool sysinfo_adjust_volume(int delta, char *msg, size_t msg_len);
bool sysinfo_toggle_mute(char *msg, size_t msg_len);

/* YouTube Client Emulation (Video & Audio-only via yt-dlp) */
bool sysinfo_youtube_play(const char *query_or_url, const char *client_type, bool audio_only, char *msg, size_t msg_len);
void sysinfo_youtube_stop(char *msg, size_t msg_len);
void sysinfo_youtube_now_playing(char *out, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif
