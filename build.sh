#!/bin/sh
# build.sh — FIELD LOOM(tm): the one-command build for Linux and
# macOS.
#
#   ./build.sh           check prerequisites, build, and verify
#   ./build.sh battery   check, build, and run the full battery
#
# What it does, in order:
#   1. Names every prerequisite and, for any that is missing,
#      prints the exact install command for your platform and
#      stops. Nothing is installed for you; nothing is silent.
#   2. Builds with the Makefile (build/field-vm + the converted
#      Bochs child for the PHI SHUTTLE core).
#   3. Proves the build with the package's own verification
#      (checks/verify_package.py — diagnose's nine stages, an
#      agent session, W1 and Linux 4M byte-identity, the Shuttle
#      LMTEST boot), or the full 57-check battery with the
#      `battery` argument.
#
# Success looks like: "BUILD OK" below a verification summary
# that passed every item. The verified platform is Linux (this
# script's runs are recorded in the project reports); the macOS
# path is the same Makefile and the same checks, unverified on
# macOS hardware.
set -eu
cd "$(dirname "$0")"

MODE="${1:-verify}"
OS="$(uname -s)"

missing=""
have() { command -v "$1" >/dev/null 2>&1; }

install_hint() {
    # $1 = what is missing; prints the platform's install command.
    case "$OS" in
        Darwin)
            echo "    xcode-select --install        # provides make, gcc, g++, python3" ;;
        Linux)
            if [ -r /etc/os-release ]; then
                . /etc/os-release
                case "${ID:-}" in
                    debian|ubuntu|linuxmint|pop)
                        echo "    sudo apt install build-essential python3 zlib1g-dev   # missing: $1" ;;
                    fedora|rhel|centos)
                        echo "    sudo dnf install gcc gcc-c++ make python3 zlib-devel   # missing: $1" ;;
                    arch|manjaro)
                        echo "    sudo pacman -S base-devel python zlib   # missing: $1" ;;
                    alpine)
                        echo "    sudo apk add build-base python3 zlib-dev   # missing: $1" ;;
                    *)
                        echo "    install with your package manager: a C and C++ compiler, make, python3, zlib headers   # missing: $1" ;;
                esac
            else
                echo "    install with your package manager: a C and C++ compiler, make, python3, zlib headers   # missing: $1"
            fi ;;
        *)
            echo "    this script covers Linux and macOS; on Windows use build-windows.cmd   # missing: $1" ;;
    esac
}

check() {
    # $1 = command, $2 = what it provides
    if ! have "$1"; then
        echo "MISSING: $2 (command '$1' not found)"
        install_hint "$2"
        missing=1
    fi
}

check make  "GNU make"
check gcc   "a C compiler (gcc)"
check g++   "a C++ compiler (g++; the Shuttle's Bochs core is C++)"
check python3 "python3 (the checks and the GUI are python3)"

# zlib: the link line carries -lz; test it the way the link will.
if [ -z "$missing" ]; then
    if ! printf 'int main(void){return 0;}\n' | gcc -x c - -o /dev/null -lz 2>/dev/null; then
        echo "MISSING: zlib development files (the -lz link test failed)"
        install_hint "zlib"
        missing=1
    fi
fi

if [ -n "$missing" ]; then
    echo
    echo "BUILD STOPPED: install the item(s) above, then run ./build.sh again."
    exit 1
fi

echo "prerequisites OK ($OS). Building..."
make build

case "$MODE" in
    verify)
        echo
        echo "Verifying the build (checks/verify_package.py)..."
        python3 checks/verify_package.py
        ;;
    battery)
        echo
        echo "Running the full check battery (make battery)..."
        make battery
        ;;
    *)
        echo "unknown mode '$MODE' — use ./build.sh or ./build.sh battery" >&2
        exit 2
        ;;
esac

echo
echo "BUILD OK"
echo "  drive it:   ./field-loom.sh            (resident agent, fresh store)"
echo "  or the GUI: ./field-loom.sh gui"
echo "  quickstart: DRIVE-CARD.md — the full manual is AGENT-MANUAL.md"
