#define _GNU_SOURCE
#include "sysinfo.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

static uint64_t g_prev_idle = 0;
static uint64_t g_prev_total = 0;
static bool g_has_prev_cpu = false;

static uint64_t g_prev_rx = 0;
static uint64_t g_prev_tx = 0;
static double g_prev_net_time = 0.0;
static bool g_has_prev_net = false;

static char g_os_name[128] = "Linux";
static char g_cpu_model[128] = "Unknown CPU";
static char g_gpu_model[128] = "Integrated / Standard GPU";
static char g_kernel[64] = "Unknown";
static char g_desktop[64] = "Linux";
static char g_hostname[64] = "localhost";
static int g_cpu_cores = 1;

static void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static double monotonic_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static bool has_binary(const char *name) {
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "command -v %s >/dev/null 2>&1", name);
    return system(cmd) == 0;
}

static void read_static_os(void) {
    FILE *f = fopen("/etc/os-release", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "PRETTY_NAME=", 12) == 0) {
                char *val = line + 12;
                trim_newline(val);
                if (val[0] == '"') val++;
                size_t len = strlen(val);
                if (len > 0 && val[len - 1] == '"') val[len - 1] = '\0';
                snprintf(g_os_name, sizeof(g_os_name), "%s", val);
                break;
            }
        }
        fclose(f);
    }
}

static void read_static_cpu(void) {
    long nprocs = sysconf(_SC_NPROCESSORS_ONLN);
    g_cpu_cores = (nprocs > 0) ? (int)nprocs : 1;
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strncasecmp(line, "model name", 10) == 0) {
                char *colon = strchr(line, ':');
                if (colon) {
                    colon++;
                    while (*colon == ' ' || *colon == '\t') colon++;
                    trim_newline(colon);
                    snprintf(g_cpu_model, sizeof(g_cpu_model), "%s", colon);
                    break;
                }
            }
        }
        fclose(f);
    }
}

static void read_static_gpu(void) {
    if (!has_binary("lspci")) return;
    FILE *p = popen("lspci 2>/dev/null | grep -iE 'vga|3d|display' | head -n 1", "r");
    if (!p) return;
    char line[256] = {0};
    if (fgets(line, sizeof(line), p)) {
        trim_newline(line);
        char *c = strstr(line, ": ");
        snprintf(g_gpu_model, sizeof(g_gpu_model), "%s", c ? (c + 2) : line);
    }
    pclose(p);
}

void sysinfo_init(void) {
    read_static_os();
    read_static_cpu();
    read_static_gpu();

    struct utsname uts;
    if (uname(&uts) == 0) {
        snprintf(g_kernel, sizeof(g_kernel), "%s", uts.release);
    }
    const char *de = getenv("XDG_CURRENT_DESKTOP");
    if (!de || !*de) de = getenv("DESKTOP_SESSION");
    snprintf(g_desktop, sizeof(g_desktop), "%s", (de && *de) ? de : "Linux");
    if (gethostname(g_hostname, sizeof(g_hostname) - 1) != 0) {
        snprintf(g_hostname, sizeof(g_hostname), "localhost");
    }
    g_hostname[sizeof(g_hostname) - 1] = '\0';
}

static double read_cpu_percent(void) {
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return 0.0;
    uint64_t user = 0, nice = 0, sys = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    int read_n = fscanf(f, "cpu %lu %lu %lu %lu %lu %lu %lu %lu",
                        &user, &nice, &sys, &idle, &iowait, &irq, &softirq, &steal);
    fclose(f);
    if (read_n < 4) return 0.0;

    uint64_t cur_idle = idle + iowait;
    uint64_t cur_total = user + nice + sys + idle + iowait + irq + softirq + steal;
    if (!g_has_prev_cpu) {
        g_prev_idle = cur_idle;
        g_prev_total = cur_total;
        g_has_prev_cpu = true;
        return 0.0;
    }
    uint64_t d_total = cur_total - g_prev_total;
    uint64_t d_idle = cur_idle - g_prev_idle;
    g_prev_idle = cur_idle;
    g_prev_total = cur_total;
    if (d_total == 0) return 0.0;
    double pct = 100.0 * (1.0 - ((double)d_idle / (double)d_total));
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    return pct;
}

static bool read_cpu_temp(double *temp_out) {
    for (int i = 0; i < 12; i++) {
        char path[128];
        snprintf(path, sizeof(path), "/sys/class/thermal/thermal_zone%d/temp", i);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        long val = 0;
        if (fscanf(f, "%ld", &val) == 1 && val > 1000) {
            fclose(f);
            *temp_out = (double)val / 1000.0;
            return true;
        }
        fclose(f);
    }
    return false;
}

static void read_memory(SystemStats *out) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return;
    uint64_t mem_total = 1, mem_avail = 0, mem_free = 0, swap_total = 0, swap_free = 0;
    bool has_avail = false;
    char key[64];
    uint64_t val = 0;
    char unit[32];
    while (fscanf(f, "%63s %lu %31s\n", key, &val, unit) >= 2) {
        if (strcmp(key, "MemTotal:") == 0) mem_total = val;
        else if (strcmp(key, "MemAvailable:") == 0) { mem_avail = val; has_avail = true; }
        else if (strcmp(key, "MemFree:") == 0) mem_free = val;
        else if (strcmp(key, "SwapTotal:") == 0) swap_total = val;
        else if (strcmp(key, "SwapFree:") == 0) swap_free = val;
    }
    fclose(f);
    uint64_t avail = has_avail ? mem_avail : mem_free;
    uint64_t used = (mem_total > avail) ? (mem_total - avail) : 0;
    uint64_t swap_used = (swap_total > swap_free) ? (swap_total - swap_free) : 0;
    const double gib = 1024.0 * 1024.0;
    out->ram_used_gb = (double)used / gib;
    out->ram_total_gb = (double)mem_total / gib;
    out->ram_percent = (mem_total > 0) ? ((double)used / (double)mem_total) * 100.0 : 0.0;
    out->swap_used_gb = (double)swap_used / gib;
    out->swap_total_gb = (double)swap_total / gib;
}

static void read_disk(SystemStats *out) {
    struct statvfs st;
    if (statvfs("/", &st) != 0) return;
    double total = (double)st.f_blocks * (double)st.f_frsize;
    double avail = (double)st.f_bfree * (double)st.f_frsize;
    double used = (total > avail) ? (total - avail) : 0.0;
    const double gib = 1024.0 * 1024.0 * 1024.0;
    out->disk_total_gb = total / gib;
    out->disk_used_gb = used / gib;
    out->disk_percent = (total > 0.0) ? (used / total) * 100.0 : 0.0;
}

static void read_net(SystemStats *out) {
    FILE *f = fopen("/proc/net/dev", "r");
    if (!f) return;
    char line[512];
    int idx = 0;
    uint64_t rx_sum = 0, tx_sum = 0;
    while (fgets(line, sizeof(line), f)) {
        if (idx++ < 2) continue;
        char *colon = strchr(line, ':');
        if (!colon) continue;
        *colon = '\0';
        char *iface = line;
        while (*iface == ' ') iface++;
        if (strcmp(iface, "lo") == 0) continue;
        uint64_t rx = 0, d1 = 0, d2 = 0, d3 = 0, d4 = 0, d5 = 0, d6 = 0, d7 = 0, tx = 0;
        if (sscanf(colon + 1, "%lu %lu %lu %lu %lu %lu %lu %lu %lu",
                   &rx, &d1, &d2, &d3, &d4, &d5, &d6, &d7, &tx) == 9) {
            rx_sum += rx;
            tx_sum += tx;
        }
    }
    fclose(f);
    double now = monotonic_seconds();
    if (!g_has_prev_net) {
        g_prev_rx = rx_sum;
        g_prev_tx = tx_sum;
        g_prev_net_time = now;
        g_has_prev_net = true;
        out->net_rx_kbs = 0.0;
        out->net_tx_kbs = 0.0;
        return;
    }
    double dt = now - g_prev_net_time;
    if (dt < 0.1) dt = 0.1;
    out->net_rx_kbs = (rx_sum >= g_prev_rx) ? ((double)(rx_sum - g_prev_rx) / 1024.0 / dt) : 0.0;
    out->net_tx_kbs = (tx_sum >= g_prev_tx) ? ((double)(tx_sum - g_prev_tx) / 1024.0 / dt) : 0.0;
    g_prev_rx = rx_sum;
    g_prev_tx = tx_sum;
    g_prev_net_time = now;
}

static void read_uptime(char *out, size_t len) {
    FILE *f = fopen("/proc/uptime", "r");
    if (!f) {
        snprintf(out, len, "Unknown");
        return;
    }
    double secs = 0.0;
    if (fscanf(f, "%lf", &secs) != 1) secs = 0.0;
    fclose(f);
    long total = (long)secs;
    long days = total / 86400;
    long hours = (total % 86400) / 3600;
    long mins = (total % 3600) / 60;
    if (days > 0) snprintf(out, len, "%ldd %ldh %ldm", days, hours, mins);
    else snprintf(out, len, "%ldh %ldm", hours, mins);
}

static void read_ip(char *out, size_t len) {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        snprintf(out, len, "127.0.0.1");
        return;
    }
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(80);
    inet_pton(AF_INET, "8.8.8.8", &dst.sin_addr);
    if (connect(sock, (struct sockaddr *)&dst, sizeof(dst)) == 0) {
        struct sockaddr_in local;
        socklen_t slen = sizeof(local);
        if (getsockname(sock, (struct sockaddr *)&local, &slen) == 0) {
            inet_ntop(AF_INET, &local.sin_addr, out, (socklen_t)len);
            close(sock);
            return;
        }
    }
    close(sock);
    snprintf(out, len, "127.0.0.1");
}

static void read_battery(SystemStats *out) {
    out->has_battery = false;
    out->battery_percent = 0;
    out->battery_charging = false;
    const char *bats[] = {"BAT0", "BAT1", "BATT"};
    for (size_t i = 0; i < 3; i++) {
        char cap_path[128], st_path[128];
        snprintf(cap_path, sizeof(cap_path), "/sys/class/power_supply/%s/capacity", bats[i]);
        FILE *f = fopen(cap_path, "r");
        if (!f) continue;
        int cap = 0;
        if (fscanf(f, "%d", &cap) == 1) {
            out->has_battery = true;
            out->battery_percent = cap;
        }
        fclose(f);
        snprintf(st_path, sizeof(st_path), "/sys/class/power_supply/%s/status", bats[i]);
        FILE *sf = fopen(st_path, "r");
        if (sf) {
            char st[32] = {0};
            if (fgets(st, sizeof(st), sf)) {
                trim_newline(st);
                if (strcasecmp(st, "Charging") == 0 || strcasecmp(st, "Full") == 0) {
                    out->battery_charging = true;
                }
            }
            fclose(sf);
        }
        if (out->has_battery) return;
    }
}

void sysinfo_snapshot(SystemStats *out) {
    memset(out, 0, sizeof(*out));
    out->cpu_percent = read_cpu_percent();
    out->cpu_cores = g_cpu_cores;
    snprintf(out->cpu_model, sizeof(out->cpu_model), "%s", g_cpu_model);
    snprintf(out->gpu_model, sizeof(out->gpu_model), "%s", g_gpu_model);
    out->has_temp = read_cpu_temp(&out->cpu_temp_c);
    read_memory(out);
    read_disk(out);
    read_net(out);
    read_uptime(out->uptime_str, sizeof(out->uptime_str));
    snprintf(out->os_name, sizeof(out->os_name), "%s", g_os_name);
    snprintf(out->kernel, sizeof(out->kernel), "%s", g_kernel);
    snprintf(out->desktop_env, sizeof(out->desktop_env), "%s", g_desktop);
    snprintf(out->hostname, sizeof(out->hostname), "%s", g_hostname);
    read_ip(out->ip_address, sizeof(out->ip_address));
    read_battery(out);

    /* Wintoys-style Performance/Health Score (0-100) */
    int score = 100;
    if (out->cpu_percent > 80.0) score -= 20;
    else if (out->cpu_percent > 50.0) score -= 10;
    if (out->ram_percent > 85.0) score -= 25;
    else if (out->ram_percent > 65.0) score -= 10;
    if (out->disk_percent > 90.0) score -= 20;
    else if (out->disk_percent > 80.0) score -= 10;
    if (out->has_temp && out->cpu_temp_c > 85.0) score -= 15;
    if (score < 10) score = 10;
    out->health_score = score;
}

static bool app_exists(const AppEntry *arr, int count, const char *name) {
    for (int i = 0; i < count; i++) {
        if (strcasecmp(arr[i].name, name) == 0) return true;
    }
    return false;
}

static int cmp_app(const void *a, const void *b) {
    return strcasecmp(((const AppEntry *)a)->name, ((const AppEntry *)b)->name);
}

static void scan_desktop_dir(const char *dir_path, const char *source, AppEntry *out, int *count, int max_count) {
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && *count < max_count) {
        size_t nlen = strlen(ent->d_name);
        if (nlen < 9 || strcmp(ent->d_name + nlen - 8, ".desktop") != 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        FILE *f = fopen(full, "r");
        if (!f) continue;

        bool in_entry = false, no_display = false, hidden = false, is_app = true;
        char name[128] = {0}, exec_cmd[256] = {0}, comment[256] = {0};
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            trim_newline(line);
            if (line[0] == '[') {
                in_entry = (strcmp(line, "[Desktop Entry]") == 0);
                continue;
            }
            if (!in_entry) continue;
            if (strncmp(line, "Name=", 5) == 0 && !name[0]) snprintf(name, sizeof(name), "%s", line + 5);
            else if (strncmp(line, "Exec=", 5) == 0 && !exec_cmd[0]) snprintf(exec_cmd, sizeof(exec_cmd), "%s", line + 5);
            else if (strncmp(line, "Comment=", 8) == 0 && !comment[0]) snprintf(comment, sizeof(comment), "%s", line + 8);
            else if (strcmp(line, "NoDisplay=true") == 0) no_display = true;
            else if (strcmp(line, "Hidden=true") == 0) hidden = true;
            else if (strncmp(line, "Type=", 5) == 0 && strcmp(line + 5, "Application") != 0) is_app = false;
        }
        fclose(f);
        if (!is_app || no_display || hidden || !name[0] || !exec_cmd[0]) continue;
        if (app_exists(out, *count, name)) continue;
        snprintf(out[*count].name, sizeof(out[*count].name), "%s", name);
        snprintf(out[*count].exec_cmd, sizeof(out[*count].exec_cmd), "%s", exec_cmd);
        snprintf(out[*count].comment, sizeof(out[*count].comment), "%s", comment);
        snprintf(out[*count].source, sizeof(out[*count].source), "%s", source);
        snprintf(out[*count].desktop_path, sizeof(out[*count].desktop_path), "%s", full);
        (*count)++;
    }
    closedir(d);
}

int sysinfo_list_apps(AppEntry *out, int max_count) {
    int count = 0;
    const char *home = getenv("HOME");
    scan_desktop_dir("/usr/share/applications", "System", out, &count, max_count);
    scan_desktop_dir("/var/lib/flatpak/exports/share/applications", "Flatpak", out, &count, max_count);
    scan_desktop_dir("/var/lib/snapd/desktop/applications", "Snap", out, &count, max_count);
    if (home) {
        char p1[512], p2[512];
        snprintf(p1, sizeof(p1), "%s/.local/share/applications", home);
        snprintf(p2, sizeof(p2), "%s/.local/share/flatpak/exports/share/applications", home);
        scan_desktop_dir(p1, "User", out, &count, max_count);
        scan_desktop_dir(p2, "Flatpak", out, &count, max_count);
    }
    qsort(out, (size_t)count, sizeof(AppEntry), cmp_app);
    return count;
}

bool sysinfo_launch_app(const char *exec_cmd, char *msg, size_t msg_len) {
    if (!exec_cmd || !*exec_cmd) {
        snprintf(msg, msg_len, "Empty command");
        return false;
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", exec_cmd);
    char *argv[32];
    int argc = 0;
    char *saveptr = NULL;
    for (char *tok = strtok_r(buf, " \t", &saveptr); tok && argc < 31; tok = strtok_r(NULL, " \t", &saveptr)) {
        if (tok[0] == '%') continue;
        argv[argc++] = tok;
    }
    argv[argc] = NULL;
    if (argc == 0) {
        snprintf(msg, msg_len, "Invalid launch command");
        return false;
    }
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execvp(argv[0], argv);
        _exit(127);
    } else if (pid > 0) {
        snprintf(msg, msg_len, "Launched %s", argv[0]);
        return true;
    }
    snprintf(msg, msg_len, "Failed to fork process");
    return false;
}

bool sysinfo_uninstall_app(const AppEntry *app, char *msg, size_t msg_len) {
    if (!app) return false;
    if (strcmp(app->source, "User") == 0 && app->desktop_path[0]) {
        if (unlink(app->desktop_path) == 0) {
            snprintf(msg, msg_len, "Removed user shortcut for %s", app->name);
            return true;
        }
        snprintf(msg, msg_len, "Could not remove %s", app->desktop_path);
        return false;
    }
    if (strcmp(app->source, "Flatpak") == 0 && has_binary("flatpak")) {
        const char *base = strrchr(app->desktop_path, '/');
        if (base) {
            char id[128];
            snprintf(id, sizeof(id), "%s", base + 1);
            char *dot = strstr(id, ".desktop");
            if (dot) *dot = '\0';
            char cmd[256];
            snprintf(cmd, sizeof(cmd), "flatpak uninstall -y '%s' >/dev/null 2>&1", id);
            if (system(cmd) == 0) {
                snprintf(msg, msg_len, "Uninstalled Flatpak %s", app->name);
                return true;
            }
        }
    }
    snprintf(msg, msg_len, "Use your package manager to remove system package: %s", app->name);
    return false;
}

static bool is_optional_service(const char *unit) {
    static const char *OPTIONAL[] = {
        "cups", "bluetooth", "avahi", "ModemManager", "geoclue", "tracker",
        "apport", "whoopsie", "snapd", "abrt", "packagekit", "fwupd", "colord", NULL
    };
    for (int i = 0; OPTIONAL[i]; i++) {
        if (strcasestr(unit, OPTIONAL[i])) return true;
    }
    return false;
}

int sysinfo_list_services(ServiceEntry *out, int max_count) {
    FILE *p = popen("systemctl list-units --type=service --all --no-pager --no-legend 2>/dev/null", "r");
    if (!p) return 0;
    int count = 0;
    char line[512];
    while (fgets(line, sizeof(line), p) && count < max_count) {
        trim_newline(line);
        char *s = line;
        while (*s == ' ' || (unsigned char)*s >= 0x80) s++;
        char unit[128] = {0}, load[32] = {0}, active[32] = {0}, sub[32] = {0};
        int offset = 0;
        if (sscanf(s, "%127s %31s %31s %31s%n", unit, load, active, sub, &offset) >= 4) {
            char *desc = s + offset;
            while (*desc == ' ') desc++;
            snprintf(out[count].unit, sizeof(out[count].unit), "%s", unit);
            snprintf(out[count].active, sizeof(out[count].active), "%s", active);
            snprintf(out[count].sub, sizeof(out[count].sub), "%s", sub);
            snprintf(out[count].description, sizeof(out[count].description), "%s", desc);
            out[count].is_optional = is_optional_service(unit);
            count++;
        }
    }
    pclose(p);
    return count;
}

bool sysinfo_control_service(const char *unit, const char *action, char *msg, size_t msg_len) {
    if (!unit || !action) return false;
    if (strcmp(action, "start") != 0 && strcmp(action, "stop") != 0 && strcmp(action, "restart") != 0
        && strcmp(action, "enable") != 0 && strcmp(action, "disable") != 0) {
        snprintf(msg, msg_len, "Unsupported service action");
        return false;
    }
    char cmd[384];
    if (has_binary("pkexec")) {
        snprintf(cmd, sizeof(cmd), "pkexec systemctl %s '%s' 2>&1", action, unit);
    } else {
        snprintf(cmd, sizeof(cmd), "systemctl %s '%s' 2>&1", action, unit);
    }
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Service %s: %s succeeded", unit, action);
        return true;
    }
    snprintf(msg, msg_len, "Service %s: %s failed (auth or permission)", unit, action);
    return false;
}

void sysinfo_get_power_profile(char *out, size_t out_len) {
    snprintf(out, out_len, "balanced");
    if (!has_binary("powerprofilesctl")) return;
    FILE *p = popen("powerprofilesctl get 2>/dev/null", "r");
    if (!p) return;
    char buf[64] = {0};
    if (fgets(buf, sizeof(buf), p)) {
        trim_newline(buf);
        if (buf[0]) snprintf(out, out_len, "%s", buf);
    }
    pclose(p);
}

bool sysinfo_set_power_profile(const char *profile, char *msg, size_t msg_len) {
    if (!has_binary("powerprofilesctl")) {
        snprintf(msg, msg_len, "powerprofilesctl not installed");
        return false;
    }
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "powerprofilesctl set %s >/dev/null 2>&1", profile);
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Power profile set to %s", profile);
        return true;
    }
    snprintf(msg, msg_len, "Failed to set power profile %s", profile);
    return false;
}

void sysinfo_get_cpu_governor(char *out, size_t out_len) {
    snprintf(out, out_len, "unknown");
    FILE *f = fopen("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", "r");
    if (!f) return;
    if (fgets(out, (int)out_len, f)) trim_newline(out);
    fclose(f);
}

bool sysinfo_set_cpu_governor(const char *gov, char *msg, size_t msg_len) {
    if (strcmp(gov, "performance") != 0 && strcmp(gov, "powersave") != 0 && strcmp(gov, "schedutil") != 0) {
        snprintf(msg, msg_len, "Invalid CPU governor");
        return false;
    }
    char cmd[256];
    const char *elev = has_binary("pkexec") ? "pkexec " : "";
    snprintf(cmd, sizeof(cmd), "%ssh -c 'for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do echo %s > \"$g\"; done' >/dev/null 2>&1", elev, gov);
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "CPU governor set to %s", gov);
        return true;
    }
    snprintf(msg, msg_len, "Failed to set CPU governor (requires permission)");
    return false;
}

int sysinfo_get_swappiness(void) {
    FILE *f = fopen("/proc/sys/vm/swappiness", "r");
    if (!f) return 60;
    int val = 60;
    if (fscanf(f, "%d", &val) != 1) val = 60;
    fclose(f);
    return val;
}

bool sysinfo_set_swappiness(int value, char *msg, size_t msg_len) {
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "%ssysctl -w vm.swappiness=%d >/dev/null 2>&1", has_binary("pkexec") ? "pkexec " : "", value);
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "vm.swappiness set to %d", value);
        return true;
    }
    snprintf(msg, msg_len, "Failed to update vm.swappiness");
    return false;
}

int sysinfo_get_vfs_cache_pressure(void) {
    FILE *f = fopen("/proc/sys/vm/vfs_cache_pressure", "r");
    if (!f) return 100;
    int val = 100;
    if (fscanf(f, "%d", &val) != 1) val = 100;
    fclose(f);
    return val;
}

bool sysinfo_set_vfs_cache_pressure(int value, char *msg, size_t msg_len) {
    if (value < 10) value = 10;
    if (value > 200) value = 200;
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "%ssysctl -w vm.vfs_cache_pressure=%d >/dev/null 2>&1", has_binary("pkexec") ? "pkexec " : "", value);
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "vm.vfs_cache_pressure set to %d", value);
        return true;
    }
    snprintf(msg, msg_len, "Failed to update vm.vfs_cache_pressure");
    return false;
}

bool sysinfo_gamemode_available(void) {
    return has_binary("gamemoderun") || has_binary("gamemoded");
}

int sysinfo_list_startup(StartupEntry *out, int max_count) {
    const char *home = getenv("HOME");
    if (!home) return 0;
    char dir_path[512];
    snprintf(dir_path, sizeof(dir_path), "%s/.config/autostart", home);
    DIR *d = opendir(dir_path);
    if (!d) return 0;
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && count < max_count) {
        size_t nlen = strlen(ent->d_name);
        if (nlen < 9 || strcmp(ent->d_name + nlen - 8, ".desktop") != 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        FILE *f = fopen(full, "r");
        if (!f) continue;
        char name[128] = {0}, exec_cmd[256] = {0};
        bool enabled = true;
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            trim_newline(line);
            if (strncmp(line, "Name=", 5) == 0 && !name[0]) snprintf(name, sizeof(name), "%s", line + 5);
            else if (strncmp(line, "Exec=", 5) == 0 && !exec_cmd[0]) snprintf(exec_cmd, sizeof(exec_cmd), "%s", line + 5);
            else if (strcmp(line, "X-GNOME-Autostart-enabled=false") == 0 || strcmp(line, "Hidden=true") == 0) enabled = false;
        }
        fclose(f);
        snprintf(out[count].name, sizeof(out[count].name), "%s", name[0] ? name : ent->d_name);
        snprintf(out[count].path, sizeof(out[count].path), "%s", full);
        snprintf(out[count].exec_cmd, sizeof(out[count].exec_cmd), "%s", exec_cmd);
        out[count].enabled = enabled;
        count++;
    }
    closedir(d);
    return count;
}

bool sysinfo_toggle_startup(const char *path, bool enabled, char *msg, size_t msg_len) {
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(msg, msg_len, "Startup entry not found");
        return false;
    }
    char buf[8192];
    size_t pos = 0;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "X-GNOME-Autostart-enabled=", 26) == 0 || strncmp(line, "Hidden=", 7) == 0) continue;
        int w = snprintf(buf + pos, sizeof(buf) - pos, "%s", line);
        if (w > 0 && pos + (size_t)w < sizeof(buf)) pos += (size_t)w;
    }
    fclose(f);
    snprintf(buf + pos, sizeof(buf) - pos, "X-GNOME-Autostart-enabled=%s\nHidden=%s\n",
             enabled ? "true" : "false", enabled ? "false" : "true");
    FILE *wf = fopen(path, "w");
    if (!wf) {
        snprintf(msg, msg_len, "Cannot write startup file");
        return false;
    }
    fputs(buf, wf);
    fclose(wf);
    snprintf(msg, msg_len, "Startup item %s", enabled ? "enabled" : "disabled");
    return true;
}

uint64_t sysinfo_dir_size(const char *dir_path) {
    DIR *d = opendir(dir_path);
    if (!d) return 0;
    uint64_t total = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        struct stat st;
        if (lstat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) total += sysinfo_dir_size(full);
        else total += (uint64_t)st.st_size;
    }
    closedir(d);
    return total;
}

void sysinfo_format_bytes(uint64_t bytes, char *out, size_t out_len) {
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = (double)bytes;
    int idx = 0;
    while (v >= 1024.0 && idx < 4) {
        v /= 1024.0;
        idx++;
    }
    snprintf(out, out_len, "%.1f %s", v, units[idx]);
}

static void remove_recursive(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                char sub[512];
                snprintf(sub, sizeof(sub), "%s/%s", path, ent->d_name);
                remove_recursive(sub);
            }
            closedir(d);
        }
        rmdir(path);
    } else {
        unlink(path);
    }
}

bool sysinfo_clear_dir(const char *dir_path, char *msg, size_t msg_len) {
    DIR *d = opendir(dir_path);
    if (!d) {
        snprintf(msg, msg_len, "Directory already empty");
        return true;
    }
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        remove_recursive(full);
        count++;
    }
    closedir(d);
    snprintf(msg, msg_len, "Cleared %d item(s)", count);
    return true;
}

bool sysinfo_vacuum_journal(char *msg, size_t msg_len) {
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "%sjournalctl --vacuum-time=7d >/dev/null 2>&1", has_binary("pkexec") ? "pkexec " : "");
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Systemd journal logs vacuumed (kept last 7 days)");
        return true;
    }
    snprintf(msg, msg_len, "Journal vacuum failed (requires authorization)");
    return false;
}

bool sysinfo_clean_pkg_cache(char *msg, size_t msg_len) {
    const char *elev = has_binary("pkexec") ? "pkexec " : "";
    char cmd[160] = {0};
    if (has_binary("dnf")) snprintf(cmd, sizeof(cmd), "%sdnf clean all >/dev/null 2>&1", elev);
    else if (has_binary("apt-get")) snprintf(cmd, sizeof(cmd), "%sapt-get clean >/dev/null 2>&1", elev);
    else if (has_binary("pacman")) snprintf(cmd, sizeof(cmd), "%spacman -Sc --noconfirm >/dev/null 2>&1", elev);
    else {
        snprintf(msg, msg_len, "Supported package manager not found");
        return false;
    }
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Package manager cache cleaned");
        return true;
    }
    snprintf(msg, msg_len, "Package cache clean failed (auth required)");
    return false;
}

bool sysinfo_run_fstrim(char *msg, size_t msg_len) {
    if (!has_binary("fstrim")) {
        snprintf(msg, msg_len, "fstrim utility not installed");
        return false;
    }
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "%sfstrim -a >/dev/null 2>&1", has_binary("pkexec") ? "pkexec " : "");
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "SSD TRIM optimization completed");
        return true;
    }
    snprintf(msg, msg_len, "SSD TRIM requires root authorization");
    return false;
}

bool sysinfo_check_pkg_integrity(char *msg, size_t msg_len) {
    if (has_binary("rpm")) {
        FILE *p = popen("rpm -Va --nofiles 2>/dev/null | wc -l", "r");
        int issues = 0;
        if (p) { if (fscanf(p, "%d", &issues) != 1) issues = 0; pclose(p); }
        snprintf(msg, msg_len, "RPM integrity check: %d dependency issue(s)", issues);
        return true;
    }
    if (has_binary("dpkg")) {
        FILE *p = popen("dpkg --audit 2>/dev/null | wc -l", "r");
        int issues = 0;
        if (p) { if (fscanf(p, "%d", &issues) != 1) issues = 0; pclose(p); }
        snprintf(msg, msg_len, "DPKG audit: %d broken package line(s)", issues);
        return true;
    }
    if (has_binary("pacman")) {
        FILE *p = popen("pacman -Qk 2>/dev/null | grep -v '0 missing' | wc -l", "r");
        int issues = 0;
        if (p) { if (fscanf(p, "%d", &issues) != 1) issues = 0; pclose(p); }
        snprintf(msg, msg_len, "Pacman check: %d package(s) with missing files", issues);
        return true;
    }
    snprintf(msg, msg_len, "No supported package verifier found");
    return false;
}

bool sysinfo_rebuild_icon_cache(char *msg, size_t msg_len) {
    const char *home = getenv("HOME");
    if (home) {
        char thumb[512];
        snprintf(thumb, sizeof(thumb), "%s/.cache/thumbnails", home);
        char tmp[64];
        sysinfo_clear_dir(thumb, tmp, sizeof(tmp));
    }
    if (has_binary("gtk-update-icon-cache")) {
        (void)system("gtk-update-icon-cache -f -t ~/.local/share/icons/hicolor >/dev/null 2>&1");
    }
    snprintf(msg, msg_len, "Icon & thumbnail cache rebuilt");
    return true;
}

bool sysinfo_check_updates(char *msg, size_t msg_len) {
    if (has_binary("dnf")) {
        FILE *p = popen("dnf check-update -q 2>/dev/null | grep -c '^[a-zA-Z0-9]'", "r");
        int n = 0;
        if (p) { if (fscanf(p, "%d", &n) != 1) n = 0; pclose(p); }
        snprintf(msg, msg_len, "System Updates (dnf): %d package(s) available", n);
        return true;
    }
    if (has_binary("apt")) {
        FILE *p = popen("apt list --upgradable 2>/dev/null | tail -n +2 | wc -l", "r");
        int n = 0;
        if (p) { if (fscanf(p, "%d", &n) != 1) n = 0; pclose(p); }
        snprintf(msg, msg_len, "System Updates (apt): %d package(s) available", n);
        return true;
    }
    snprintf(msg, msg_len, "Update check requires dnf or apt");
    return false;
}

bool sysinfo_drop_ram_caches(char *msg, size_t msg_len) {
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "%ssh -c 'sync; echo 3 > /proc/sys/vm/drop_caches' >/dev/null 2>&1",
             has_binary("pkexec") ? "pkexec " : "");
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Linux page & slab caches dropped");
        return true;
    }
    snprintf(msg, msg_len, "Dropping RAM caches requires authorization");
    return false;
}

bool sysinfo_flush_dns(char *msg, size_t msg_len) {
    if (!has_binary("resolvectl")) {
        snprintf(msg, msg_len, "resolvectl not available");
        return false;
    }
    if (system("resolvectl flush-caches >/dev/null 2>&1") == 0) {
        snprintf(msg, msg_len, "DNS cache flushed");
        return true;
    }
    snprintf(msg, msg_len, "Failed to flush DNS cache");
    return false;
}

int sysinfo_failed_units_count(void) {
    FILE *p = popen("systemctl --failed --no-legend --no-pager 2>/dev/null", "r");
    if (!p) return 0;
    int count = 0;
    char line[256];
    while (fgets(line, sizeof(line), p)) {
        trim_newline(line);
        if (line[0]) count++;
    }
    pclose(p);
    return count;
}

bool sysinfo_gsettings_get(const char *schema, const char *key, char *out, size_t out_len) {
    if (!has_binary("gsettings")) return false;
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "gsettings get %s %s 2>/dev/null", schema, key);
    FILE *p = popen(cmd, "r");
    if (!p) return false;
    bool ok = false;
    if (fgets(out, (int)out_len, p)) {
        trim_newline(out);
        ok = out[0] != '\0';
    }
    pclose(p);
    return ok;
}

bool sysinfo_gsettings_set(const char *schema, const char *key, const char *val, char *msg, size_t msg_len) {
    if (!has_binary("gsettings")) {
        snprintf(msg, msg_len, "gsettings not available on this desktop");
        return false;
    }
    char cmd[320];
    snprintf(cmd, sizeof(cmd), "gsettings set %s %s %s >/dev/null 2>&1", schema, key, val);
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Updated %s", key);
        return true;
    }
    snprintf(msg, msg_len, "Failed to update %s", key);
    return false;
}

void sysinfo_firewall_status(char *out, size_t out_len) {
    if (has_binary("firewall-cmd")) {
        FILE *p = popen("firewall-cmd --state 2>/dev/null", "r");
        if (p) {
            char buf[64] = {0};
            if (fgets(buf, sizeof(buf), p)) {
                trim_newline(buf);
                pclose(p);
                snprintf(out, out_len, "firewalld: %s", buf);
                return;
            }
            pclose(p);
        }
    }
    if (has_binary("ufw")) {
        FILE *p = popen("ufw status 2>/dev/null", "r");
        if (p) {
            char buf[64] = {0};
            if (fgets(buf, sizeof(buf), p)) {
                trim_newline(buf);
                pclose(p);
                snprintf(out, out_len, "ufw: %s", buf);
                return;
            }
            pclose(p);
        }
    }
    snprintf(out, out_len, "Firewall tool not detected");
}

bool sysinfo_export_profile(char *msg, size_t msg_len) {
    const char *home = getenv("HOME");
    if (!home) return false;
    char dir[512], path[560];
    snprintf(dir, sizeof(dir), "%s/.config/lintoys", home);
    mkdir(dir, 0755);
    snprintf(path, sizeof(path), "%s/profile.conf", dir);
    FILE *f = fopen(path, "w");
    if (!f) {
        snprintf(msg, msg_len, "Could not write profile");
        return false;
    }
    char prof[64];
    sysinfo_get_power_profile(prof, sizeof(prof));
    fprintf(f, "power_profile=%s\n", prof);
    fprintf(f, "swappiness=%d\n", sysinfo_get_swappiness());
    fprintf(f, "vfs_cache_pressure=%d\n", sysinfo_get_vfs_cache_pressure());
    const char *keys[][2] = {
        {"org.gnome.desktop.interface", "color-scheme"},
        {"org.gnome.desktop.interface", "clock-show-seconds"},
        {"org.gnome.desktop.interface", "enable-animations"},
        {"org.gnome.desktop.privacy", "remember-recent-files"},
        {"org.gnome.desktop.privacy", "report-technical-problems"},
        {"org.gnome.desktop.interface", "enable-hot-corners"},
        {"org.gnome.desktop.peripherals.mouse", "accel-profile"},
    };
    for (size_t i = 0; i < 7; i++) {
        char val[64] = {0};
        if (sysinfo_gsettings_get(keys[i][0], keys[i][1], val, sizeof(val))) {
            fprintf(f, "gsetting:%s:%s=%s\n", keys[i][0], keys[i][1], val);
        }
    }
    fclose(f);
    snprintf(msg, msg_len, "Profile exported to ~/.config/lintoys/profile.conf");
    return true;
}

bool sysinfo_import_profile(char *msg, size_t msg_len) {
    const char *home = getenv("HOME");
    if (!home) return false;
    char path[560];
    snprintf(path, sizeof(path), "%s/.config/lintoys/profile.conf", home);
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(msg, msg_len, "No saved profile found (~/.config/lintoys/profile.conf)");
        return false;
    }
    char line[256], tmp[128];
    int applied = 0;
    while (fgets(line, sizeof(line), f)) {
        trim_newline(line);
        if (strncmp(line, "power_profile=", 14) == 0) {
            if (sysinfo_set_power_profile(line + 14, tmp, sizeof(tmp))) applied++;
        } else if (strncmp(line, "gsetting:", 9) == 0) {
            char *schema = line + 9;
            char *c1 = strchr(schema, ':');
            char *eq = c1 ? strchr(c1 + 1, '=') : NULL;
            if (c1 && eq) {
                *c1 = '\0';
                *eq = '\0';
                if (sysinfo_gsettings_set(schema, c1 + 1, eq + 1, tmp, sizeof(tmp))) applied++;
            }
        }
    }
    fclose(f);
    snprintf(msg, msg_len, "Profile restored (%d setting(s) applied)", applied);
    return true;
}

/* ==================== File Editor ==================== */

char *sysinfo_read_file(const char *path, char *msg, size_t msg_len) {
    if (!path || !*path) {
        snprintf(msg, msg_len, "Enter a file path first");
        return NULL;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(msg, msg_len, "Cannot open file: %s", strerror(errno));
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) sz = 0;
    if (sz > 2 * 1024 * 1024) sz = 2 * 1024 * 1024; /* 2 MB safety cap */
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        snprintf(msg, msg_len, "Out of memory");
        return NULL;
    }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    buf[rd] = '\0';
    fclose(f);
    snprintf(msg, msg_len, "Loaded %zu bytes from %s", rd, path);
    return buf;
}

bool sysinfo_write_file(const char *path, const char *content, char *msg, size_t msg_len) {
    if (!path || !*path) {
        snprintf(msg, msg_len, "Enter a file path first");
        return false;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(msg, msg_len, "Cannot save file: %s", strerror(errno));
        return false;
    }
    size_t len = content ? strlen(content) : 0;
    size_t wr = fwrite(content ? content : "", 1, len, f);
    fclose(f);
    if (wr == len) {
        snprintf(msg, msg_len, "Saved %zu bytes to %s", wr, path);
        return true;
    }
    snprintf(msg, msg_len, "Partial write error");
    return false;
}

/* ==================== Audio / Volume ==================== */

int sysinfo_get_volume(void) {
    if (has_binary("wpctl")) {
        FILE *p = popen("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null", "r");
        if (p) {
            double v = 0.5;
            if (fscanf(p, "Volume: %lf", &v) == 1) {
                pclose(p);
                int pct = (int)(v * 100.0 + 0.5);
                return pct < 0 ? 0 : (pct > 150 ? 150 : pct);
            }
            pclose(p);
        }
    }
    if (has_binary("pactl")) {
        FILE *p = popen("pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null | grep -o '[0-9]\\+%' | head -n 1", "r");
        if (p) {
            int pct = 50;
            if (fscanf(p, "%d%%", &pct) == 1) {
                pclose(p);
                return pct;
            }
            pclose(p);
        }
    }
    if (has_binary("amixer")) {
        FILE *p = popen("amixer get Master 2>/dev/null | grep -o '[0-9]\\+%' | head -n 1", "r");
        if (p) {
            int pct = 50;
            if (fscanf(p, "%d%%", &pct) == 1) {
                pclose(p);
                return pct;
            }
            pclose(p);
        }
    }
    return 50;
}

bool sysinfo_set_volume(int percent, char *msg, size_t msg_len) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    char cmd[160];
    if (has_binary("wpctl")) {
        snprintf(cmd, sizeof(cmd), "wpctl set-volume @DEFAULT_AUDIO_SINK@ %d%% >/dev/null 2>&1", percent);
    } else if (has_binary("pactl")) {
        snprintf(cmd, sizeof(cmd), "pactl set-sink-volume @DEFAULT_SINK@ %d%% >/dev/null 2>&1", percent);
    } else if (has_binary("amixer")) {
        snprintf(cmd, sizeof(cmd), "amixer set Master %d%% >/dev/null 2>&1", percent);
    } else {
        snprintf(msg, msg_len, "No audio backend (wpctl/pactl/amixer) found");
        return false;
    }
    if (system(cmd) == 0) {
        snprintf(msg, msg_len, "Volume set to %d%%", percent);
        return true;
    }
    snprintf(msg, msg_len, "Failed to change volume");
    return false;
}

bool sysinfo_adjust_volume(int delta, char *msg, size_t msg_len) {
    int cur = sysinfo_get_volume();
    return sysinfo_set_volume(cur + delta, msg, msg_len);
}

bool sysinfo_toggle_mute(char *msg, size_t msg_len) {
    int rc = -1;
    if (has_binary("wpctl")) rc = system("wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle >/dev/null 2>&1");
    else if (has_binary("pactl")) rc = system("pactl set-sink-mute @DEFAULT_SINK@ toggle >/dev/null 2>&1");
    else if (has_binary("amixer")) rc = system("amixer set Master toggle >/dev/null 2>&1");
    if (rc == 0) {
        snprintf(msg, msg_len, "Audio mute toggled");
        return true;
    }
    snprintf(msg, msg_len, "Could not toggle mute");
    return false;
}

/* ==================== YouTube Client Emulation (Real yt-dlp) ==================== */

static pid_t g_yt_pid = -1;
static char g_yt_now_playing[256] = "Idle";

static void sanitize_yt_input(const char *in, char *out, size_t out_len) {
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 1 < out_len; i++) {
        unsigned char c = (unsigned char)in[i];
        /* Strip shell-dangerous metacharacters while allowing URLs and search spaces */
        if (c == '\'' || c == '"' || c == '`' || c == '$' || c == ';' || c == '|' || c == '\n' || c == '\r') {
            continue;
        }
        out[j++] = (char)c;
    }
    out[j] = '\0';
}

static bool find_ytdlp(char *out, size_t out_len) {
    if (has_binary("yt-dlp")) {
        snprintf(out, out_len, "yt-dlp");
        return true;
    }
    const char *home = getenv("HOME");
    if (home) {
        char local_bin[512];
        snprintf(local_bin, sizeof(local_bin), "%s/.local/bin/yt-dlp", home);
        if (access(local_bin, X_OK) == 0) {
            snprintf(out, out_len, "%s", local_bin);
            return true;
        }
    }
    return false;
}

void sysinfo_youtube_now_playing(char *out, size_t out_len) {
    snprintf(out, out_len, "%s", g_yt_now_playing);
}

void sysinfo_youtube_stop(char *msg, size_t msg_len) {
    if (g_yt_pid > 0) {
        char cmd[96];
        snprintf(cmd, sizeof(cmd), "pkill -TERM -P %d >/dev/null 2>&1; kill -TERM %d >/dev/null 2>&1",
                 (int)g_yt_pid, (int)g_yt_pid);
        (void)system(cmd);
        g_yt_pid = -1;
        snprintf(g_yt_now_playing, sizeof(g_yt_now_playing), "Stopped");
        snprintf(msg, msg_len, "Stopped YouTube playback");
    } else {
        snprintf(g_yt_now_playing, sizeof(g_yt_now_playing), "Idle");
        snprintf(msg, msg_len, "No active YouTube player process");
    }
}

bool sysinfo_youtube_play(const char *query_or_url, const char *client_type, bool audio_only, char *msg, size_t msg_len) {
    char safe[512];
    sanitize_yt_input(query_or_url, safe, sizeof(safe));
    trim_newline(safe);
    if (!safe[0]) {
        snprintf(msg, msg_len, "Enter a YouTube URL, Video ID, or song/video name");
        return false;
    }

    char ytdlp[512];
    if (!find_ytdlp(ytdlp, sizeof(ytdlp))) {
        snprintf(msg, msg_len, "yt-dlp not found (install via pip/dnf/apt)");
        return false;
    }

    /* Accept URL, 11-char video ID, or natural search query (ytsearch1:...) */
    char target[600];
    if (strncmp(safe, "http://", 7) == 0 || strncmp(safe, "https://", 8) == 0) {
        snprintf(target, sizeof(target), "%s", safe);
    } else if (strlen(safe) == 11 && strchr(safe, ' ') == NULL) {
        snprintf(target, sizeof(target), "https://www.youtube.com/watch?v=%s", safe);
    } else {
        snprintf(target, sizeof(target), "ytsearch1:%s", safe);
    }

    const char *client = (client_type && *client_type) ? client_type : "android";
    char dummy[64];
    if (g_yt_pid > 0) sysinfo_youtube_stop(dummy, sizeof(dummy));

    /* Resolve real title + direct stream URL via yt-dlp in background player wrapper */
    const char *fmt = audio_only
        ? "bestaudio[ext=m4a]/bestaudio/best"
        : "best[acodec!=none][vcodec!=none][ext=mp4]/best[acodec!=none][vcodec!=none]/best";

    char player_cmd[2048];
    if (audio_only) {
        if (has_binary("ffplay")) {
            snprintf(player_cmd, sizeof(player_cmd),
                     "URL=$('%s' --no-playlist --extractor-args 'youtube:player_client=%s' -f '%s' -g '%s' 2>/dev/null | head -n 1); "
                     "[ -n \"$URL\" ] && exec ffplay -nodisp -autoexit -vn -loglevel quiet \"$URL\"",
                     ytdlp, client, fmt, target);
        } else if (has_binary("mpv")) {
            snprintf(player_cmd, sizeof(player_cmd),
                     "exec mpv --no-video --ytdl-raw-options=extractor-args=youtube:player_client=%s '%s' >/dev/null 2>&1",
                     client, target);
        } else if (has_binary("vlc")) {
            snprintf(player_cmd, sizeof(player_cmd),
                     "URL=$('%s' --no-playlist --extractor-args 'youtube:player_client=%s' -f '%s' -g '%s' 2>/dev/null | head -n 1); "
                     "[ -n \"$URL\" ] && exec vlc --intf dummy --no-video --play-and-exit \"$URL\" >/dev/null 2>&1",
                     ytdlp, client, fmt, target);
        } else {
            snprintf(msg, msg_len, "Install ffplay, mpv, or vlc for audio playback");
            return false;
        }
    } else {
        if (has_binary("mpv")) {
            snprintf(player_cmd, sizeof(player_cmd),
                     "exec mpv --ytdl-raw-options=extractor-args=youtube:player_client=%s '%s' >/dev/null 2>&1",
                     client, target);
        } else if (has_binary("vlc")) {
            snprintf(player_cmd, sizeof(player_cmd),
                     "URL=$('%s' --no-playlist --extractor-args 'youtube:player_client=%s' -f '%s' -g '%s' 2>/dev/null | head -n 1); "
                     "[ -n \"$URL\" ] && exec vlc --play-and-exit \"$URL\" >/dev/null 2>&1",
                     ytdlp, client, fmt, target);
        } else if (has_binary("ffplay")) {
            snprintf(player_cmd, sizeof(player_cmd),
                     "URL=$('%s' --no-playlist --extractor-args 'youtube:player_client=%s' -f '%s' -g '%s' 2>/dev/null | head -n 1); "
                     "[ -n \"$URL\" ] && exec ffplay -autoexit -window_title 'LinToys YouTube Player' -loglevel quiet \"$URL\"",
                     ytdlp, client, fmt, target);
        } else {
            snprintf(msg, msg_len, "Install mpv, vlc, or ffplay for video playback");
            return false;
        }
    }

    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execl("/bin/sh", "sh", "-c", player_cmd, (char *)NULL);
        _exit(127);
    } else if (pid > 0) {
        g_yt_pid = pid;
        snprintf(g_yt_now_playing, sizeof(g_yt_now_playing), "%s (%s · %s)",
                 safe, client, audio_only ? "Music" : "Video");
        snprintf(msg, msg_len, "yt-dlp (%s client) playing %s: %s",
                 client, audio_only ? "Music ♫" : "Video ▶", safe);
        return true;
    }
    snprintf(msg, msg_len, "Failed to launch yt-dlp player");
    return false;
}
