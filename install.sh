#!/bin/sh
# Install wtfetch: clone into a temp directory, build, install the binary, then clean up.
# Usage: curl -fsSL https://raw.githubusercontent.com/purrseus/wtfetch/main/install.sh | sh
# Without sudo: curl -fsSL ... | PREFIX=$HOME/.local sh
set -eu

REPO="https://github.com/purrseus/wtfetch.git"
PREFIX="${PREFIX:-/usr/local}"

for cmd in git make cc; do
  command -v "$cmd" >/dev/null 2>&1 || {
    echo "Missing '$cmd'. Install a compiler and make first (macOS: xcode-select --install; Debian/Ubuntu: sudo apt install build-essential git)." >&2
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
  echo "Root access is needed to write to $PREFIX/bin, using sudo..."
  sudo make install PREFIX="$PREFIX"
fi

echo "Installed wtfetch to $PREFIX/bin/wtfetch"
case ":$PATH:" in
  *":$PREFIX/bin:"*) ;;
  *) echo "Note: $PREFIX/bin is not in your PATH." ;;
esac
