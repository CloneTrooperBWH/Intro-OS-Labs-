#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <unistd.h>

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

int cmp(const void* a, const void* b) {
    const Process *p1 = (const Process*) a;
    const Process *p2 = (const Process*) b;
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

int main(int argc, char *argv[]) {
    const char *state_filter = NULL;
    int pid_filter = -1;
    int opt;
    while ((opt = getopt(argc, argv, "s:p:")) != -1) {
        switch (opt) {
            case 's':
                state_filter = optarg;
                break;
            case 'p':
                if (!is_digits(optarg)) {
                    fprintf(stderr, "Invalid PID: %s\n", optarg);
                    return 2;
                }
                pid_filter = atoi(optarg);
                break;
            default:
                fprintf(stderr, "Usage: %s [-s STATES] [-p PID]\n", argv[0]);
                return 2;
        }
    }
    if (optind < argc) {
        fprintf(stderr, "Usage: %s [-s STATES] [-p PID]\n", argv[0]);
        return 2;
    }
    DIR *dir = opendir("/proc");
    if (!dir) {
        perror("Failed to open /proc");
        return 1;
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
        if (pid_filter != -1 && pid != pid_filter) {
            continue;
        }
        Process p;
        if (getinfo(pid, &p)) {
            if (state_filter && strchr(state_filter, p.state) == NULL) {
                continue;
            }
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
                    return 1;
                }
                procs = tmp;
                cap = newcap;
            }
            procs[cnt++] = p;
        }
    }
    closedir(dir);
    if (pid_filter != -1 && cnt == 0) {
        fprintf(stderr, "Process with PID %d not found\n", pid_filter);
        free(procs);
        return 3;
    }
    if (cnt) {
        qsort(procs, cnt, sizeof(Process), cmp);
    }
    printf("%5s %5s %c %8s %-15s %s\n", "PID", "PPID", 'S', "RSS(KiB)", "NAME", "CMD");
    for (size_t i = 0; i < cnt; i++) {
        printf("%5d %5d %c %8ld %-15s %s\n",
               procs[i].pid,
               procs[i].ppid,
               procs[i].state,
               procs[i].rss,
               procs[i].name,
               procs[i].cmd);
    }
    printf("Total: %zu\n", cnt);
    free(procs);
    return 0;
}
