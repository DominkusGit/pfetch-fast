/*
 * pfetch-fast - fast system info fetch for Fedora Linux in plain C.
 * Reads kernel/system info via syscalls and /proc /sys /etc, and queries
 * rpmdb.sqlite via dlopen("libsqlite3.so.0") with zero -devel headers needed.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <unistd.h>

#define MAX_INFO_LINES 12
#define LINE_BUF_SIZE  256

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;

#define SQLITE_OK            0
#define SQLITE_ROW           100
#define SQLITE_OPEN_READONLY 0x00000001

typedef int (*fn_sqlite3_open_v2)(const char *, sqlite3 **, int, const char *);
typedef int (*fn_sqlite3_prepare_v2)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
typedef int (*fn_sqlite3_step)(sqlite3_stmt *);
typedef int (*fn_sqlite3_column_int)(sqlite3_stmt *, int);
typedef int (*fn_sqlite3_finalize)(sqlite3_stmt *);
typedef int (*fn_sqlite3_close)(sqlite3 *);

typedef struct {
    char label[16];
    char value[LINE_BUF_SIZE];
    bool is_title;
} info_line_t;

static const char *FEDORA_ART[] = {
    "        ,'''''.",
    "       |   ,.  |",
    "       |  |  '_'",
    "  ,....|  |..",
    ".'  ,_;|   ..'",
    "|  |   |  |",
    "|  ',_,'  |",
    " '.     ,'",
    "   '''''",
};
#define ART_LINES (sizeof(FEDORA_ART) / sizeof(FEDORA_ART[0]))

static size_t read_trimmed(const char *path, char *buf, size_t cap) {
    FILE *fp = fopen(path, "re");
    if (!fp) {
        buf[0] = '\0';
        return 0;
    }
    size_t n = fread(buf, 1, cap - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' ||
                     buf[n - 1] == ' '  || buf[n - 1] == '\t')) {
        buf[--n] = '\0';
    }
    size_t start = 0;
    while (buf[start] == ' ' || buf[start] == '\t') {
        start++;
    }
    if (start > 0) {
        n -= start;
        memmove(buf, buf + start, n + 1);
    }
    return n;
}

static void get_os(char *out, size_t cap) {
    FILE *fp = fopen("/etc/os-release", "re");
    if (!fp) {
        snprintf(out, cap, "Linux");
        return;
    }
    char line[256];
    char fallback[128] = "";
    while (fgets(line, sizeof(line), fp)) {
        const char *val = NULL;
        bool is_pretty = false;
        if (strncmp(line, "PRETTY_NAME=", 12) == 0) {
            val = line + 12;
            is_pretty = true;
        } else if (strncmp(line, "NAME=", 5) == 0 && fallback[0] == '\0') {
            val = line + 5;
        } else {
            continue;
        }
        size_t len = strlen(val);
        while (len > 0 && (val[len - 1] == '\n' || val[len - 1] == '\r')) {
            len--;
        }
        if (len >= 2 && ((val[0] == '"' && val[len - 1] == '"') ||
                         (val[0] == '\'' && val[len - 1] == '\''))) {
            val++;
            len -= 2;
        }
        if (is_pretty) {
            snprintf(out, cap, "%.*s", (int)len, val);
            fclose(fp);
            return;
        }
        snprintf(fallback, sizeof(fallback), "%.*s", (int)len, val);
    }
    fclose(fp);
    snprintf(out, cap, "%s", fallback[0] ? fallback : "Linux");
}

static bool is_dmi_placeholder(const char *s) {
    if (!s || !*s) {
        return true;
    }
    static const char *const bad[] = {
        "O.E.M.", "To Be", "Default", "System Product",
        "System Version", "None", "Undefined", "Not Specified",
        "INVALID", "0123456789"
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        if (strstr(s, bad[i])) {
            return true;
        }
    }
    return false;
}

static void get_host(char *out, size_t cap) {
    char pn[128], pv[128], bn[128];
    read_trimmed("/sys/devices/virtual/dmi/id/product_name", pn, sizeof(pn));
    read_trimmed("/sys/devices/virtual/dmi/id/product_version", pv, sizeof(pv));

    bool pn_bad = is_dmi_placeholder(pn);
    bool pv_bad = is_dmi_placeholder(pv);

    if (!pn_bad && !pv_bad) {
        snprintf(out, cap, "%s %s", pn, pv);
        return;
    }
    if (!pn_bad) {
        snprintf(out, cap, "%s", pn);
        return;
    }
    read_trimmed("/sys/devices/virtual/dmi/id/board_name", bn, sizeof(bn));
    if (!is_dmi_placeholder(bn)) {
        snprintf(out, cap, "%s", bn);
        return;
    }
    out[0] = '\0';
}

static void get_uptime(long sec, char *out, size_t cap) {
    if (sec < 0) {
        sec = 0;
    }
    long d = sec / 86400;
    long h = (sec / 3600) % 24;
    long m = (sec / 60) % 60;
    size_t pos = 0;
    out[0] = '\0';

    if (d > 0) {
        pos += (size_t)snprintf(out + pos, cap - pos, "%ldd ", d);
    }
    if (h > 0 && pos < cap) {
        pos += (size_t)snprintf(out + pos, cap - pos, "%ldh ", h);
    }
    if (m > 0 && pos < cap) {
        pos += (size_t)snprintf(out + pos, cap - pos, "%ldm", m);
    }
    if (pos == 0) {
        snprintf(out, cap, "0m");
    } else if (out[pos - 1] == ' ') {
        out[pos - 1] = '\0';
    }
}

static int query_sqlite_count(sqlite3 *db, fn_sqlite3_prepare_v2 p_prepare,
                              fn_sqlite3_step p_step, fn_sqlite3_column_int p_col,
                              fn_sqlite3_finalize p_fin, const char *sql) {
    sqlite3_stmt *stmt = NULL;
    if (p_prepare(db, sql, -1, &stmt, NULL) != SQLITE_OK || !stmt) {
        return -1;
    }
    int count = -1;
    if (p_step(stmt) == SQLITE_ROW) {
        count = p_col(stmt, 0);
    }
    p_fin(stmt);
    return count;
}

static int count_rpm_packages(void) {
    static const char *const db_paths[] = {
        "/var/lib/rpm/rpmdb.sqlite",
        "/usr/lib/sysimage/rpm/rpmdb.sqlite"
    };
    const char *db_path = NULL;
    for (size_t i = 0; i < sizeof(db_paths) / sizeof(db_paths[0]); i++) {
        if (access(db_paths[i], R_OK) == 0) {
            db_path = db_paths[i];
            break;
        }
    }

    if (db_path) {
        void *lib = dlopen("libsqlite3.so.0", RTLD_LAZY);
        if (lib) {
            fn_sqlite3_open_v2 p_open       = (fn_sqlite3_open_v2)dlsym(lib, "sqlite3_open_v2");
            fn_sqlite3_prepare_v2 p_prepare = (fn_sqlite3_prepare_v2)dlsym(lib, "sqlite3_prepare_v2");
            fn_sqlite3_step p_step          = (fn_sqlite3_step)dlsym(lib, "sqlite3_step");
            fn_sqlite3_column_int p_col     = (fn_sqlite3_column_int)dlsym(lib, "sqlite3_column_int");
            fn_sqlite3_finalize p_fin       = (fn_sqlite3_finalize)dlsym(lib, "sqlite3_finalize");
            fn_sqlite3_close p_close        = (fn_sqlite3_close)dlsym(lib, "sqlite3_close");

            if (p_open && p_prepare && p_step && p_col && p_fin && p_close) {
                sqlite3 *db = NULL;
                if (p_open(db_path, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK && db) {
                    /* Name_key_idx covering-index scan is ~95x faster than scanning Packages. */
                    int count = query_sqlite_count(
                        db, p_prepare, p_step, p_col, p_fin,
                        "SELECT count(*) FROM Name");
                    if (count < 0) {
                        count = query_sqlite_count(
                            db, p_prepare, p_step, p_col, p_fin,
                            "SELECT count(*) FROM Packages");
                    }
                    p_close(db);
                    dlclose(lib);
                    if (count >= 0) {
                        return count;
                    }
                } else if (db) {
                    p_close(db);
                }
            }
            dlclose(lib);
        }
    }

    /* Slow fallback when libsqlite3.so.0 or rpmdb.sqlite is unavailable. */
    FILE *fp = popen("rpm -qa 2>/dev/null", "r");
    if (!fp) {
        return -1;
    }
    char buf[256];
    int count = 0;
    while (fgets(buf, sizeof(buf), fp)) {
        count++;
    }
    pclose(fp);
    return count > 0 ? count : -1;
}

static int count_flatpak_dir(const char *dir_path) {
    DIR *d = opendir(dir_path);
    if (!d) {
        return 0;
    }
    int dfd = dirfd(d);
    int count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        struct stat st;
        if (fstatat(dfd, ent->d_name, &st, 0) == 0 && S_ISDIR(st.st_mode)) {
            count++;
        }
    }
    closedir(d);
    return count;
}

static int count_flatpaks(void) {
    int total = count_flatpak_dir("/var/lib/flatpak/app");
    const char *home = getenv("HOME");
    if (home && *home) {
        char user_dir[PATH_MAX];
        int n = snprintf(user_dir, sizeof(user_dir), "%s/.local/share/flatpak/app", home);
        if (n > 0 && (size_t)n < sizeof(user_dir)) {
            total += count_flatpak_dir(user_dir);
        }
    }
    return total;
}

static void get_packages(char *out, size_t cap) {
    int rpm = count_rpm_packages();
    int flatpak = count_flatpaks();

    if (rpm >= 0 && flatpak > 0) {
        snprintf(out, cap, "%d (rpm), %d (flatpak)", rpm, flatpak);
    } else if (rpm >= 0) {
        snprintf(out, cap, "%d", rpm);
    } else if (flatpak > 0) {
        snprintf(out, cap, "%d (flatpak)", flatpak);
    } else {
        out[0] = '\0';
    }
}

static void get_memory(char *out, size_t cap) {
    FILE *fp = fopen("/proc/meminfo", "re");
    if (!fp) {
        out[0] = '\0';
        return;
    }
    long mem_total = -1;
    long mem_avail = -1;
    char line[128];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "MemTotal:", 9) == 0) {
            mem_total = strtol(line + 9, NULL, 10);
        } else if (strncmp(line, "MemAvailable:", 13) == 0) {
            mem_avail = strtol(line + 13, NULL, 10);
        }
        if (mem_total >= 0 && mem_avail >= 0) {
            break;
        }
    }
    fclose(fp);
    if (mem_total <= 0) {
        out[0] = '\0';
        return;
    }
    if (mem_avail < 0 || mem_avail > mem_total) {
        mem_avail = 0;
    }
    snprintf(out, cap, "%ldM / %ldM", (mem_total - mem_avail) / 1024, mem_total / 1024);
}

static int parse_color(const char *env_name, int fallback) {
    const char *v = getenv(env_name);
    if (!v || !*v) {
        return fallback;
    }
    char *end = NULL;
    long c = strtol(v, &end, 10);
    if (end == v || *end != '\0' || c < 0 || c > 7) {
        return fallback;
    }
    return (int)c;
}

static void add_line(info_line_t *lines, size_t *n, const char *label,
                     const char *value, bool is_title) {
    if (*n >= MAX_INFO_LINES || !value || !*value) {
        return;
    }
    snprintf(lines[*n].label, sizeof(lines[*n].label), "%s", label);
    snprintf(lines[*n].value, sizeof(lines[*n].value), "%s", value);
    lines[*n].is_title = is_title;
    (*n)++;
}

int main(void) {
    struct utsname u;
    if (uname(&u) != 0) {
        snprintf(u.nodename, sizeof(u.nodename), "localhost");
        snprintf(u.release, sizeof(u.release), "unknown");
    }

    struct sysinfo si;
    long uptime_sec = (sysinfo(&si) == 0) ? si.uptime : 0;

    const char *user = getenv("USER");
    if (!user || !*user) {
        user = getenv("LOGNAME");
    }
    if (!user || !*user) {
        user = "user";
    }

    const char *pf_info = getenv("PF_INFO");
    if (!pf_info || !*pf_info) {
        pf_info = "ascii title os host kernel uptime pkgs memory";
    }

    bool show_ascii = false;
    bool no_color = getenv("NO_COLOR") != NULL;
    int col1 = parse_color("PF_COL1", 4); /* blue */
    int col2 = parse_color("PF_COL2", 5); /* magenta */

    info_line_t lines[MAX_INFO_LINES];
    size_t nlines = 0;

    char info_copy[256];
    snprintf(info_copy, sizeof(info_copy), "%s", pf_info);
    char *saveptr = NULL;
    for (char *tok = strtok_r(info_copy, " \t", &saveptr); tok;
         tok = strtok_r(NULL, " \t", &saveptr)) {
        char buf[LINE_BUF_SIZE] = "";
        if (strcmp(tok, "ascii") == 0) {
            show_ascii = true;
        } else if (strcmp(tok, "title") == 0) {
            snprintf(buf, sizeof(buf), "%s@%s", user, u.nodename);
            add_line(lines, &nlines, "", buf, true);
        } else if (strcmp(tok, "os") == 0) {
            get_os(buf, sizeof(buf));
            add_line(lines, &nlines, "os", buf, false);
        } else if (strcmp(tok, "host") == 0) {
            get_host(buf, sizeof(buf));
            add_line(lines, &nlines, "host", buf, false);
        } else if (strcmp(tok, "kernel") == 0) {
            add_line(lines, &nlines, "kernel", u.release, false);
        } else if (strcmp(tok, "uptime") == 0) {
            get_uptime(uptime_sec, buf, sizeof(buf));
            add_line(lines, &nlines, "uptime", buf, false);
        } else if (strcmp(tok, "pkgs") == 0) {
            get_packages(buf, sizeof(buf));
            add_line(lines, &nlines, "pkgs", buf, false);
        } else if (strcmp(tok, "memory") == 0) {
            get_memory(buf, sizeof(buf));
            add_line(lines, &nlines, "memory", buf, false);
        } else if (strcmp(tok, "shell") == 0) {
            const char *sh = getenv("SHELL");
            if (sh && *sh) {
                const char *base = strrchr(sh, '/');
                add_line(lines, &nlines, "shell", base ? base + 1 : sh, false);
            }
        } else if (strcmp(tok, "de") == 0 || strcmp(tok, "wm") == 0) {
            const char *de = getenv("XDG_CURRENT_DESKTOP");
            if (!de || !*de) {
                de = getenv("DESKTOP_SESSION");
            }
            if (de && *de) {
                add_line(lines, &nlines, tok, de, false);
            }
        }
    }

    char out[4096];
    size_t pos = 0;
    size_t cap = sizeof(out);
    size_t total_rows = show_ascii ? (ART_LINES > nlines ? ART_LINES : nlines) : nlines;

    for (size_t i = 0; i < total_rows && pos < cap - 1; i++) {
        if (show_ascii) {
            const char *art = (i < ART_LINES) ? FEDORA_ART[i] : "";
            if (no_color) {
                pos += (size_t)snprintf(out + pos, cap - pos, "%-20s", art);
            } else {
                pos += (size_t)snprintf(out + pos, cap - pos,
                                        "\033[1;3%dm%-20s\033[0m", col1, art);
            }
        }

        if (i < nlines && pos < cap - 1) {
            if (lines[i].is_title) {
                char *at = strchr(lines[i].value, '@');
                if (no_color || !at) {
                    pos += (size_t)snprintf(out + pos, cap - pos, "%s", lines[i].value);
                } else {
                    *at = '\0';
                    pos += (size_t)snprintf(
                        out + pos, cap - pos,
                        "\033[1;3%dm%s\033[1;3%dm@\033[1;3%dm%s\033[0m",
                        col2, lines[i].value, col1, col2, at + 1);
                }
            } else {
                if (no_color) {
                    pos += (size_t)snprintf(out + pos, cap - pos,
                                            "%-7s%s", lines[i].label, lines[i].value);
                } else {
                    pos += (size_t)snprintf(out + pos, cap - pos,
                                            "\033[1;3%dm%-7s\033[0m%s",
                                            col1, lines[i].label, lines[i].value);
                }
            }
        }
        if (pos < cap - 1) {
            out[pos++] = '\n';
        }
    }

    fwrite(out, 1, pos, stdout);
    return 0;
}
