#ifndef NOVAFETCH_SYSINFO_H
#define NOVAFETCH_SYSINFO_H

#include <stdint.h>
#include <time.h>

#define MAX_DRIVES 16
#define NAME_LEN   64
#define LABEL_LEN  32

typedef struct {
    char label[LABEL_LEN];   /* mount point, e.g. "/" or "/Volumes/Data" */
    uint64_t used_bytes;
    uint64_t total_bytes;
} DriveInfo;

typedef struct {
    char username[NAME_LEN];

    char cpu_brand[128];
    int cpu_cores;
    int cpu_threads;
    double cpu_ghz;      /* 0 if unavailable (e.g. Apple Silicon) */

    char gpu_name[128];
    int gpu_discrete;    /* 1 = discrete, 0 = integrated/unified */
    uint64_t gpu_mem_bytes;

    uint64_t ram_used_bytes;
    uint64_t ram_total_bytes;

    uint64_t swap_used_bytes;
    uint64_t swap_total_bytes;

    DriveInfo drives[MAX_DRIVES];
    int drive_count;

    time_t login_time;
    time_t boot_time;
    time_t now;
} SysInfo;

void sysinfo_collect(SysInfo *info);

#endif
