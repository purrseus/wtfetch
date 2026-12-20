# wtfetch

A `neofetch`-style system fetch tool written in plain C for macOS and Linux.
No subprocess forking, no runtime. It shows real system information next to
an ASCII flower, using the shell's own 16-color palette.

## Why C

No runtime, no garbage collector, and near-instant startup (~10 ms per run).
All data is collected **in-process** through system calls and APIs. It never
spawns a subprocess (not even to get the GPU name), so there is no fork/exec
overhead like in neofetch variants that shell out to `system_profiler`, `df`,
`uname`, and so on.

## Data sources

Both platforms collect data in-process. The OS-specific code lives in
`src/sysinfo.c` (selected with `#ifdef __APPLE__` / `__linux__`).

| Item | macOS | Linux |
|---|---|---|
| CPU | `sysctlbyname` (`machdep.cpu.*`, `hw.physicalcpu`, `hw.logicalcpu`, `hw.cpufrequency_max`) | `/proc/cpuinfo` (`model name`, `physical id`/`core id` pairs), `sysconf`, `cpufreq/cpuinfo_max_freq`; ARM/Raspberry Pi use `/proc/device-tree/model` |
| GPU | IOKit: finds `IOPCIDevice` by PCI class code, or infers the name from the chip on Apple Silicon | `/sys/class/drm/card*` + `pci.ids` to translate vendor/device IDs; VRAM from `mem_info_vram_total` (amdgpu); NVIDIA reads `/proc/driver/nvidia`; ARM SoCs show the driver name (e.g. `vc4`) |
| RAM / Swap | Mach `host_statistics64` + `vm.swapusage` | `/proc/meminfo` (`MemTotal - MemAvailable`, `SwapTotal - SwapFree`) |
| Drives | `getmntinfo` + `statfs`, hiding hidden APFS volumes | `/proc/self/mounts` + `statvfs`, real devices only (`/dev/*`, ZFS, NFS, ...), skipping loop/snap and duplicate mounts of the same device |
| Uptime | `sysctl(KERN_BOOTTIME)` | `/proc/uptime` |
| Login session | `utmpx` (prefers `console`) | `utmpx` (there is no `console`, so it uses the user's oldest record, or the boot time if none) |

Note: integrated GPUs (Apple Silicon, Intel iGPU, ARM SoCs) share system
memory, so the displayed "VRAM" is the total RAM. On Linux, a discrete card
whose VRAM cannot be read (e.g. NVIDIA) will have its capacity hidden. The
full GPU name on Linux needs the `pci.ids` file (from the `hwdata` or
`pciutils` package); without it, the output falls back to `[vendor:device]`
codes.

## Colors

All colors use the 16 standard ANSI codes (`\x1b[30-37m`, `90-97m`) defined
in [`include/colors.h`](include/colors.h). There are no hardcoded hex
values, so the output automatically matches your terminal's theme. The row of
dots at the bottom of the output is the shell's 8 basic ANSI colors (0-7).

| Role | Macro | Default |
|---|---|---|
| Flower art | `COL_FLOWER` | bright magenta |
| Box frame (`┌─├─└─`) | `COL_BOX` | gray |
| Section title | `COL_HEADER` | bright white |
| Label (CPU/GPU/RAM/...) | `COL_LABEL` | bright green |
| Value | `COL_VALUE` | white |
| Progress bar (filled/empty) | `COL_BAR_FULL` / `COL_BAR_EMPTY` | green / gray |
| User name | `COL_NAME` | bold bright white |

To change a color, edit the macros in `colors.h` directly and rebuild.

## Quick install

Install with one command (clones into a temporary directory, builds, installs
to `/usr/local/bin`, then deletes the temporary directory):

```sh
curl -fsSL https://raw.githubusercontent.com/purrseus/wtfetch/main/install.sh | sh
```

Install without sudo (into `~/.local/bin`; make sure it is in your `PATH`):

```sh
curl -fsSL https://raw.githubusercontent.com/purrseus/wtfetch/main/install.sh | PREFIX=$HOME/.local sh
```

## Build & run

```sh
make            # build the ./wtfetch executable
make run        # build, then run it
sudo make install   # install to /usr/local/bin so you can run `wtfetch` anywhere
sudo make uninstall
make clean
```

Requirements:

- **macOS**: `clang` (Xcode Command Line Tools). The `CoreFoundation` and
  `IOKit` frameworks are included with the system.
- **Linux**: `gcc` or `clang` + `make` (e.g. `sudo apt install build-essential`),
  glibc or musl. No external libraries needed.

The Makefile detects the platform with `uname -s`. You can override the
compiler and prefix: `make CC=clang PREFIX=$HOME/.local`.

## Project structure

```
wtfetch/
├── Makefile
├── install.sh        # one-line installer
├── include/
│   ├── ascii_art.h   # ASCII flower art (edit it directly to adjust any line)
│   ├── colors.h      # ANSI color palette
│   └── sysinfo.h     # structs + declarations for the system info functions
└── src/
    ├── main.c        # builds the layout, prints the flower and info panel side by side
    └── sysinfo.c     # collects system data (macOS + Linux): CPU/GPU/RAM/Swap/Drive/Session
```

## Customizing the flower

`include/ascii_art.h` is a plain C array of strings, where each element is
one line of the flower. Edit the characters on any line that looks off. No
logic code needs to change.
