#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "sysinfo.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <unistd.h>
#include <pwd.h>
#include <sys/types.h>
#include <utmpx.h>

#if defined(__APPLE__)
#include <sys/sysctl.h>
#include <sys/mount.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#elif defined(__linux__)
#include <dirent.h>
#include <mntent.h>
#include <sys/statvfs.h>
#else
#error "wtfetch supports only macOS and Linux"
#endif

static void collect_identity(SysInfo *info) {
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_name) {
        strncpy(info->username, pw->pw_name, NAME_LEN - 1);
    } else {
        strncpy(info->username, "user", NAME_LEN - 1);
    }
}

#if defined(__APPLE__)

static void collect_cpu(SysInfo *info) {
    size_t size = sizeof(info->cpu_brand);
    if (sysctlbyname("machdep.cpu.brand_string", info->cpu_brand, &size, NULL, 0) != 0) {
        strncpy(info->cpu_brand, "Unknown CPU", sizeof(info->cpu_brand) - 1);
    }

    int phys = 0, logical = 0;
    size = sizeof(phys);
    sysctlbyname("hw.physicalcpu", &phys, &size, NULL, 0);
    size = sizeof(logical);
    sysctlbyname("hw.logicalcpu", &logical, &size, NULL, 0);
    info->cpu_cores = phys;
    info->cpu_threads = logical;

    uint64_t freq_hz = 0;
    size = sizeof(freq_hz);
    if (sysctlbyname("hw.cpufrequency_max", &freq_hz, &size, NULL, 0) != 0) {
        freq_hz = 0; /* not exposed on Apple Silicon */
    }
    info->cpu_ghz = freq_hz > 0 ? (double)freq_hz / 1e9 : 0.0;
}

/* Reads the GPU name purely from the IORegistry (no subprocess spawn). */
static void collect_gpu(SysInfo *info) {
    strncpy(info->gpu_name, "Unknown GPU", sizeof(info->gpu_name) - 1);
    info->gpu_discrete = 0;
    info->gpu_mem_bytes = 0;

    /* Try discrete/PCI display controllers first. */
    CFMutableDictionaryRef match = IOServiceMatching("IOPCIDevice");
    io_iterator_t iter = 0;
    if (match && IOServiceGetMatchingServices(kIOMainPortDefault, match, &iter) == KERN_SUCCESS) {
        io_registry_entry_t entry;
        while ((entry = IOIteratorNext(iter))) {
            CFDataRef classCode = IORegistryEntryCreateCFProperty(
                entry, CFSTR("class-code"), kCFAllocatorDefault, 0);
            if (classCode && CFGetTypeID(classCode) == CFDataGetTypeID() &&
                CFDataGetLength(classCode) >= 3) {
                const UInt8 *bytes = CFDataGetBytePtr(classCode);
                /* PCI base class 0x03 == display controller */
                if (bytes[2] == 0x03) {
                    CFDataRef model = IORegistryEntryCreateCFProperty(
                        entry, CFSTR("model"), kCFAllocatorDefault, 0);
                    if (model && CFGetTypeID(model) == CFDataGetTypeID()) {
                        CFIndex len = CFDataGetLength(model);
                        if (len > 0 && len < (CFIndex)sizeof(info->gpu_name)) {
                            memcpy(info->gpu_name, CFDataGetBytePtr(model), len);
                            info->gpu_name[len] = '\0';
                            info->gpu_discrete = 1;
                        }
                    }
                    if (model) CFRelease(model);

                    CFNumberRef vram = IORegistryEntryCreateCFProperty(
                        entry, CFSTR("VRAM,totalMB"), kCFAllocatorDefault, 0);
                    if (vram && CFGetTypeID(vram) == CFNumberGetTypeID()) {
                        int64_t mb = 0;
                        CFNumberGetValue(vram, kCFNumberSInt64Type, &mb);
                        info->gpu_mem_bytes = (uint64_t)mb * 1024ULL * 1024ULL;
                    }
                    if (vram) CFRelease(vram);

                    if (classCode) CFRelease(classCode);
                    IOObjectRelease(entry);
                    break;
                }
            }
            if (classCode) CFRelease(classCode);
            IOObjectRelease(entry);
        }
        IOObjectRelease(iter);
    }

    if (info->gpu_discrete) return;

    /* Apple Silicon: the GPU is integrated into the same SoC as the CPU,
     * and its marketing name isn't exposed as a clean IORegistry string,
     * so derive it from the CPU brand (e.g. "Apple M4" -> "Apple M4 GPU"). */
    if (info->cpu_brand[0]) {
        snprintf(info->gpu_name, sizeof(info->gpu_name), "%s GPU", info->cpu_brand);
    }
}

static void collect_memory(SysInfo *info) {
    uint64_t total = 0;
    size_t size = sizeof(total);
    sysctlbyname("hw.memsize", &total, &size, NULL, 0);
    info->ram_total_bytes = total;

    mach_port_t host = mach_host_self();
    vm_size_t page_size = 4096;
    host_page_size(host, &page_size);

    vm_statistics64_data_t vm_stat;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm_stat, &count) == KERN_SUCCESS) {
        uint64_t used = (uint64_t)(vm_stat.active_count + vm_stat.wire_count +
                                    vm_stat.compressor_page_count) * (uint64_t)page_size;
        info->ram_used_bytes = used;
    }

    if (info->gpu_mem_bytes == 0) {
        /* Unified memory Macs: GPU shares system RAM. */
        info->gpu_mem_bytes = total;
    }

    struct xsw_usage xsu;
    size = sizeof(xsu);
    if (sysctlbyname("vm.swapusage", &xsu, &size, NULL, 0) == 0) {
        info->swap_used_bytes = xsu.xsu_used;
        info->swap_total_bytes = xsu.xsu_total;
    }
}

static void collect_drives(SysInfo *info) {
    struct statfs *mounts = NULL;
    int n = getmntinfo(&mounts, MNT_WAIT);
    info->drive_count = 0;

    for (int i = 0; i < n && info->drive_count < MAX_DRIVES; i++) {
        struct statfs *m = &mounts[i];

        if (strcmp(m->f_fstypename, "devfs") == 0 ||
            strcmp(m->f_fstypename, "autofs") == 0) {
            continue;
        }
        if (m->f_flags & MNT_DONTBROWSE) {
            continue; /* hidden APFS system volumes (Preboot, VM, Update, ...) */
        }

        uint64_t total = (uint64_t)m->f_blocks * (uint64_t)m->f_bsize;
        uint64_t free = (uint64_t)m->f_bfree * (uint64_t)m->f_bsize;
        if (total == 0) continue;

        DriveInfo *d = &info->drives[info->drive_count];
        strncpy(d->label, m->f_mntonname, LABEL_LEN - 1);
        d->total_bytes = total;
        d->used_bytes = total - free;
        info->drive_count++;
    }
}

#elif defined(__linux__)

/* ---- helpers: read small /proc and /sys files without spawning anything ---- */

static int read_file(const char *path, char *buf, size_t len) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    size_t n = fread(buf, 1, len - 1, f);
    fclose(f);
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\0' || buf[n - 1] == ' ')) buf[--n] = '\0';
    return n > 0 ? 0 : -1;
}

static void set_str(char *dst, size_t dst_len, const char *src) {
    snprintf(dst, dst_len, "%s", src);
}

/* Value part of a "key : value" line if `line` starts with `key`, else NULL. */
static const char *kv_value(const char *line, const char *key) {
    size_t kl = strlen(key);
    if (strncmp(line, key, kl) != 0) return NULL;
    const char *p = line + kl;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != ':') return NULL;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static void strip_nl(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = '\0';
}

static void collect_cpu(SysInfo *info) {
    char model[128] = "", hw[128] = "", board[128] = "";
    double mhz = 0.0;
    int pairs[1024][2], npairs = 0;
    int phys_id = -1, core_id = -1;

    FILE *f = fopen("/proc/cpuinfo", "r");
    if (f) {
        char line[512];
        for (;;) {
            char *got = fgets(line, sizeof(line), f);
            if (!got || line[0] == '\n') { /* end of one logical-CPU block */
                if (core_id >= 0 && npairs < 1024) {
                    int seen = 0;
                    for (int i = 0; i < npairs; i++)
                        if (pairs[i][0] == phys_id && pairs[i][1] == core_id) { seen = 1; break; }
                    if (!seen) { pairs[npairs][0] = phys_id; pairs[npairs][1] = core_id; npairs++; }
                }
                phys_id = core_id = -1;
                if (!got) break;
                continue;
            }
            strip_nl(line);
            const char *v;
            if ((v = kv_value(line, "model name")) && !model[0]) set_str(model, sizeof(model), v);
            else if ((v = kv_value(line, "Hardware")) && !hw[0]) set_str(hw, sizeof(hw), v);
            else if ((v = kv_value(line, "Model")) && !board[0]) set_str(board, sizeof(board), v);
            else if ((v = kv_value(line, "cpu MHz")) && mhz == 0.0) mhz = atof(v);
            else if ((v = kv_value(line, "physical id"))) phys_id = atoi(v);
            else if ((v = kv_value(line, "core id"))) core_id = atoi(v);
        }
        fclose(f);
    }

    if (!model[0]) { /* ARM kernels don't expose "model name" */
        char dt[128];
        if (read_file("/proc/device-tree/model", dt, sizeof(dt)) == 0) set_str(model, sizeof(model), dt);
        else if (board[0]) set_str(model, sizeof(model), board);
        else if (hw[0]) set_str(model, sizeof(model), hw);
        else set_str(model, sizeof(model), "Unknown CPU");
    }
    set_str(info->cpu_brand, sizeof(info->cpu_brand), model);

    long threads = sysconf(_SC_NPROCESSORS_ONLN);
    info->cpu_threads = threads > 0 ? (int)threads : 1;
    info->cpu_cores = npairs > 0 ? npairs : info->cpu_threads; /* ARM: no core id, 1 thread/core */

    char buf[64];
    double ghz = 0.0;
    if (read_file("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", buf, sizeof(buf)) == 0)
        ghz = atof(buf) / 1e6; /* kHz -> GHz */
    else if (mhz > 0.0)
        ghz = mhz / 1e3;
    info->cpu_ghz = ghz;
}

/* Look up "vendor/device" names in the system pci.ids database. */
static int pci_lookup(unsigned vendor, unsigned device, char *vname, size_t vlen, char *dname, size_t dlen) {
    static const char *paths[] = {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids",
                                  "/usr/share/pci.ids", "/var/lib/pciutils/pci.ids"};
    FILE *f = NULL;
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]) && !f; i++) f = fopen(paths[i], "r");
    if (!f) return 0;

    char line[512];
    int in_vendor = 0, found = 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        strip_nl(line);
        if (line[0] != '\t') {
            if (in_vendor) break; /* walked past our vendor */
            unsigned id;
            if (sscanf(line, "%x", &id) == 1 && id == vendor) {
                in_vendor = 1;
                set_str(vname, vlen, line + 6);
            }
        } else if (in_vendor && line[1] != '\t') {
            unsigned id;
            if (sscanf(line + 1, "%x", &id) == 1 && id == device) {
                set_str(dname, dlen, line + 7);
                found = 1;
                break;
            }
        }
    }
    fclose(f);
    return found;
}

static const char *vendor_short(unsigned v) {
    switch (v) {
        case 0x10de: return "NVIDIA";
        case 0x1002: return "AMD";
        case 0x8086: return "Intel";
        default:     return NULL;
    }
}

static void collect_gpu(SysInfo *info) {
    set_str(info->gpu_name, sizeof(info->gpu_name), "Unknown GPU");
    info->gpu_discrete = 0;
    info->gpu_mem_bytes = 0;

    int have = 0;
    DIR *d = opendir("/sys/class/drm");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            /* Only "cardN", not connectors like "card0-HDMI-A-1". */
            if (strncmp(e->d_name, "card", 4) != 0 || !isdigit((unsigned char)e->d_name[4])) continue;
            const char *p = e->d_name + 4;
            while (isdigit((unsigned char)*p)) p++;
            if (*p) continue;

            char path[320], buf[128];
            snprintf(path, sizeof(path), "/sys/class/drm/%s/device/vendor", e->d_name);
            unsigned vendor = 0, device = 0;
            int is_pci = 0;
            if (read_file(path, buf, sizeof(buf)) == 0) {
                vendor = (unsigned)strtoul(buf, NULL, 16);
                snprintf(path, sizeof(path), "/sys/class/drm/%s/device/device", e->d_name);
                if (read_file(path, buf, sizeof(buf)) == 0) device = (unsigned)strtoul(buf, NULL, 16);
                is_pci = 1;
            }

            char name[128] = "";
            int discrete = 0;
            uint64_t vram = 0;

            if (is_pci) {
                char vname[128] = "", dname[128] = "";
                const char *vs = vendor_short(vendor);
                if (pci_lookup(vendor, device, vname, sizeof(vname), dname, sizeof(dname))) {
                    /* Prefer the marketing name in "[...]", e.g. "GA102 [GeForce RTX 3090]". */
                    char *lb = strchr(dname, '['), *rb = lb ? strrchr(lb, ']') : NULL;
                    if (lb && rb) { *rb = '\0'; memmove(dname, lb + 1, strlen(lb + 1) + 1); }
                    snprintf(name, sizeof(name), "%s %s", vs ? vs : vname, dname);
                } else {
                    snprintf(name, sizeof(name), "%s GPU [%04x:%04x]", vs ? vs : "PCI", vendor, device);
                }

                snprintf(path, sizeof(path), "/sys/class/drm/%s/device/mem_info_vram_total", e->d_name);
                if (read_file(path, buf, sizeof(buf)) == 0) vram = strtoull(buf, NULL, 10); /* amdgpu */

                if (vendor == 0x10de) discrete = 1;
                else if (vendor == 0x1002) discrete = vram >= (1ULL << 30) && vram > 0;
                /* Intel iGPU -> integrated */
            } else {
                /* SoC GPUs (Raspberry Pi, ARM boards): name the kernel driver instead. */
                char link[320], target[256];
                snprintf(link, sizeof(link), "/sys/class/drm/%s/device/driver", e->d_name);
                ssize_t n = readlink(link, target, sizeof(target) - 1);
                if (n <= 0) continue;
                target[n] = '\0';
                const char *drv = strrchr(target, '/');
                drv = drv ? drv + 1 : target;
                if (!strncmp(drv, "vc4", 3) || !strncmp(drv, "v3d", 3)) snprintf(name, sizeof(name), "Broadcom VideoCore (%s)", drv);
                else snprintf(name, sizeof(name), "SoC GPU (%s)", drv);
            }

            /* Keep the first GPU, but let a discrete one replace an integrated one. */
            if (!have || (discrete && !info->gpu_discrete)) {
                set_str(info->gpu_name, sizeof(info->gpu_name), name);
                info->gpu_discrete = discrete;
                info->gpu_mem_bytes = vram;
                have = 1;
            }
        }
        closedir(d);
    }

    if (!have) { /* NVIDIA proprietary driver without DRM sysfs */
        DIR *nd = opendir("/proc/driver/nvidia/gpus");
        struct dirent *e;
        while (nd && (e = readdir(nd))) {
            if (e->d_name[0] == '.') continue;
            char path[320], line[256];
            snprintf(path, sizeof(path), "/proc/driver/nvidia/gpus/%s/information", e->d_name);
            FILE *f = fopen(path, "r");
            if (!f) continue;
            while (fgets(line, sizeof(line), f)) {
                strip_nl(line);
                const char *v = kv_value(line, "Model");
                if (v) {
                    set_str(info->gpu_name, sizeof(info->gpu_name), v);
                    info->gpu_discrete = 1;
                    break;
                }
            }
            fclose(f);
            break;
        }
        if (nd) closedir(nd);
    }
}

static void collect_memory(SysInfo *info) {
    uint64_t total = 0, avail = 0, swap_total = 0, swap_free = 0;
    int have_avail = 0;

    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            unsigned long long kb;
            if (sscanf(line, "MemTotal: %llu kB", &kb) == 1) total = kb * 1024ULL;
            else if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1) { avail = kb * 1024ULL; have_avail = 1; }
            else if (sscanf(line, "SwapTotal: %llu kB", &kb) == 1) swap_total = kb * 1024ULL;
            else if (sscanf(line, "SwapFree: %llu kB", &kb) == 1) swap_free = kb * 1024ULL;
        }
        fclose(f);
    }
    info->ram_total_bytes = total;
    info->ram_used_bytes = have_avail && total >= avail ? total - avail : 0;
    info->swap_total_bytes = swap_total;
    info->swap_used_bytes = swap_total >= swap_free ? swap_total - swap_free : 0;

    /* Integrated GPUs share system RAM. Discrete GPUs with unknown VRAM stay 0 (hidden). */
    if (info->gpu_mem_bytes == 0 && !info->gpu_discrete) info->gpu_mem_bytes = total;
}

static int is_real_fs(const char *fsname, const char *type) {
    if (!strncmp(fsname, "/dev/loop", 9) || !strncmp(fsname, "/dev/ram", 8)) return 0; /* snaps etc. */
    if (!strncmp(fsname, "/dev/", 5)) return 1;
    static const char *net[] = {"zfs", "nfs", "nfs4", "cifs", "smb3", "fuse.sshfs", "9p", "virtiofs"};
    for (size_t i = 0; i < sizeof(net) / sizeof(net[0]); i++)
        if (!strcmp(type, net[i])) return 1;
    return 0;
}

static void collect_drives(SysInfo *info) {
    info->drive_count = 0;
    FILE *f = setmntent("/proc/self/mounts", "r");
    if (!f) return;

    char seen[MAX_DRIVES * 4][64];
    int nseen = 0;
    struct mntent *m;
    while ((m = getmntent(f)) && info->drive_count < MAX_DRIVES) {
        if (!is_real_fs(m->mnt_fsname, m->mnt_type)) continue;

        /* Skip bind mounts / btrfs subvolumes of a device we already listed. */
        int dup = 0;
        for (int i = 0; i < nseen; i++) if (!strcmp(seen[i], m->mnt_fsname)) { dup = 1; break; }
        if (dup) continue;
        if (nseen < (int)(sizeof(seen) / sizeof(seen[0]))) set_str(seen[nseen++], sizeof(seen[0]), m->mnt_fsname);

        struct statvfs sv;
        if (statvfs(m->mnt_dir, &sv) != 0) continue;
        uint64_t total = (uint64_t)sv.f_blocks * sv.f_frsize;
        uint64_t free_b = (uint64_t)sv.f_bfree * sv.f_frsize;
        if (total == 0) continue;

        DriveInfo *d = &info->drives[info->drive_count++];
        set_str(d->label, LABEL_LEN, m->mnt_dir);
        d->total_bytes = total;
        d->used_bytes = total - free_b;
    }
    endmntent(f);
}
#endif

static void collect_session(SysInfo *info) {
    info->now = time(NULL);

#if defined(__APPLE__)
    int mib[2] = {CTL_KERN, KERN_BOOTTIME};
    struct timeval boottime;
    size_t size = sizeof(boottime);
    if (sysctl(mib, 2, &boottime, &size, NULL, 0) == 0) {
        info->boot_time = boottime.tv_sec;
    }
#else
    FILE *f = fopen("/proc/uptime", "r");
    if (f) {
        double up = 0;
        if (fscanf(f, "%lf", &up) == 1) info->boot_time = info->now - (time_t)up;
        fclose(f);
    }
#endif

    /* Each terminal tab adds its own utmpx record, so "newest" would just be
     * the last tab opened. Prefer the "console" record (the GUI login); if the
     * user has none (e.g. SSH), fall back to their oldest record. */
    time_t console_time = 0, oldest_time = 0;
    setutxent();
    struct utmpx *ut;
    while ((ut = getutxent()) != NULL) {
        if (ut->ut_type != USER_PROCESS || strncmp(ut->ut_user, info->username, sizeof(ut->ut_user)) != 0)
            continue;
        time_t t = ut->ut_tv.tv_sec;
        if (strncmp(ut->ut_line, "console", sizeof(ut->ut_line)) == 0) {
            if (t > console_time) console_time = t;
        } else if (oldest_time == 0 || t < oldest_time) {
            oldest_time = t;
        }
    }
    endutxent();

    info->login_time = console_time ? console_time : oldest_time ? oldest_time : info->boot_time;
}

void sysinfo_collect(SysInfo *info) {
    memset(info, 0, sizeof(*info));
    collect_identity(info);
    collect_cpu(info);
    collect_gpu(info);
    collect_memory(info);
    collect_drives(info);
    collect_session(info);
}
