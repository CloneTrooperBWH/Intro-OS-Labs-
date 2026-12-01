#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <unistd.h>
#include <signal.h>

volatile sig_atomic_t stop = 0;

void sig_handler(int sig) {
    (void)sig;
    stop = 1;
}

typedef struct {
    int pid;
    int ppid;
    char state;
    long rss;
    char name[256];
    char cmd[260];
} Process;

int is_digits(const char *str) {
    if (!str || !*str) {
        return 0;
    }
    for (int i = 0; str[i]; i++) {
        if (!isdigit((unsigned char)str[i])) {
            return 0;
        }
    }
    return 1;
}

int cmp(const void *a, const void *b) {
    const Process *p1 = (const Process *)a;
    const Process *p2 = (const Process *)b;
    return p1->pid - p2->pid;
}

void getcmd(int pid, const char *name, char *cmd, size_t maxlen) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    FILE *f = fopen(path, "r");
    char buf[512];
    size_t n = 0;
    if (f) {
        n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
    }
    while (n > 0 && buf[n - 1] == '\0') {
        n--;
    }
    if (n == 0) {
        snprintf(cmd, maxlen, "[%s]", name);
        return;
    }
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == '\0') {
            buf[i] = ' ';
        }
    }
    buf[n] = '\0';
    strncpy(cmd, buf, 60);
    cmd[60] = '\0';
}

int getinfo(int pid, Process *proc) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/status", pid);
    FILE *f = fopen(path, "r");
    if (!f) {
        return 0;
    }
    proc->pid = pid;
    proc->ppid = 0;
    proc->state = '?';
    proc->rss = 0;
    strcpy(proc->name, "unknown");
    char line[512];
    int cnt = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "Name:", 5) == 0) {
            sscanf(line + 5, " %255s", proc->name);
            cnt++;
        }
        else if (strncmp(line, "State:", 6) == 0) {
            sscanf(line + 6, " %c", &proc->state);
            cnt++;
        }
        else if (strncmp(line, "PPid:", 5) == 0) {
            sscanf(line + 5, " %d", &proc->ppid);
            cnt++;
        }
        else if (strncmp(line, "VmRSS:", 6) == 0) {
            sscanf(line + 6, " %ld", &proc->rss);
            cnt++;
        }
        if (cnt == 4) {
            break;
        }
    }
    fclose(f);
    getcmd(pid, proc->name, proc->cmd, sizeof(proc->cmd));
    return 1;
}

int collect(Process **out, size_t *out_cnt) {
    DIR *dir = opendir("/proc");
    if (!dir) {
        perror("Failed to open /proc");
        return 0;
    }
    Process *procs = NULL;
    size_t cnt = 0;
    size_t cap = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (!is_digits(entry->d_name)) {
            continue;
        }
        int pid = atoi(entry->d_name);
        Process p;
        if (getinfo(pid, &p)) {
            if (cnt >= cap) {
                size_t newcap;
                if (!cap) {
                    newcap = 64;
                }
                else {
                    newcap = cap * 2;
                }
                Process *tmp = realloc(procs, newcap * sizeof(Process));
                if (!tmp) {
                    fprintf(stderr, "Memory allocation error\n");
                    free(procs);
                    closedir(dir);
                    return 0;
                }
                procs = tmp;
                cap = newcap;
            }
            procs[cnt++] = p;
        }
    }
    closedir(dir);
    if (cnt) {
        qsort(procs, cnt, sizeof(Process), cmp);
    }
    *out = procs;
    *out_cnt = cnt;
    return 1;
}

void print_node(const Process *procs, size_t cnt, size_t idx, int depth) {
    for (int d = 0; d < depth; d++) {
        printf("  ");
    }
    if (procs[idx].state == 'T' || procs[idx].state == 'Z') {
        printf("%d %s [%c]\n", procs[idx].pid, procs[idx].name, procs[idx].state);
    }
    else {
        printf("%d %s\n", procs[idx].pid, procs[idx].name);
    }
    int pid = procs[idx].pid;
    for (size_t i = 0; i < cnt; i++) {
        if (procs[i].ppid == pid && procs[i].pid != pid) {
            print_node(procs, cnt, i, depth + 1);
        }
    }
}

void print_tree(const Process *procs, size_t cnt) {
    for (size_t i = 0; i < cnt; i++) {
        int ppid = procs[i].ppid;
        int has_parent = 0;
        if (ppid != 0 && ppid != procs[i].pid) {
            for (size_t j = 0; j < cnt; j++) {
                if (procs[j].pid == ppid) {
                    has_parent = 1;
                    break;
                }
            }
        }
        if (!has_parent) {
            print_node(procs, cnt, i, 0);
        }
    }
}

int print_table(const Process *procs, size_t cnt, const char *state_filter, int pid_filter) {
    size_t matched = 0;
    for (size_t i = 0; i < cnt; i++) {
        if (pid_filter != -1 && procs[i].pid != pid_filter) {
            continue;
        }
        if (state_filter && strchr(state_filter, procs[i].state) == NULL) {
            continue;
        }
        matched++;
    }
    if (pid_filter != -1 && matched == 0) {
        fprintf(stderr, "Process with PID %d not found\n", pid_filter);
        return 3;
    }
    printf("%7s %7s %-2s %12s %-24s %s\n", "PID", "PPID", "S", "RSS(KiB)", "NAME", "CMD");
    for (size_t i = 0; i < cnt; i++) {
        if (pid_filter != -1 && procs[i].pid != pid_filter) {
            continue;
        }
        if (state_filter && strchr(state_filter, procs[i].state) == NULL) {
            continue;
        }
        printf("%7d %7d %-2c %12ld %-24.24s %s\n",
               procs[i].pid,
               procs[i].ppid,
               procs[i].state,
               procs[i].rss,
               procs[i].name,
               procs[i].cmd);
    }
    printf("Total: %zu\n", matched);
    return 0;
}

int main(int argc, char *argv[]) {
    const char *state_filter = NULL;
    int pid_filter = -1;
    int tree_mode = 0;
    int watch_sec = 0;
    int opt;
    while ((opt = getopt(argc, argv, "s:p:tw:")) != -1) {
        switch (opt) {
            case 's':
                state_filter = optarg;
                break;
            case 'p':
                if (!is_digits(optarg) || atoi(optarg) <= 0 || atoi(optarg) > 4194304) {
                    fprintf(stderr, "Invalid PID: %s\n", optarg);
                    return 2;
                }
                pid_filter = atoi(optarg);
                break;
            case 't':
                tree_mode = 1;
                break;
            case 'w':
                if (!is_digits(optarg) || atoi(optarg) <= 0) {
                    fprintf(stderr, "Invalid interval: %s\n", optarg);
                    return 2;
                }
                watch_sec = atoi(optarg);
                break;
            default:
                fprintf(stderr, "Usage: %s [-s STATES] [-p PID] [-t] [-w SEC]\n", argv[0]);
                return 2;
        }
    }
    if (optind < argc) {
        fprintf(stderr, "Usage: %s [-s STATES] [-p PID] [-t] [-w SEC]\n", argv[0]);
        return 2;
    }
    if (tree_mode) {
        Process *procs = NULL;
        size_t cnt = 0;
        if (!collect(&procs, &cnt)) {
            return 1;
        }
        print_tree(procs, cnt);
        free(procs);
        return 0;
    }
    if (watch_sec > 0) {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = sig_handler;
        sigaction(SIGINT, &sa, NULL);
        while (!stop) {
            printf("\033[H\033[J");
            Process *procs = NULL;
            size_t cnt = 0;
            if (!collect(&procs, &cnt)) {
                return 1;
            }
            int ret = print_table(procs, cnt, state_filter, pid_filter);
            free(procs);
            fflush(stdout);
            if (ret != 0) {
                return ret;
            }
            if (stop) {
                break;
            }
            sleep((unsigned int)watch_sec);
        }
        fprintf(stderr, "\nbye\n");
        return 130;
    }
    Process *procs = NULL;
    size_t cnt = 0;
    if (!collect(&procs, &cnt)) {
        return 1;
    }
    int ret = print_table(procs, cnt, state_filter, pid_filter);
    free(procs);
    return ret;
}
