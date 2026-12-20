# wtfetch

Một công cụ system-fetch kiểu `neofetch`, viết bằng C thuần cho macOS và Linux —
không fork subprocess, không runtime, hiển thị thông tin hệ thống thật
bên cạnh hình ASCII hoa, dùng đúng bảng màu 16 màu của shell.

## Vì sao viết bằng C

Không runtime, không garbage collector, khởi động gần như tức thời
(~10ms/lần chạy). Toàn bộ dữ liệu được lấy **in-process** thông qua
syscall/API hệ thống — không spawn bất kỳ subprocess nào (kể cả lúc lấy
tên GPU), nên không có chi phí fork/exec như các bản neofetch gọi
`system_profiler`, `df`, `uname`, v.v.

## Nguồn dữ liệu

Cả hai nền tảng đều lấy dữ liệu in-process; phần phụ thuộc hệ điều hành
nằm trong `src/sysinfo.c` (chọn bằng `#ifdef __APPLE__` / `__linux__`).

| Mục | macOS | Linux |
|---|---|---|
| CPU | `sysctlbyname` (`machdep.cpu.*`, `hw.physicalcpu`, `hw.logicalcpu`, `hw.cpufrequency_max`) | `/proc/cpuinfo` (`model name`, cặp `physical id`/`core id`), `sysconf`, `cpufreq/cpuinfo_max_freq`; ARM/Raspberry Pi dùng `/proc/device-tree/model` |
| GPU | IOKit — dò `IOPCIDevice` theo PCI class-code, hoặc suy ra từ tên chip trên Apple Silicon | `/sys/class/drm/card*` + `pci.ids` để dịch vendor/device ID; VRAM từ `mem_info_vram_total` (amdgpu); NVIDIA đọc `/proc/driver/nvidia`; SoC ARM hiển thị tên driver (vd. `vc4`) |
| RAM / Swap | Mach `host_statistics64` + `vm.swapusage` | `/proc/meminfo` (`MemTotal - MemAvailable`, `SwapTotal - SwapFree`) |
| Ổ đĩa | `getmntinfo` + `statfs`, lọc volume APFS ẩn | `/proc/self/mounts` + `statvfs`, chỉ lấy thiết bị thật (`/dev/*`, ZFS, NFS...), bỏ loop/snap và mount trùng thiết bị |
| Uptime | `sysctl(KERN_BOOTTIME)` | `/proc/uptime` |
| Phiên đăng nhập | `utmpx` (ưu tiên `console`) | `utmpx` (không có `console` nên lấy bản ghi cũ nhất của user, không có thì lấy thời điểm boot) |

Ghi chú: GPU tích hợp (Apple Silicon, Intel iGPU, SoC ARM) dùng chung
bộ nhớ nên "VRAM" hiển thị là tổng RAM. Trên Linux, card rời mà không
đọc được VRAM (vd. NVIDIA) sẽ ẩn phần dung lượng. Tên GPU đầy đủ trên
Linux cần file `pci.ids` (gói `hwdata` hoặc `pciutils`); thiếu thì hiện
mã `[vendor:device]`.

## Màu sắc

Toàn bộ màu dùng 16 mã ANSI chuẩn (`\x1b[30-37m`, `90-97m`) định nghĩa
trong [`include/colors.h`](include/colors.h) — không hex cứng, nên tự
động khớp theme của terminal đang dùng. Hàng chấm tròn cuối output là
chính 8 màu ANSI cơ bản (0-7) của shell.

| Vai trò | Macro | Mặc định |
|---|---|---|
| Hình hoa | `COL_FLOWER` | bright magenta |
| Khung box (`┌─├─└─`) | `COL_BOX` | gray |
| Tiêu đề section | `COL_HEADER` | bright white |
| Nhãn (CPU/GPU/RAM/...) | `COL_LABEL` | bright green |
| Giá trị | `COL_VALUE` | white |
| Thanh tiến trình (phần đầy/rỗng) | `COL_BAR_FULL` / `COL_BAR_EMPTY` | green / gray |
| Tên user | `COL_NAME` | bold bright white |

Muốn đổi màu, sửa trực tiếp các macro trong `colors.h` rồi build lại.

## Cài đặt nhanh

Cài bằng một lệnh (clone vào thư mục tạm, build, cài vào `/usr/local/bin`, rồi xóa thư mục tạm):

```sh
curl -fsSL https://raw.githubusercontent.com/purrseus/wtfetch/main/install.sh | sh
```

Cài không cần sudo (vào `~/.local/bin`, nhớ thêm vào `PATH`):

```sh
curl -fsSL https://raw.githubusercontent.com/purrseus/wtfetch/main/install.sh | PREFIX=$HOME/.local sh
```

## Build & chạy

```sh
make            # build ra file thực thi ./wtfetch
make run        # build rồi chạy luôn
sudo make install   # cài vào /usr/local/bin để gõ `wtfetch` ở bất kỳ đâu
sudo make uninstall
make clean
```

Yêu cầu:

- **macOS**: `clang` (Xcode Command Line Tools); framework `CoreFoundation`
  và `IOKit` có sẵn.
- **Linux**: `gcc` hoặc `clang` + `make` (vd. `sudo apt install build-essential`),
  glibc hoặc musl; không cần thư viện ngoài.

Makefile tự nhận nền tảng qua `uname -s`. Có thể đổi trình biên dịch /
prefix: `make CC=clang PREFIX=$HOME/.local`.

## Cấu trúc project

```
wtfetch/
├── Makefile
├── include/
│   ├── ascii_art.h   # hình hoa ASCII (sửa trực tiếp nếu muốn chỉnh từng dòng)
│   ├── colors.h      # bảng màu ANSI
│   └── sysinfo.h     # struct + khai báo hàm lấy thông tin hệ thống
└── src/
    ├── main.c        # dựng layout, in song song hình hoa + panel thông tin
    └── sysinfo.c      # thu thập dữ liệu hệ thống (macOS + Linux) — CPU/GPU/RAM/Swap/Drive/Session
```

## Tùy chỉnh hình hoa

`include/ascii_art.h` là một mảng chuỗi C thuần, mỗi phần tử là một
dòng của hình hoa. Sửa trực tiếp ký tự ở dòng nào thấy lệch là được,
không cần đụng tới code logic.
