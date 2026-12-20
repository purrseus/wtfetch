#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>

#include "sysinfo.h"
#include "ascii_art.h"
#include "colors.h"

#define MAX_LINES 64
#define LINE_LEN  256
#define BAR_WIDTH 20

static char g_lines[MAX_LINES][LINE_LEN];
static int g_line_count = 0;

static void push(const char *fmt, ...) {
    if (g_line_count >= MAX_LINES) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_lines[g_line_count], LINE_LEN, fmt, ap);
    va_end(ap);
    g_line_count++;
}

static const double GiB = 1024.0 * 1024.0 * 1024.0;
static const double MiB = 1024.0 * 1024.0;

/* Footer closing a box: "└──…──┘", `width` columns wide (same as its header). */
static void push_box_bottom(int width) {
    char line[LINE_LEN];
    int n = 0;
    n += snprintf(line + n, sizeof(line) - n, "%s\xE2\x94\x94", COL_BOX);
    for (int i = 0; i < width - 2; i++) n += snprintf(line + n, sizeof(line) - n, "\xE2\x94\x80");
    snprintf(line + n, sizeof(line) - n, "\xE2\x94\x98%s", RESET);
    push("%s", line);
}

static void format_size(uint64_t bytes, char *out, size_t out_len) {
    double b = (double)bytes;
    if (b < GiB) {
        snprintf(out, out_len, "%.2f MiB", b / MiB);
    } else {
        snprintf(out, out_len, "%.2f GiB", b / GiB);
    }
}

static void format_bar(double pct, char *out, size_t out_len) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int filled = (int)((pct / 100.0) * BAR_WIDTH + 0.5);

    char bar[256];
    bar[0] = '\0';
    strcat(bar, COL_BAR_FULL);
    for (int i = 0; i < filled; i++) strcat(bar, "\xE2\x96\x88"); /* "█" */
    strcat(bar, COL_BAR_EMPTY);
    for (int i = filled; i < BAR_WIDTH; i++) strcat(bar, "\xC2\xB7"); /* "·" */
    strcat(bar, COL_VALUE);

    snprintf(out, out_len, "[%s] %3.0f%%", bar, pct);
}

static void format_datetime(time_t t, char *out, size_t out_len) {
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(out, out_len, "%Y-%m-%d %H:%M:%S", &tmv);
}

static void build_lines(const SysInfo *info) {
    const char *name = info->username;

    char buf1[64], buf2[64], bar[128];

    push("");
    push(COL_VALUE "Hey, " COL_NAME "%s" RESET, name);
    push("");

    /* ---- Hardware ---- */
    push(COL_BOX "\xE2\x94\x8C\xE2\x94\x80 " COL_HEADER "Hardware" COL_BOX
         " \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x90" RESET);

    if (info->cpu_ghz > 0.0) {
        push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "CPU   " COL_VALUE
             "%s (%dC / %dT) @ %.2f GHz" RESET,
             info->cpu_brand, info->cpu_cores, info->cpu_threads, info->cpu_ghz);
    } else {
        push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "CPU   " COL_VALUE
             "%s (%dC / %dT)" RESET,
             info->cpu_brand, info->cpu_cores, info->cpu_threads);
    }

    if (info->gpu_mem_bytes > 0) {
        format_size(info->gpu_mem_bytes, buf1, sizeof(buf1));
        push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "GPU   " COL_VALUE
             "%s [%s] // %s" RESET,
             info->gpu_name, info->gpu_discrete ? "Discrete" : "Integrated", buf1);
    } else {
        push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "GPU   " COL_VALUE
             "%s [%s]" RESET,
             info->gpu_name, info->gpu_discrete ? "Discrete" : "Integrated");
    }

    format_size(info->ram_used_bytes, buf1, sizeof(buf1));
    format_size(info->ram_total_bytes, buf2, sizeof(buf2));
    format_bar(info->ram_total_bytes ? (100.0 * info->ram_used_bytes / info->ram_total_bytes) : 0, bar, sizeof(bar));
    push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "RAM   " COL_VALUE "%s / %s %s" RESET, buf1, buf2, bar);

    format_size(info->swap_used_bytes, buf1, sizeof(buf1));
    format_size(info->swap_total_bytes, buf2, sizeof(buf2));
    format_bar(info->swap_total_bytes ? (100.0 * info->swap_used_bytes / info->swap_total_bytes) : 0, bar, sizeof(bar));
    push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "SWAP  " COL_VALUE "%s / %s %s" RESET, buf1, buf2, bar);

    for (int i = 0; i < info->drive_count; i++) {
        const DriveInfo *d = &info->drives[i];
        format_size(d->used_bytes, buf1, sizeof(buf1));
        format_size(d->total_bytes, buf2, sizeof(buf2));
        format_bar(100.0 * d->used_bytes / d->total_bytes, bar, sizeof(bar));
        push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "DRIVE " COL_VALUE "%s %s / %s %s" RESET,
             d->label, buf1, buf2, bar);
    }
    push_box_bottom(30);

    push("");

    /* ---- Session ---- */
    push(COL_BOX "\xE2\x94\x8C\xE2\x94\x80 " COL_HEADER "Session" COL_BOX
         " \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x90" RESET);
    format_datetime(info->login_time, buf1, sizeof(buf1));
    push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "LOGIN " COL_VALUE "%s // %s" RESET, name, buf1);
    push_box_bottom(30);

    push("");

    /* ---- Uptime / Date ---- */
    push(COL_BOX "\xE2\x94\x8C\xE2\x94\x80 " COL_HEADER "Uptime / Date" COL_BOX
         " \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x90" RESET);
    long uptime_sec = (long)(info->now - info->boot_time);
    long up_h = uptime_sec / 3600;
    long up_m = (uptime_sec % 3600) / 60;
    push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "UPTIME" COL_VALUE " %ld hours, %ld mins" RESET, up_h, up_m);
    format_datetime(info->boot_time, buf1, sizeof(buf1));
    push(COL_BOX "\xE2\x94\x9C\xE2\x94\x80 " COL_LABEL "DATE  " COL_VALUE " %s" RESET, buf1);
    push_box_bottom(30);

    push("");

    /* 8 standard ANSI colors as dots — the shell's own palette. */
    char dots[256] = "";
    const char *codes[8] = {FG_GRAY, FG_RED, FG_GREEN, FG_YELLOW, FG_BLUE, FG_MAGENTA, FG_CYAN, FG_WHITE};
    for (int i = 0; i < 8; i++) {
        strcat(dots, codes[i]);
        strcat(dots, "\xE2\x97\x8F "); /* "● " */
    }
    strcat(dots, RESET);
    push("%s", dots);
}

int main(void) {
    SysInfo info;
    sysinfo_collect(&info);
    build_lines(&info);

    int rows = FLOWER_LINES > g_line_count ? FLOWER_LINES : g_line_count;

    printf("\n");
    for (int i = 0; i < rows; i++) {
        const char *flower = i < FLOWER_LINES ? FLOWER_ART[i] : "";
        int cols = 0; /* count UTF-8 code points, not bytes, so multibyte glyphs pad correctly */
        for (const char *c = flower; *c; c++) if (((unsigned char)*c & 0xC0) != 0x80) cols++;
        printf(COL_FLOWER "%s%*s" RESET "  ", flower, cols < FLOWER_WIDTH ? FLOWER_WIDTH - cols : 0, "");
        if (i < g_line_count) {
            printf("%s", g_lines[i]);
        }
        printf("\n");
    }
    printf("\n");
    return 0;
}
