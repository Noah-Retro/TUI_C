#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/statvfs.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <fcntl.h>
#include "tui_lib.h"

#define BACKGROUND_DEFAULT 0
#define ENTER_KEY 10
#define ARROW_KEYS_PREFIX 27
#define UPPER_ARROW_KEY_SUFFIX 65
#define LOWER_ARROW_KEY_SUFFIX 66
#define BACKSPACE_KEY 127
#define BACKSPACE_KEY_ALT 8

// Box width constraints (configurable via SetBoxWidthLimits)
static int box_min_width = 32;
static int box_max_width = 60;

// ANSI color codes
#define ANSI_GREEN "\033[42m"
#define ANSI_DEFAULT "\033[0m"

// Forward declarations
int _getch();

void clrscr() {
    system("clear");
}

// Cross-platform getch implementation for Linux
static struct termios old_termios, new_termios;
static int initialized = 0;

void init_terminal() {
    if (!initialized) {
        tcgetattr(STDIN_FILENO, &old_termios);
        new_termios = old_termios;
        new_termios.c_lflag &= ~(ICANON | ECHO);
        new_termios.c_cc[VMIN] = 1;
        new_termios.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &new_termios);
        initialized = 1;
    }
}

void restore_terminal() {
    if (initialized) {
        tcsetattr(STDIN_FILENO, TCSANOW, &old_termios);
        initialized = 0;
    }
}

int _getch() {
    unsigned char buf;
    ssize_t n;
    
    if (!initialized) {
        init_terminal();
    }
    
    n = read(STDIN_FILENO, &buf, 1);
    
    if (n == 1) {
        return (int)buf;
    } else {
        return EOF;
    }
}

void gotoxy(int x, int y)
{
    printf("\033[%d;%dH", y + 1, x + 1);
    fflush(stdout);
}

void SetBoxWidthLimits(int min_width, int max_width) {
    if (min_width < 10) min_width = 10;  // sanity floor
    if (max_width < min_width) max_width = min_width;
    box_min_width = min_width;
    box_max_width = max_width;
}

// ============================================
// SYSTEM MONITOR HELPERS (Linux)
// ============================================

// Forward declarations for box helpers used below
static void free_lines(char** lines, int count);
static char** wrap_text(const char* text, int max_width, int* out_count);
static void append_wrapped_lines(const char* text, char*** lines, int* count, int* capacity);
static void render_box(char** title_lines, int title_count, char** body_lines, int body_count);

static int read_line(const char* path, char* buf, size_t sz) {
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char* r = fgets(buf, (int)sz, f);
    fclose(f);
    return r != NULL;
}

static double read_cpu_temperature() {
    // Try hwmon paths
    DIR* d = opendir("/sys/class/hwmon");
    if (d) {
        struct dirent* ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            char base[256];
            snprintf(base, sizeof(base), "/sys/class/hwmon/%s", ent->d_name);
            // iterate temp*_input
            for (int i = 1; i <= 10; i++) {
                char path[256];
                snprintf(path, sizeof(path), "%s/temp%d_input", base, i);
                char buf[64];
                if (read_line(path, buf, sizeof(buf))) {
                    long val = atol(buf); // millidegrees
                    if (val > 0) {
                        closedir(d);
                        return (double)val / 1000.0;
                    }
                }
            }
        }
        closedir(d);
    }
    // Fallback thermal zones
    for (int i = 0; i < 10; i++) {
        char path[256];
        snprintf(path, sizeof(path), "/sys/class/thermal/thermal_zone%d/temp", i);
        char buf[64];
        if (read_line(path, buf, sizeof(buf))) {
            long val = atol(buf);
            if (val > 0) return (double)val / 1000.0;
        }
    }
    return -1.0;
}

static double read_hwmon_temperature_by_name_prefix(const char* prefix) {
    DIR* d = opendir("/sys/class/hwmon");
    if (!d) return -1.0;
    struct dirent* ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char namepath[256];
        snprintf(namepath, sizeof(namepath), "/sys/class/hwmon/%s/name", ent->d_name);
        char namebuf[128];
        if (!read_line(namepath, namebuf, sizeof(namebuf))) continue;
        // Trim newline
        for (char* p = namebuf; *p; ++p) { if (*p == '\n') { *p = '\0'; break; } }
        if (strncmp(namebuf, prefix, strlen(prefix)) == 0) {
            for (int i = 1; i <= 10; i++) {
                char path[256]; char buf[64];
                snprintf(path, sizeof(path), "/sys/class/hwmon/%s/temp%d_input", ent->d_name, i);
                if (read_line(path, buf, sizeof(buf))) {
                    long val = atol(buf);
                    if (val > 0) { closedir(d); return (double)val / 1000.0; }
                }
            }
        }
    }
    closedir(d);
    return -1.0;
}

static double read_gpu_temperature() {
    // Try vendor-specific hwmon names
    double t = read_hwmon_temperature_by_name_prefix("amdgpu");
    if (t >= 0) return t;
    t = read_hwmon_temperature_by_name_prefix("nvidia");
    if (t >= 0) return t;
    // Fallback: attempt DRM hwmon
    DIR* d = opendir("/sys/class/drm");
    if (d) {
        struct dirent* ent;
        while ((ent = readdir(d)) != NULL) {
            if (strncmp(ent->d_name, "card", 4) != 0) continue;
            char base[256]; snprintf(base, sizeof(base), "/sys/class/drm/%s/device/hwmon", ent->d_name);
            DIR* hd = opendir(base);
            if (!hd) continue;
            struct dirent* hent;
            while ((hent = readdir(hd)) != NULL) {
                if (hent->d_name[0] == '.') continue;
                char path[256]; char buf[64];
                snprintf(path, sizeof(path), "%s/%s/temp1_input", base, hent->d_name);
                if (read_line(path, buf, sizeof(buf))) {
                    long val = atol(buf);
                    if (val > 0) { closedir(hd); closedir(d); return (double)val / 1000.0; }
                }
            }
            closedir(hd);
        }
        closedir(d);
    }
    return -1.0;
}

static int read_battery_capacity(int* out_percent, char* out_status, size_t status_sz) {
    DIR* d = opendir("/sys/class/power_supply");
    if (!d) return 0;
    struct dirent* ent; int found = 0;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char typepath[256]; char typebuf[64];
        snprintf(typepath, sizeof(typepath), "/sys/class/power_supply/%s/type", ent->d_name);
        if (!read_line(typepath, typebuf, sizeof(typebuf))) continue;
        for (char* p = typebuf; *p; ++p) { if (*p == '\n') { *p = '\0'; break; } }
        if (strcmp(typebuf, "Battery") != 0) continue;
        char capbuf[64]; char stbuf[64];
        char cappath[256]; snprintf(cappath, sizeof(cappath), "/sys/class/power_supply/%s/capacity", ent->d_name);
        char statpath[256]; snprintf(statpath, sizeof(statpath), "/sys/class/power_supply/%s/status", ent->d_name);
        if (read_line(cappath, capbuf, sizeof(capbuf))) {
            *out_percent = atoi(capbuf);
            found = 1;
        }
        if (read_line(statpath, stbuf, sizeof(stbuf))) {
            for (char* p = stbuf; *p; ++p) { if (*p == '\n') { *p = '\0'; break; } }
            snprintf(out_status, status_sz, "%s", stbuf);
        }
        if (found) break;
    }
    closedir(d);
    return found;
}

static int read_net_bytes(unsigned long long* rx, unsigned long long* tx) {
    FILE* f = fopen("/proc/net/dev", "r");
    if (!f) return 0;
    char line[512]; int lines = 0; *rx = 0; *tx = 0;
    while (fgets(line, sizeof(line), f)) {
        lines++;
        if (lines <= 2) continue; // skip headers
        // iface: rx_bytes rx_packets rx_err rx_drop ... tx_bytes ...
        char iface[64]; unsigned long long irx, ipk, ierr, idrop, ififo, iframe, icomp, imult;
        unsigned long long itx, tpk, terr, tdrop, tfifo, tcoll, tcar, trxq;
        int n = sscanf(line, " %63[^:]: %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu", 
                       iface, &irx, &ipk, &ierr, &idrop, &ififo, &iframe, &icomp, &imult,
                       &itx, &tpk, &terr, &tdrop, &tfifo, &tcoll, &tcar, &trxq);
        if (n >= 10) {
            if (strcmp(iface, "lo") == 0) continue; // skip loopback
            *rx += irx;
            *tx += itx;
        }
    }
    fclose(f);
    return 1;
}

static void read_net_throughput(double* rx_mbps, double* tx_mbps) {
    static unsigned long long prev_rx = 0, prev_tx = 0;
    static struct timespec prev_ts = {0};
    unsigned long long crx = 0, ctx = 0;
    if (!read_net_bytes(&crx, &ctx)) { *rx_mbps = -1.0; *tx_mbps = -1.0; return; }
    struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
    if (prev_ts.tv_sec == 0) {
        prev_rx = crx; prev_tx = ctx; prev_ts = now; *rx_mbps = 0.0; *tx_mbps = 0.0; return;
    }
    double dt = (now.tv_sec - prev_ts.tv_sec) + (now.tv_nsec - prev_ts.tv_nsec) / 1e9;
    if (dt <= 0) { *rx_mbps = 0.0; *tx_mbps = 0.0; return; }
    unsigned long long drx = (crx >= prev_rx) ? (crx - prev_rx) : 0;
    unsigned long long dtx = (ctx >= prev_tx) ? (ctx - prev_tx) : 0;
    *rx_mbps = (double)drx * 8.0 / dt / 1e6; // bits/s -> Mb/s
    *tx_mbps = (double)dtx * 8.0 / dt / 1e6;
    prev_rx = crx; prev_tx = ctx; prev_ts = now;
}

static int read_cpu_times(unsigned long long* idle, unsigned long long* total) {
    FILE* f = fopen("/proc/stat", "r");
    if (!f) return 0;
    char line[256];
    if (!fgets(line, sizeof(line), f)) { fclose(f); return 0; }
    fclose(f);
    // Parse: cpu  user nice system idle iowait irq softirq steal guest guest_nice
    unsigned long long user, nicev, systemv, idlev, iowait, irq, softirq, steal;
    int n = sscanf(line, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nicev, &systemv, &idlev, &iowait, &irq, &softirq, &steal);
    if (n < 8) return 0;
    *idle = idlev + iowait;
    *total = user + nicev + systemv + *idle + irq + softirq + steal;
    return 1;
}

static double read_cpu_usage_percent() {
    static unsigned long long prev_idle = 0, prev_total = 0;
    static int initialized = 0;
    unsigned long long idle, total;
    if (!read_cpu_times(&idle, &total)) return -1.0;
    if (!initialized) {
        prev_idle = idle; prev_total = total; initialized = 1;
        usleep(200000);
        if (!read_cpu_times(&idle, &total)) return -1.0;
    }
    unsigned long long didle = idle - prev_idle;
    unsigned long long dtotal = total - prev_total;
    prev_idle = idle; prev_total = total;
    if (dtotal == 0) return 0.0;
    double usage = 100.0 * (1.0 - (double)didle / (double)dtotal);
    if (usage < 0) usage = 0; if (usage > 100) usage = 100;
    return usage;
}

static double read_mem_usage_percent() {
    FILE* f = fopen("/proc/meminfo", "r");
    if (!f) return -1.0;
    char key[64]; unsigned long long val; char unit[32];
    unsigned long long mem_total = 0, mem_available = 0;
    while (!feof(f)) {
        if (fscanf(f, "%63s %llu %31s\n", key, &val, unit) == 3) {
            if (strcmp(key, "MemTotal:") == 0) mem_total = val;
            else if (strcmp(key, "MemAvailable:") == 0) mem_available = val;
        } else {
            // skip line
            fgets(key, sizeof(key), f);
        }
    }
    fclose(f);
    if (mem_total == 0) return -1.0;
    double used = (double)(mem_total - mem_available);
    return 100.0 * used / (double)mem_total;
}

static double read_loadavg_1min() {
    FILE* f = fopen("/proc/loadavg", "r");
    if (!f) return -1.0;
    double l1; double l5; double l15; int r1, r2; char proc[64];
    int ok = fscanf(f, "%lf %lf %lf %d/%d %63s", &l1, &l5, &l15, &r1, &r2, proc);
    fclose(f);
    if (ok < 3) return -1.0;
    return l1;
}

static double read_disk_usage_percent(const char* path) {
    struct statvfs s;
    if (statvfs(path, &s) != 0) return -1.0;
    unsigned long long total = (unsigned long long)s.f_blocks * s.f_frsize;
    unsigned long long avail = (unsigned long long)s.f_bavail * s.f_frsize;
    if (total == 0) return -1.0;
    double used = (double)(total - avail);
    return 100.0 * used / (double)total;
}

static int is_pseudo_fs(const char* fstype) {
    const char* pseudo[] = {
        "proc","sysfs","devtmpfs","devpts","tmpfs","cgroup","cgroup2","pstore",
        "securityfs","debugfs","tracefs","configfs","fusectl","binfmt_misc"
    };
    for (size_t i = 0; i < sizeof(pseudo)/sizeof(pseudo[0]); i++) {
        if (strcmp(fstype, pseudo[i]) == 0) return 1;
    }
    return 0;
}

static int is_ignored_mountpoint(const char* mnt) {
    const char* prefixes[] = {"/proc", "/sys", "/dev", "/run", "/tmp", "/var/run"};
    for (size_t i = 0; i < sizeof(prefixes)/sizeof(prefixes[0]); i++) {
        size_t len = strlen(prefixes[i]);
        if (strncmp(mnt, prefixes[i], len) == 0) return 1;
    }
    return 0;
}

static int list_disk_mounts(char mountpoints[][256], int max_mounts) {
    FILE* f = fopen("/proc/mounts", "r");
    if (!f) return 0;
    int count = 0;
    char dev[256], mnt[256], fstype[64], opts[256];
    int freq, passno;
    while (count < max_mounts) {
        int n = fscanf(f, "%255s %255s %63s %255s %d %d\n", dev, mnt, fstype, opts, &freq, &passno);
        if (n != 6) break;
        if (mnt[0] != '/') continue;  // only real paths
        if (is_pseudo_fs(fstype)) continue;
        if (is_ignored_mountpoint(mnt)) continue;
        // deduplicate
        int dup = 0;
        for (int i = 0; i < count; i++) { if (strcmp(mountpoints[i], mnt) == 0) { dup = 1; break; } }
        if (dup) continue;
        snprintf(mountpoints[count], 256, "%s", mnt);
        count++;
    }
    fclose(f);
    // Ensure root is included if present
    int has_root = 0;
    for (int i = 0; i < count; i++) if (strcmp(mountpoints[i], "/") == 0) { has_root = 1; break; }
    if (!has_root && count < max_mounts) {
        snprintf(mountpoints[count], 256, "/");
        count++;
    }
    return count;
}

/* Show a live system monitor with CPU, memory, disk, load, and temperature. */
void ShowSystemMonitor() {
    // Temporarily make input non-blocking
    struct termios saved = new_termios;
    new_termios.c_cc[VMIN] = 0;
    new_termios.c_cc[VTIME] = 1; // 100ms
    tcsetattr(STDIN_FILENO, TCSANOW, &new_termios);

    while (1) {
        clrscr();
        printf("\n");

        double cpu = read_cpu_usage_percent();
        double mem = read_mem_usage_percent();
        double temp = read_cpu_temperature();
        double gpu_temp = read_gpu_temperature();
        double load1 = read_loadavg_1min();
        double disk = read_disk_usage_percent("/");
        double rx_mbps = 0.0, tx_mbps = 0.0;
        read_net_throughput(&rx_mbps, &tx_mbps);
        int bat_pct = -1; char bat_status[32] = {0};
        int has_bat = read_battery_capacity(&bat_pct, bat_status, sizeof(bat_status));

        char title[128];
        snprintf(title, sizeof(title), "System Monitor");

        int bcap = 16; int bcount = 0; char** blines = malloc(bcap * sizeof(char*));
        char line[256];
        snprintf(line, sizeof(line), "CPU Usage: %.1f%%", cpu);
        append_wrapped_lines(line, &blines, &bcount, &bcap);
        if (temp >= 0) snprintf(line, sizeof(line), "CPU Temp: %.1f°C", temp);
        else snprintf(line, sizeof(line), "CPU Temp: n/a");
        append_wrapped_lines(line, &blines, &bcount, &bcap);
        if (gpu_temp >= 0) {
            snprintf(line, sizeof(line), "GPU Temp: %.1f°C", gpu_temp);
            append_wrapped_lines(line, &blines, &bcount, &bcap);
        }
        snprintf(line, sizeof(line), "Mem Usage: %.1f%%", mem);
        append_wrapped_lines(line, &blines, &bcount, &bcap);
        snprintf(line, sizeof(line), "Disk Usage (/): %.1f%%", disk);
        append_wrapped_lines(line, &blines, &bcount, &bcap);
        snprintf(line, sizeof(line), "Load (1m): %.2f", load1);
        append_wrapped_lines(line, &blines, &bcount, &bcap);
        snprintf(line, sizeof(line), "Net: RX %.1f Mb/s | TX %.1f Mb/s", rx_mbps, tx_mbps);
        append_wrapped_lines(line, &blines, &bcount, &bcap);
        if (has_bat) {
            snprintf(line, sizeof(line), "Battery: %d%% (%s)", bat_pct, bat_status[0] ? bat_status : "");
            append_wrapped_lines(line, &blines, &bcount, &bcap);
        }

        // Render with existing box helper
        int tcount = 0; char** tlines = wrap_text(title, box_max_width, &tcount);
        render_box(tlines, tcount, blines, bcount);
        free_lines(tlines, tcount);
        free_lines(blines, bcount);

        printf("Press 0 or q to exit\n");
        fflush(stdout);

        int ch = _getch();
        if (ch == '0' || ch == 'q' || ch == 'Q') {
            break;
        }
        usleep(700000);
    }

    // Restore blocking input
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
}

/* Create a system monitor submenu with current snapshot metrics. */
MenuLayout* CreateSystemMonitorMenu() {
    // Allocate menu and items
    MenuLayout* menu = malloc(sizeof(MenuLayout));
    // Max lines: CPU usage, CPU temp, GPU temp (optional), Mem, Disk, Load, Net, Battery, Back
    // We allocate a fixed array and fill conditionally
    const int MAX_DISKS = 8;
    const int BASE_ITEMS = 7;  // cpu, cputemp, gputemp, mem, load, net, battery
    int max_items = BASE_ITEMS + MAX_DISKS + 1; // + Back
    MenuItem* items = malloc(max_items * sizeof(MenuItem));

    snprintf(menu->title, sizeof(menu->title), "System Monitor");
    // Create placeholders for fixed indices
    for (int i = 0; i < max_items; i++) {
        items[i].is_submenu = 0;
        items[i].target.action = NULL;
        snprintf(items[i].name, sizeof(items[i].name), "");
    }

    // Fill initial snapshot
    double cpu = read_cpu_usage_percent();
    double mem = read_mem_usage_percent();
    double temp = read_cpu_temperature();
    double gpu_temp = read_gpu_temperature();
    double load1 = read_loadavg_1min();
    double disk = read_disk_usage_percent("/");
    double rx_mbps = 0.0, tx_mbps = 0.0; read_net_throughput(&rx_mbps, &tx_mbps);
    int bat_pct = -1; char bat_status[32] = {0}; int has_bat = read_battery_capacity(&bat_pct, bat_status, sizeof(bat_status));
    char mounts[MAX_DISKS][256]; int disk_count = list_disk_mounts(mounts, MAX_DISKS);

    snprintf(items[0].name, 500, "CPU Usage: %.1f%%", cpu);
    if (temp >= 0) snprintf(items[1].name, 500, "CPU Temp: %.1f°C", temp); else snprintf(items[1].name, 500, "CPU Temp: n/a");
    if (gpu_temp >= 0) snprintf(items[2].name, 500, "GPU Temp: %.1f°C", gpu_temp); else snprintf(items[2].name, 500, "GPU Temp: n/a");
    snprintf(items[3].name, 500, "Mem Usage: %.1f%%", mem);
    snprintf(items[5].name, 500, "Load (1m): %.2f", load1);
    snprintf(items[6].name, 500, "Net: RX %.1f Mb/s | TX %.1f Mb/s", rx_mbps, tx_mbps);
    int disk_start = 7;
    for (int i = 0; i < disk_count; i++) {
        double du = read_disk_usage_percent(mounts[i]);
        if (du >= 0) snprintf(items[disk_start + i].name, 500, "Disk %s: %.1f%%", mounts[i], du);
        else snprintf(items[disk_start + i].name, 500, "Disk %s: n/a", mounts[i]);
    }
    int after_disks = disk_start + disk_count;
    if (has_bat) snprintf(items[after_disks].name, 500, "Battery: %d%% (%s)", bat_pct, bat_status); else snprintf(items[after_disks].name, 500, "Battery: n/a");
    snprintf(items[after_disks + 1].name, 500, "Back");

    menu->options = items;
    menu->num_options = after_disks + 2; // battery + back
    menu->on_update = UpdateSystemMonitorMenu;
    return menu;
}

/* Update system monitor submenu entries with a fresh snapshot. */
void UpdateSystemMonitorMenu(MenuLayout* menu) {
    if (!menu || !menu->options) return;
    double cpu = read_cpu_usage_percent();
    double mem = read_mem_usage_percent();
    double temp = read_cpu_temperature();
    double gpu_temp = read_gpu_temperature();
    double load1 = read_loadavg_1min();
    char mounts[16][256];
    int disk_count = list_disk_mounts(mounts, 16);
    double rx_mbps = 0.0, tx_mbps = 0.0; read_net_throughput(&rx_mbps, &tx_mbps);
    int bat_pct = -1; char bat_status[32] = {0}; int has_bat = read_battery_capacity(&bat_pct, bat_status, sizeof(bat_status));

    snprintf(menu->options[0].name, 500, "CPU Usage: %.1f%%", cpu);
    if (temp >= 0) snprintf(menu->options[1].name, 500, "CPU Temp: %.1f°C", temp); else snprintf(menu->options[1].name, 500, "CPU Temp: n/a");
    if (gpu_temp >= 0) snprintf(menu->options[2].name, 500, "GPU Temp: %.1f°C", gpu_temp); else snprintf(menu->options[2].name, 500, "GPU Temp: n/a");
    snprintf(menu->options[3].name, 500, "Mem Usage: %.1f%%", mem);
    snprintf(menu->options[5].name, 500, "Load (1m): %.2f", load1);
    snprintf(menu->options[6].name, 500, "Net: RX %.1f Mb/s | TX %.1f Mb/s", rx_mbps, tx_mbps);
    int disk_start = 7;
    int max_disks = 16 - disk_start - 2; // leave room for battery + back
    if (disk_count > max_disks) disk_count = max_disks;
    for (int i = 0; i < disk_count; i++) {
        double du = read_disk_usage_percent(mounts[i]);
        if (du >= 0) snprintf(menu->options[disk_start + i].name, 500, "Disk %s: %.1f%%", mounts[i], du);
        else snprintf(menu->options[disk_start + i].name, 500, "Disk %s: n/a", mounts[i]);
    }
    int after_disks = disk_start + disk_count;
    if (has_bat) snprintf(menu->options[after_disks].name, 500, "Battery: %d%% (%s)", bat_pct, bat_status); else snprintf(menu->options[after_disks].name, 500, "Battery: n/a");
    snprintf(menu->options[after_disks + 1].name, 500, "Back");
    menu->num_options = after_disks + 2;
}

/* Free system monitor submenu resources. */
void FreeSystemMonitorMenu(MenuLayout* menu) {
    if (!menu) return;
    if (menu->options) free(menu->options);
    free(menu);
}

// ============================================
// INPUT AND DIALOG FUNCTIONS
// ============================================

char* InputPrompt() {
    char* input = malloc(500);
    memset(input, 0, 500);
    
    int inputLength = 0;
    fflush(stdout);

    int ch;
    do {
        ch = _getch();

        if (ch == ENTER_KEY) {
            printf("\n");
            fflush(stdout);
            return input;
        }

        if (ch == BACKSPACE_KEY || ch == BACKSPACE_KEY_ALT) {
            if (inputLength > 0) {
                inputLength--;
                input[inputLength] = '\0';
                printf("\b \b");
                fflush(stdout);
            }
        } else if (ch >= 32 && ch < 127) {
            input[inputLength] = (char)ch;
            inputLength++;
            input[inputLength] = '\0';
            printf("%c", ch);
            fflush(stdout);
        }
    } while(1);

    return input;
}

// ============================================
// FLEXIBLE BOX DRAWING FUNCTIONS
// ============================================

// Simple helpers to make dynamic, wrapped boxes
static void free_lines(char** lines, int count) {
    if (!lines) return;
    for (int i = 0; i < count; i++) free(lines[i]);
    free(lines);
}

static char** wrap_text(const char* text, int max_width, int* out_count) {
    if (!text) {
        char** lines = malloc(sizeof(char*));
        lines[0] = strdup("");
        *out_count = 1;
        return lines;
    }

    int len = strlen(text);
    if (len <= max_width) {
        char** lines = malloc(sizeof(char*));
        lines[0] = strdup(text);
        *out_count = 1;
        return lines;
    }

    int i = 0;
    int capacity = 4;
    char** lines = malloc(capacity * sizeof(char*));
    *out_count = 0;

    while (i < len) {
        while (i < len && isspace((unsigned char)text[i])) i++;
        if (i >= len) break;

        int end = i + max_width;
        if (end > len) end = len;

        int break_pos = end;
        for (int j = end; j > i; j--) {
            if (text[j] == ' ' || text[j] == '\t') { break_pos = j; break; }
        }

        int line_len;
        if (break_pos == i || break_pos == end) {
            line_len = end - i;
        } else {
            line_len = break_pos - i;
            end = break_pos;
        }

        char* line = malloc(line_len + 1);
        strncpy(line, text + i, line_len);
        line[line_len] = '\0';

        while (line_len > 0 && (line[line_len - 1] == ' ' || line[line_len - 1] == '\t')) {
            line[--line_len] = '\0';
        }

        if (*out_count >= capacity) {
            capacity *= 2;
            lines = realloc(lines, capacity * sizeof(char*));
        }
        lines[*out_count] = line;
        (*out_count)++;
        i = end;
    }

    if (*out_count == 0) {
        lines[0] = strdup("");
        *out_count = 1;
    }
    return lines;
}

int MaxStringLength(char strings[][500], int count) {
    int max = 0;
    for (int i = 0; i < count; i++) {
        int len = strlen(strings[i]);
        if (len > max) max = len;
    }
    return max;
}

static int clamp_width(int width) {
    if (width < box_min_width) width = box_min_width;
    if (width > box_max_width) width = box_max_width;
    return width;
}

static void append_wrapped_lines(const char* text, char*** lines, int* count, int* capacity) {
    int wrapped_count = 0;
    char** wrapped = wrap_text(text, box_max_width, &wrapped_count);
    if (*count + wrapped_count > *capacity) {
        *capacity = (*capacity + wrapped_count) * 2;
        *lines = realloc(*lines, (*capacity) * sizeof(char*));
    }
    for (int i = 0; i < wrapped_count; i++) {
        (*lines)[*count + i] = wrapped[i];
    }
    *count += wrapped_count;
    free(wrapped);
}

static int compute_box_width(char** title_lines, int title_count, char** body_lines, int body_count) {
    int longest = 0;
    for (int i = 0; i < title_count; i++) {
        int len = strlen(title_lines[i]);
        if (len > longest) longest = len;
    }
    for (int i = 0; i < body_count; i++) {
        int len = strlen(body_lines[i]);
        if (len > longest) longest = len;
    }
    return clamp_width(longest);
}

static void print_horizontal(const char* left, const char* right, int inner_width) {
    printf("%s", left);
    for (int i = 0; i < inner_width + 2; i++) printf("═");
    printf("%s\n", right);
}

static void print_lines(char** lines, int count, int inner_width) {
    for (int i = 0; i < count; i++) {
        printf("║ %-*s ║\n", inner_width, lines[i]);
    }
}

static void render_box(char** title_lines, int title_count, char** body_lines, int body_count) {
    int width = compute_box_width(title_lines, title_count, body_lines, body_count);
    print_horizontal("╔", "╗", width);
    print_lines(title_lines, title_count, width);
    print_horizontal("╠", "╣", width);
    print_lines(body_lines, body_count, width);
    print_horizontal("╚", "╝", width);
    printf("\n");
}

void PrintBox(char* title, int width) {
    char* t_lines[] = { title ? title : "" };
    render_box(t_lines, 1, t_lines, 0);  // Reuse render for compatibility (body empty)
}

void PrintBoxLine(char* text, int width) {
    (void)width; // kept for API compatibility, unused with dynamic render
    char* body[] = { text ? text : "" };
    char* title[] = { "" };
    render_box(title, 0, body, 1);
}

void PrintBoxBottom(int width) {
    (void)width; // retained for API compatibility
}

// ============================================
// GENERIC MENU RENDERING WITH ARROW KEYS AND MOUSE
// ============================================

// Enable mouse support
void enable_mouse() {
    printf("\033[?1000h");  // Enable X11 mouse tracking
    fflush(stdout);
}

void disable_mouse() {
    printf("\033[?1000l");  // Disable X11 mouse tracking
    fflush(stdout);
}

int RenderMenu(MenuLayout* menu) {
    int selected = 0;

    enable_mouse();
    
    while (1) {
        clrscr();
        printf("\n");

        int title_count = 0;
        char** title_lines = wrap_text(menu->title, box_max_width, &title_count);

        int body_capacity = menu->num_options * 2 + 4;
        int body_count = 0;
        char** body_lines = malloc(body_capacity * sizeof(char*));

        // Build body lines
        for (int i = 0; i < menu->num_options; i++) {
            char buffer[600];
            if (selected == i) {
                // Highlight with >> prefix
                snprintf(buffer, sizeof(buffer), ">> %d. %s", i + 1, menu->options[i].name);
            } else {
                snprintf(buffer, sizeof(buffer), "   %d. %s", i + 1, menu->options[i].name);
            }
            append_wrapped_lines(buffer, &body_lines, &body_count, &body_capacity);
        }

        render_box(title_lines, title_count, body_lines, body_count);

        free_lines(title_lines, title_count);
        free_lines(body_lines, body_count);

        // Show instructions at bottom of terminal
        struct winsize ws; ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws);
        int rows = ws.ws_row > 0 ? ws.ws_row : 30;
        printf("\033[%d;1H\033[K", rows - 1);
        printf("(Arrow keys ↑↓ / Left Click / Numbers 1-%d / 0=Back)", menu->num_options);
        printf("\033[%d;1H\033[K", rows);
        printf("Select: ");
        fflush(stdout);
        
        int ch = _getch();
        
        // Handle escape sequences (arrow keys, mouse)
        if (ch == 27) {  // ESC character
            int ch2 = _getch();
            
            if (ch2 == '[') {
                int ch3 = _getch();
                
                // Arrow keys
                if (ch3 == 'A') {  // Up arrow
                    selected = (selected - 1 + menu->num_options) % menu->num_options;
                    continue;
                } else if (ch3 == 'B') {  // Down arrow
                    selected = (selected + 1) % menu->num_options;
                    continue;
                } else if (ch3 == 'M') {  // X11 Mouse event (ESC [ M button x y)
                    // Parse: button (1 byte) x (1 byte) y (1 byte)
                    int button_byte = _getch();
                    int mouse_x = _getch() - 33;  // Convert from ASCII
                    int mouse_y = _getch() - 33;  // Convert from ASCII (0-indexed)
                    
                    // Extract button: 0=left, 1=middle, 2=right
                    int button = button_byte - 32;
                    
                    // Only respond to left mouse button (button = 0)
                    if (button == 0) {
                        // Debug: Show clicked coordinates
                        // The menu structure is:
                        // y=0: \n
                        // y=1: ╔═══╗ (top border)
                        // y=2: ║ title ║
                        // y=3: ╠═══╣ (separator)
                        // y=4: ║ item 1 ║ <- First menu item starts here
                        // y=5: ║ item 2 ║
                        // etc.
                        
                        // So menu_item = y - 4 (where y=4 is first item)
                        int menu_item = mouse_y - 4;
                        
                        if (menu_item >= 0 && menu_item < menu->num_options) {
                            selected = menu_item;
                            
                            MenuItem* menu_item_ptr = &menu->options[selected];
                            
                            if (menu_item_ptr->is_submenu) {
                                disable_mouse();
                                RenderMenu(menu_item_ptr->target.submenu);
                                enable_mouse();
                                continue;
                            }

                            if (menu_item_ptr->target.action) {
                                disable_mouse();
                                menu_item_ptr->target.action();
                                enable_mouse();
                                continue;
                            }

                            disable_mouse();
                            return selected + 1;
                        }
                    }
                    continue;
                }
            }
        }
        
        // Handle number input (1-9 or 0)
        if (ch >= '0' && ch <= '9') {
            int choice = ch - '0';
            
            if (choice == 0) {
                // Back option
                disable_mouse();
                return 0;
            }
            
            if (choice < 1 || choice > menu->num_options) {
                continue;
            }
            
            selected = choice - 1;
            
            MenuItem* menu_item = &menu->options[selected];
            
            if (menu_item->is_submenu) {
                disable_mouse();
                RenderMenu(menu_item->target.submenu);
                enable_mouse();
                continue;
            }

            if (menu_item->target.action) {
                disable_mouse();
                menu_item->target.action();
                enable_mouse();
                continue;
            }

            disable_mouse();
            return choice;
        }
        
        // Handle Enter key
        if (ch == ENTER_KEY) {
            MenuItem* menu_item = &menu->options[selected];
            
            if (menu_item->is_submenu) {
                disable_mouse();
                RenderMenu(menu_item->target.submenu);
                enable_mouse();
                continue;
            }

            if (menu_item->target.action) {
                disable_mouse();
                menu_item->target.action();
                enable_mouse();
                continue;
            }

            disable_mouse();
            return selected + 1;
        }
    }
}

// ============================================
// GENERIC DIALOG/MESSAGE FUNCTIONS
// ============================================

void ShowMessage(char* title, char* message) {
    clrscr();
    printf("\n");
    int t_count = 0, b_count = 0;
    char** t_lines = wrap_text(title, box_max_width, &t_count);
    char** b_lines = wrap_text(message, box_max_width, &b_count);
    render_box(t_lines, t_count, b_lines, b_count);
    free_lines(t_lines, t_count);
    free_lines(b_lines, b_count);
    printf("Press Enter to continue...");
    fflush(stdout);
    int ch;
    do { ch = _getch(); } while (ch != ENTER_KEY);
}

void ShowSuccess(char* message) {
    ShowMessage("Success", message);
}

void ShowError(char* message) {
    ShowMessage("Error", message);
}

// Show a warning/info box with an optional fixed width
void WarningPrompt(char* message, int box_width) {
    int old_min = box_min_width;
    int old_max = box_max_width;

    if (box_width > 0) {
        box_min_width = box_width;
        box_max_width = box_width;
    }

    ShowMessage("Warning", message);

    // Restore configured widths
    box_min_width = old_min;
    box_max_width = old_max;
}

// Simple helper to wait for user acknowledgement without printing an extra prompt
void WaitUntilEnterPressed() {
    int ch;
    do { ch = _getch(); } while (ch != ENTER_KEY);
}

char* ShowFormField(char* label) {
    printf("%s: ", label);
    fflush(stdout);
    return InputPrompt();
}

void ShowInfo(char* title, char** info_lines, int num_lines) {
    clrscr();
    printf("\n");
    int t_count = 0;
    char** t_lines = wrap_text(title, box_max_width, &t_count);

    int b_capacity = num_lines * 2 + 4;
    int b_count = 0;
    char** b_lines = malloc(b_capacity * sizeof(char*));
    for (int i = 0; i < num_lines; i++) {
        append_wrapped_lines(info_lines[i], &b_lines, &b_count, &b_capacity);
    }

    render_box(t_lines, t_count, b_lines, b_count);
    free_lines(t_lines, t_count);
    free_lines(b_lines, b_count);

    printf("Press Enter to continue...");
    fflush(stdout);
    int ch;
    do { ch = _getch(); } while (ch != ENTER_KEY);
}

void ShowDataBox(char* title, char** labels, char** values, int num_fields) {
    clrscr();
    printf("\n");
    int t_count = 0;
    char** t_lines = wrap_text(title, box_max_width, &t_count);

    int b_capacity = num_fields * 2 + 4;
    int b_count = 0;
    char** b_lines = malloc(b_capacity * sizeof(char*));
    for (int i = 0; i < num_fields; i++) {
        char line[600];
        snprintf(line, sizeof(line), "%s: %s", labels[i], values[i]);
        append_wrapped_lines(line, &b_lines, &b_count, &b_capacity);
    }

    render_box(t_lines, t_count, b_lines, b_count);
    free_lines(t_lines, t_count);
    free_lines(b_lines, b_count);

    printf("Press Enter to continue...");
    fflush(stdout);
    int ch;
    do { ch = _getch(); } while (ch != ENTER_KEY);
}

void PrintMenuBox(char* title, char** options, int count) {
    clrscr();
    printf("\n");
    int t_count = 0;
    char** t_lines = wrap_text(title, box_max_width, &t_count);

    int b_capacity = count * 2 + 4;
    int b_count = 0;
    char** b_lines = malloc(b_capacity * sizeof(char*));
    for (int i = 0; i < count; i++) {
        append_wrapped_lines(options[i], &b_lines, &b_count, &b_capacity);
    }

    render_box(t_lines, t_count, b_lines, b_count);
    free_lines(t_lines, t_count);
    free_lines(b_lines, b_count);
}

void ShowLineChart(const char* title, double* values, int count, const char* y_label) {
    if (count <= 0) {
        ShowError("Keine Daten zum Anzeigen");
        return;
    }

    clrscr();
    printf("\n");

    // Wrap title
    int t_count = 0;
    char** t_lines = wrap_text((char*)title, box_max_width, &t_count);

    // Find min and max values
    double min_val = values[0];
    double max_val = values[0];
    for (int i = 1; i < count; i++) {
        if (values[i] < min_val) min_val = values[i];
        if (values[i] > max_val) max_val = values[i];
    }

    // Handle case where all values are the same
    if (min_val == max_val) {
        max_val = min_val + 1.0;
    }

    // Chart dimensions
    int chart_height = 12;
    int chart_width = 50;
    
    // Allocate chart lines
    int b_capacity = chart_height + 10;
    int b_count = 0;
    char** b_lines = malloc(b_capacity * sizeof(char*));

    // Pre-calculate positions for all data points
    int* point_rows = malloc(count * sizeof(int));
    int* point_cols = malloc(count * sizeof(int));
    
    for (int j = 0; j < count; j++) {
        // Calculate Y position: normalize to 0..1, then scale to 0..chart_height-1
        double normalized = (values[j] - min_val) / (max_val - min_val);
        // Invert: higher values go to top (lower row numbers)
        point_rows[j] = (int)(normalized * (chart_height - 1) + 0.5);
        // Clamp to valid range
        if (point_rows[j] < 0) point_rows[j] = 0;
        if (point_rows[j] >= chart_height) point_rows[j] = chart_height - 1;
        // Invert for display (row 0 is at top = highest values)
        point_rows[j] = chart_height - 1 - point_rows[j];
        
        // Calculate X position: spread across width
        if (count == 1) {
            point_cols[j] = 10 + chart_width / 2;
        } else {
            point_cols[j] = 10 + (j * chart_width) / (count - 1);
        }
    }

    // Create chart from top to bottom
    for (int i = 0; i < chart_height; i++) {
        char* line = malloc(70);
        memset(line, ' ', 70);

        // Y-axis with labels (top = max, bottom = min)
        double y_val = max_val - (max_val - min_val) * i / (chart_height - 1);
        
        // Write Y-axis label directly into the line
        if (i == 0 || i == chart_height / 2 || i == chart_height - 1) {
            sprintf(line, "%7.1f", y_val);
        } else {
            sprintf(line, "       ");
        }
        line[7] = ' ';  // Ensure space after label
        line[8] = '|';  // Y-axis separator

        // Draw data points that belong on this row
        for (int j = 0; j < count; j++) {
            if (point_rows[j] == i) {
                int x_pos = point_cols[j];
                if (x_pos >= 9 && x_pos < 60) {  // After the Y-axis
                    line[x_pos] = '*';
                }
            }
        }
        
        // Null-terminate at reasonable position
        line[60] = '\0';
        b_lines[b_count++] = line;
    }

    // X-axis
    char* x_axis = malloc(70);
    memset(x_axis, ' ', 70);
    strcpy(x_axis, "        +");
    for (int i = 0; i < chart_width && i + 9 < 60; i++) {
        x_axis[9 + i] = '-';
    }
    x_axis[60] = '\0';
    b_lines[b_count++] = x_axis;

    // X labels
    char* x_labels = malloc(70);
    memset(x_labels, ' ', 70);
    strcpy(x_labels, "        ");
    for (int i = 0; i < count && i < 10; i++) {
        char label[5];
        sprintf(label, "%3d ", i + 1);
        if (9 + i * 4 < 60) {
            strncat(x_labels, label, 4);
        }
    }
    x_labels[60] = '\0';
    b_lines[b_count++] = x_labels;

    // Add y label if provided
    if (y_label && strlen(y_label) > 0) {
        char* label_line = malloc(70);
        snprintf(label_line, 70, "Y: %s", y_label);
        b_lines[b_count++] = label_line;
    }

    // Render box with title and chart
    render_box(t_lines, t_count, b_lines, b_count);

    // Cleanup
    free_lines(t_lines, t_count);
    for (int i = 0; i < b_count; i++) {
        free(b_lines[i]);
    }
    free(b_lines);
    free(point_rows);
    free(point_cols);

    // Wait for user
    printf("\nDrücke Enter um fortzufahren...");
    fflush(stdout);
    getchar();
}

// ============================================
// MULTI-PANEL LAYOUT SYSTEM
// ============================================

ScreenLayout* CreateScreenLayout(int num_panels) {
    ScreenLayout* layout = malloc(sizeof(ScreenLayout));
    layout->panels = malloc(num_panels * sizeof(LayoutPanel));
    layout->num_panels = num_panels;
    layout->active_panel = 0;
    
    // Initialize all panels
    for (int i = 0; i < num_panels; i++) {
        layout->panels[i].x = 0;
        layout->panels[i].y = 0;
        layout->panels[i].width = 0;
        layout->panels[i].height = 0;
        layout->panels[i].padding = 0;
        layout->panels[i].selected = 0;
        layout->panels[i].menu = NULL;
        // Initialize menu stack for back navigation
        layout->panels[i].menu_capacity = 10;
        layout->panels[i].menu_stack = malloc(10 * sizeof(MenuLayout*));
        layout->panels[i].menu_depth = 0;
    }
    
    return layout;
}

// Calculate the actual rendered height of a menu panel
static int calculate_panel_height(MenuLayout* menu) {
    if (!menu) return 0;
    
    int title_count = 0;
    char** title_lines = wrap_text(menu->title, box_max_width, &title_count);
    
    int body_capacity = menu->num_options * 2 + 4;
    int body_count = 0;
    char** body_lines = malloc(body_capacity * sizeof(char*));
    
    // Build body lines
    for (int i = 0; i < menu->num_options; i++) {
        char buffer[600];
        snprintf(buffer, sizeof(buffer), "%d. %s", i + 1, menu->options[i].name);
        append_wrapped_lines(buffer, &body_lines, &body_count, &body_capacity);
    }
    
    // Total height: top border (1) + title lines + separator (1) + body lines + bottom border (1)
    int height = 3 + title_count + body_count;
    
    free_lines(title_lines, title_count);
    free_lines(body_lines, body_count);
    
    return height;
}

void AddPanelToLayout(ScreenLayout* layout, int index, int x, int y, int width, int height, int padding, MenuLayout* menu) {
    if (index >= 0 && index < layout->num_panels) {
        layout->panels[index].x = x;
        layout->panels[index].y = y;
        layout->panels[index].width = width;
        layout->panels[index].height = height;
        layout->panels[index].padding = padding;
        layout->panels[index].menu = menu;
    }
}

// Auto-layout: Arrange panels horizontally
void AutoLayoutHorizontal(ScreenLayout* layout, int start_x, int start_y, int padding) {
    int current_x = start_x;
    
    for (int i = 0; i < layout->num_panels; i++) {
        if (!layout->panels[i].menu) continue;
        
        // Calculate panel width (approximately based on menu content)
        int panel_width = 35;  // Default width
        
        layout->panels[i].x = current_x;
        layout->panels[i].y = start_y;
        layout->panels[i].padding = padding;
        
        // Move to next position (width + padding on both sides)
        current_x += panel_width + (padding * 2);
    }
}

// Auto-layout: Arrange panels vertically
void AutoLayoutVertical(ScreenLayout* layout, int start_x, int start_y, int padding) {
    int current_y = start_y;
    const int max_y = 28;  // Reserve space for instructions at bottom
    
    for (int i = 0; i < layout->num_panels; i++) {
        if (!layout->panels[i].menu) continue;
        
        // Calculate actual rendered height
        int panel_height = calculate_panel_height(layout->panels[i].menu);
        
        // Check if panel would overlap with instructions
        if (current_y + panel_height + padding > max_y) {
            break;  // Stop placing panels if we run out of space
        }
        
        layout->panels[i].x = start_x;
        layout->panels[i].y = current_y;
        layout->panels[i].padding = padding;
        
        // Move to next position: current position + rendered height + padding
        // +1 because the bottom border is at panel->y + panel_height - 1
        current_y += panel_height + padding + 1;
    }
}

// Auto-layout: Arrange panels in a grid
void AutoLayoutGrid(ScreenLayout* layout, int cols, int start_x, int start_y, int padding) {
    int current_x = start_x;
    int current_y = start_y;
    int max_height_in_row = 0;
    int col_count = 0;
    const int max_y = 28;  // Reserve space for instructions at bottom
    
    for (int i = 0; i < layout->num_panels; i++) {
        if (!layout->panels[i].menu) continue;
        
        int panel_width = 35;
        int panel_height = calculate_panel_height(layout->panels[i].menu);
        
        // Check if panel would overlap with instructions
        if (current_y + panel_height + padding > max_y) {
            break;  // Stop placing panels if we run out of space
        }
        
        layout->panels[i].x = current_x;
        layout->panels[i].y = current_y;
        layout->panels[i].padding = padding;
        
        // Track max height in this row
        if (panel_height > max_height_in_row) {
            max_height_in_row = panel_height;
        }
        
        col_count++;
        
        // Move to next column or wrap to next row
        if (col_count >= cols) {
            current_x = start_x;
            current_y += max_height_in_row + padding + 1;
            max_height_in_row = 0;
            col_count = 0;
        } else {
            current_x += panel_width + (padding * 2);
        }
    }
}

/* Release layout panels and their menu stacks. */
void FreeScreenLayout(ScreenLayout* layout) {
    if (layout) {
                for (int i = 0; i < layout->num_panels; i++) {
                    if (layout->panels[i].menu_stack) {
                        free(layout->panels[i].menu_stack);
                    }
                }
        free(layout->panels);
        free(layout);
    }
}

/* Render one panel box with title, items, and selection highlighting. */
static void render_panel_at_position(LayoutPanel* panel, int is_active) {
    if (!panel->menu) return;
    
    printf("\033[%d;%dH", panel->y + 1, panel->x + 1);
    
    MenuLayout* menu = panel->menu;
    int title_count = 0;
    char** title_lines = wrap_text(menu->title, box_max_width, &title_count);
    
    int body_capacity = menu->num_options * 2 + 4;
    int body_count = 0;
    char** body_lines = malloc(body_capacity * sizeof(char*));
    
    for (int i = 0; i < menu->num_options; i++) {
        char buffer[600];
        if (i == panel->selected) {
            snprintf(buffer, sizeof(buffer), ">> %d. %s", i + 1, menu->options[i].name);
        } else {
            snprintf(buffer, sizeof(buffer), "%d. %s", i + 1, menu->options[i].name);
        }
        append_wrapped_lines(buffer, &body_lines, &body_count, &body_capacity);
    }
    
    int width = compute_box_width(title_lines, title_count, body_lines, body_count);
    
    if (is_active) {
        printf("\033[1;33m");  // Bold yellow for active panel
    }
    
    printf("\033[%d;%dH", panel->y + 1, panel->x + 1);
    printf("╔");
    for (int i = 0; i < width + 2; i++) printf("═");
    printf("╗");
    
    for (int i = 0; i < title_count; i++) {
        printf("\033[%d;%dH", panel->y + 2 + i, panel->x + 1);
        printf("║ %-*s ║", width, title_lines[i]);
    }
    
    printf("\033[%d;%dH", panel->y + 2 + title_count, panel->x + 1);
    printf("╠");
    for (int i = 0; i < width + 2; i++) printf("═");
    printf("╣");
    
    for (int i = 0; i < body_count; i++) {
        printf("\033[%d;%dH", panel->y + 3 + title_count + i, panel->x + 1);
        
        if (i == panel->selected) {
            printf("\033[7m");  // Reverse video for selected
            printf("║ %-*s ║", width, body_lines[i]);
            printf("\033[0m");  // Reset
        } else {
            printf("║ %-*s ║", width, body_lines[i]);
        }
    }
    
    printf("\033[%d;%dH", panel->y + 3 + title_count + body_count, panel->x + 1);
    printf("╚");
    for (int i = 0; i < width + 2; i++) printf("═");
    printf("╝");
    
    if (is_active) {
        printf("\033[0m");  // Reset color
    }
    
    free_lines(title_lines, title_count);
    free_lines(body_lines, body_count);
}

/* Render multi-panel layout with keyboard/mouse navigation and per-panel menu stacks. */
int RenderScreenLayout(ScreenLayout* layout) {
    if (!layout || layout->num_panels == 0) return 0;
    
    // Track selected item for each panel
    int* panel_selections = malloc(layout->num_panels * sizeof(int));
    for (int i = 0; i < layout->num_panels; i++) {
        panel_selections[i] = 0;
        layout->panels[i].selected = 0;
    }
    
    enable_mouse();

    // Dynamically enable non-blocking input when any panel has a live update hook
    int dynamic_enabled = 0;
    struct termios saved_term = new_termios;
    
    while (1) {
        clrscr();
        
        // Check dynamic menus and adjust terminal if needed
        int loop_has_dynamic = 0;
        for (int i = 0; i < layout->num_panels; i++) {
            if (layout->panels[i].menu && layout->panels[i].menu->on_update) { loop_has_dynamic = 1; break; }
        }
        if (loop_has_dynamic && !dynamic_enabled) {
            saved_term = new_termios;
            new_termios.c_cc[VMIN] = 0;
            new_termios.c_cc[VTIME] = 1; // 100ms
            tcsetattr(STDIN_FILENO, TCSANOW, &new_termios);
            dynamic_enabled = 1;
        } else if (!loop_has_dynamic && dynamic_enabled) {
            tcsetattr(STDIN_FILENO, TCSANOW, &saved_term);
            dynamic_enabled = 0;
        }

        // Render all panels (run update hooks before drawing)
        for (int i = 0; i < layout->num_panels; i++) {
            if (layout->panels[i].menu && layout->panels[i].menu->on_update) {
                layout->panels[i].menu->on_update(layout->panels[i].menu);
            }
            // Clamp selection to available options after dynamic update
            if (layout->panels[i].menu && layout->panels[i].menu->num_options > 0) {
                int maxSel = layout->panels[i].menu->num_options - 1;
                if (panel_selections[i] > maxSel) panel_selections[i] = maxSel;
                if (panel_selections[i] < 0) panel_selections[i] = 0;
                layout->panels[i].selected = panel_selections[i];
            }
            render_panel_at_position(&layout->panels[i], i == layout->active_panel);
        }
        
         // Show instructions at bottom of terminal
         struct winsize ws_layout; ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws_layout);
         int rows_layout = ws_layout.ws_row > 0 ? ws_layout.ws_row : 30;
         printf("\033[%d;1H\033[K", rows_layout - 1);
         printf("(Tab/N: Next | P: Prev | Arrow keys/Mouse: Navigate | Enter: Select | 0: Back)");
         printf("\033[%d;1H\033[K", rows_layout);
        int sel = panel_selections[layout->active_panel];
        char* selected_name = layout->panels[layout->active_panel].menu->options[sel].name;
         printf("Active: Panel %d | Selected: %d. %s", 
             layout->active_panel + 1, sel + 1, selected_name);
        fflush(stdout);
        
        int ch = _getch();
        if (ch == EOF) {
            // No input; small pause to avoid flicker while refreshing live menus
            if (dynamic_enabled) { usleep(100000); }
            continue;
        }
        
        // Tab key to switch panels / Shift+Tab to go backwards
        if (ch == 9) {  // Tab
            layout->active_panel = (layout->active_panel + 1) % layout->num_panels;
            continue;
        }
        
        // Handle escape sequences (arrow keys, shift+tab, mouse)
        if (ch == 27) {
            int ch2 = _getch();
            if (ch2 == '[') {
                int ch3 = _getch();
                
                // Shift+Tab: Z
                if (ch3 == 'Z') {
                    layout->active_panel = (layout->active_panel - 1 + layout->num_panels) % layout->num_panels;
                    continue;
                } else if (ch3 == '1') {
                    // Detect sequences like ESC [ 1 ; 5 I (Ctrl+Tab) or ESC [ 1 ; 6 I (Ctrl+Shift+Tab)
                    int ch4 = _getch();
                    if (ch4 == ';') {
                        int mod = _getch();  // '5' for Ctrl, '6' for Ctrl+Shift in many terminals
                        int final = _getch();
                        if (final == 'I') {  // Tab keycode with modifiers
                            if (mod == '5') {  // Ctrl+Tab -> next panel
                                layout->active_panel = (layout->active_panel + 1) % layout->num_panels;
                                continue;
                            } else if (mod == '6') {  // Ctrl+Shift+Tab -> previous panel
                                layout->active_panel = (layout->active_panel - 1 + layout->num_panels) % layout->num_panels;
                                continue;
                            }
                        }
                    }
                }
                
                // Arrow keys - navigate within active panel
                if (ch3 == 'A') {  // Up arrow
                    if (panel_selections[layout->active_panel] > 0) {
                        panel_selections[layout->active_panel]--;
                        layout->panels[layout->active_panel].selected = panel_selections[layout->active_panel];
                    }
                    continue;
                } else if (ch3 == 'B') {  // Down arrow
                    if (panel_selections[layout->active_panel] < layout->panels[layout->active_panel].menu->num_options - 1) {
                        panel_selections[layout->active_panel]++;
                        layout->panels[layout->active_panel].selected = panel_selections[layout->active_panel];
                    }
                    continue;
                } else if (ch3 == 'M') {  // X11 mouse event (ESC [ M button x y)
                    int button_byte = _getch();
                    int mouse_x = _getch() - 33;
                    int mouse_y = _getch() - 33;
                    int button = button_byte - 32;

                    if (button == 0) {  // Left click only
                        int clicked_panel = -1;

                        // Detect which panel was clicked based on bounds
                        for (int i = 0; i < layout->num_panels; i++) {
                            LayoutPanel* panel = &layout->panels[i];
                            if (!panel->menu) continue;

                            // Calculate panel dimensions
                            int panel_height = calculate_panel_height(panel->menu);

                            int title_count = 0;
                            char** title_lines = wrap_text(panel->menu->title, box_max_width, &title_count);

                            int body_capacity = panel->menu->num_options * 2 + 4;
                            int body_count = 0;
                            char** body_lines = malloc(body_capacity * sizeof(char*));
                            for (int o = 0; o < panel->menu->num_options; o++) {
                                char buffer[600];
                                if (o == panel->selected) {
                                    snprintf(buffer, sizeof(buffer), ">> %d. %s", o + 1, panel->menu->options[o].name);
                                } else {
                                    snprintf(buffer, sizeof(buffer), "%d. %s", o + 1, panel->menu->options[o].name);
                                }
                                append_wrapped_lines(buffer, &body_lines, &body_count, &body_capacity);
                            }

                            int content_width = compute_box_width(title_lines, title_count, body_lines, body_count);
                            int panel_width = content_width + 4;  // borders + padding used in render

                            free_lines(title_lines, title_count);
                            free_lines(body_lines, body_count);

                            if (mouse_y >= panel->y && mouse_y <= panel->y + panel_height - 1 &&
                                mouse_x >= panel->x && mouse_x <= panel->x + panel_width - 1) {
                                clicked_panel = i;
                                break;
                            }
                        }

                        if (clicked_panel >= 0) {
                            LayoutPanel* panel = &layout->panels[clicked_panel];
                            layout->active_panel = clicked_panel;

                            int title_count = 0;
                            char** title_lines = wrap_text(panel->menu->title, box_max_width, &title_count);
                            free_lines(title_lines, title_count);

                            // First menu item is rendered at row (panel->y + 3 + title_count) 1-based,
                            // mouse coordinates are 0-based, so subtract 2 instead of 3.
                            int menu_item = mouse_y - (panel->y + 2 + title_count);

                            if (menu_item >= 0 && menu_item < panel->menu->num_options) {
                                MenuItem* item = &panel->menu->options[menu_item];

                                panel->selected = menu_item;
                                panel_selections[layout->active_panel] = menu_item;

                                if (item->is_submenu) {
                                    if (panel->menu_depth < panel->menu_capacity) {
                                        panel->menu_stack[panel->menu_depth++] = panel->menu;
                                    }
                                    panel->menu = item->target.submenu;
                                    panel->selected = 0;
                                    panel_selections[layout->active_panel] = 0;
                                } else if (item->target.action) {
                                    disable_mouse();
                                    item->target.action();
                                    enable_mouse();
                                } else {
                                    if (panel->menu_depth > 0) {
                                        panel->menu = panel->menu_stack[--panel->menu_depth];
                                        panel->selected = 0;
                                        panel_selections[layout->active_panel] = 0;
                                    }
                                }
                            }
                        }
                    }
                    continue;
                }
            }
        }
        
        // Number input - select from active panel
        if (ch >= '0' && ch <= '9') {
            int choice = ch - '0';
            
            if (choice == 0) {
                disable_mouse();
                return 0;
            }
            
            MenuLayout* active_menu = layout->panels[layout->active_panel].menu;
            if (active_menu && choice >= 1 && choice <= active_menu->num_options) {
                MenuItem* item = &active_menu->options[choice - 1];
                
                if (item->is_submenu) {
                    // Push current menu onto stack and show submenu in-panel
                    LayoutPanel* panel = &layout->panels[layout->active_panel];
                    if (panel->menu_depth < panel->menu_capacity) {
                        panel->menu_stack[panel->menu_depth++] = panel->menu;
                    }
                    panel->menu = item->target.submenu;
                    panel->selected = 0;
                    panel_selections[layout->active_panel] = 0;
                } else if (item->target.action) {
                    disable_mouse();
                    item->target.action();
                    enable_mouse();
                } else {
                    // No action and no submenu: treat as back when stack available
                    LayoutPanel* panel = &layout->panels[layout->active_panel];
                    if (panel->menu_depth > 0) {
                        panel->menu = panel->menu_stack[--panel->menu_depth];
                        panel->selected = 0;
                        panel_selections[layout->active_panel] = 0;
                    } else {
                        disable_mouse();
                        return choice;
                    }
                }
            }
            continue;
        }
        
        // Enter key - select current item from active panel
        if (ch == ENTER_KEY) {
            LayoutPanel* active_panel = &layout->panels[layout->active_panel];
            MenuLayout* active_menu = active_panel->menu;
            if (active_menu && panel_selections[layout->active_panel] < active_menu->num_options) {
                MenuItem* item = &active_menu->options[panel_selections[layout->active_panel]];
                
                if (item->is_submenu) {
                    // Show submenu in the same panel
                    // Push current menu onto stack
                    if (active_panel->menu_depth < active_panel->menu_capacity) {
                        active_panel->menu_stack[active_panel->menu_depth++] = active_panel->menu;
                    }
                    active_panel->menu = item->target.submenu;
                    active_panel->selected = 0;
                    panel_selections[layout->active_panel] = 0;
                } else if (item->target.action) {
                    disable_mouse();
                    item->target.action();
                    enable_mouse();
                } else {
                    // No action and no submenu: treat as back when stack available
                    if (active_panel->menu_depth > 0) {
                        active_panel->menu = active_panel->menu_stack[--active_panel->menu_depth];
                        active_panel->selected = 0;
                        panel_selections[layout->active_panel] = 0;
                    } else {
                        disable_mouse();
                        free(panel_selections);
                        return panel_selections[layout->active_panel] + 1;
                    }
                }
            }
            continue;
        }
        
        // 0 key to go back or pop submenu
        if (ch == '0') {
            LayoutPanel* active_panel = &layout->panels[layout->active_panel];
            
            // If we're in a submenu, go back to parent
            // Pop from menu stack if we have a history
            if (active_panel->menu_depth > 0) {
                active_panel->menu = active_panel->menu_stack[--active_panel->menu_depth];
                active_panel->selected = 0;
                panel_selections[layout->active_panel] = 0;
                continue;
            }
            
            // Otherwise exit
            disable_mouse();
            if (dynamic_enabled) tcsetattr(STDIN_FILENO, TCSANOW, &saved_term);
            free(panel_selections);
            return 0;
        }
        
        // 'p' key for previous panel (Shift+Tab alternative)
        if (ch == 'p' || ch == 'P') {
            layout->active_panel = (layout->active_panel - 1 + layout->num_panels) % layout->num_panels;
            continue;
        }
        
        // 'n' key for next panel (Tab alternative)
        if (ch == 'n' || ch == 'N') {
            layout->active_panel = (layout->active_panel + 1) % layout->num_panels;
            continue;
        }
    }
}
