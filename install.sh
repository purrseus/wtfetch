#!/bin/sh
# Cài wtfetch: clone vào thư mục tạm, build, cài binary, rồi dọn dẹp.
# Dùng: curl -fsSL https://raw.githubusercontent.com/purrseus/wtfetch/main/install.sh | sh
# Không cần sudo: curl -fsSL ... | PREFIX=$HOME/.local sh
set -eu

REPO="https://github.com/purrseus/wtfetch.git"
PREFIX="${PREFIX:-/usr/local}"

for cmd in git make cc; do
  command -v "$cmd" >/dev/null 2>&1 || {
    echo "Thiếu '$cmd'. Hãy cài trình biên dịch và make trước (macOS: xcode-select --install; Debian/Ubuntu: sudo apt install build-essential git)." >&2
    exit 1
  }
done

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

git clone --depth 1 "$REPO" "$TMP/wtfetch"
cd "$TMP/wtfetch"
make

mkdir -p "$PREFIX/bin" 2>/dev/null || true
if [ -w "$PREFIX/bin" ]; then
  make install PREFIX="$PREFIX"
else
  echo "Cần quyền root để ghi vào $PREFIX/bin, dùng sudo..."
  sudo make install PREFIX="$PREFIX"
fi

echo "Đã cài wtfetch vào $PREFIX/bin/wtfetch"
case ":$PATH:" in
  *":$PREFIX/bin:"*) ;;
  *) echo "Lưu ý: $PREFIX/bin chưa nằm trong PATH." ;;
esac
