#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>

typedef struct {
    int pid;
    int ppid;
    char state;
    char name[256];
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

int getinfo(int pid, Process* proc) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/status", pid);
    FILE *f = fopen(path, "r");
    if (!f) {
        return 0;
    }
    proc->pid = pid;
    proc->ppid = 0;
    proc->state = '?';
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
        if (cnt == 3) {
            break;
        }
    }
    fclose(f);
    return 1;
}

int main() {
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
                    fprintf(stderr, "\n");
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
    if (cnt) {
        qsort(procs, cnt, sizeof(Process), cmp);
    }
    printf("%5s %5s %c %s\n", "PID", "PPID", 'S', "NAME");
    for (size_t i = 0; i < cnt; i++) {
        printf("%5d %5d %c %s\n", procs[i].pid, procs[i].ppid, procs[i].state, procs[i].name);
    }
    free(procs);
    return 0;
}
