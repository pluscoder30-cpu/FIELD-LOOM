#!/bin/sh
# field-loom.sh — FIELD LOOM(tm) launcher (Linux / macOS).
#
#   ./field-loom.sh          resident agent, fresh field store
#   ./field-loom.sh gui      the desktop GUI
#   ./field-loom.sh demo     the scripted agent demo
#
# Why a launcher at all: the machine's paths (the field layer,
# the Shuttle's Bochs child and BIOS defaults) resolve relative
# to the package root, and the standing rule is one fresh field
# store per run. This script puts you in the package root,
# points FIELD_STORE_DIR at a new store under ./stores/, and
# starts the machine — from anywhere, in one command.
set -eu
cd "$(dirname "$0")"

MODE="${1:-agent}"

if [ ! -x build/field-vm ]; then
    echo "build/field-vm not found — build first:  ./build.sh" >&2
    exit 1
fi

case "$MODE" in
    agent)
        STORE="$PWD/stores/run-$(date +%Y%m%d-%H%M%S)-$$"
        mkdir -p "$STORE"
        echo "field store: $STORE" >&2
        FIELD_STORE_DIR="$STORE" exec ./build/field-vm agent
        ;;
    gui)
        exec python3 gui/field_loom_gui.py
        ;;
    demo)
        exec make agent-demo
        ;;
    *)
        echo "usage: ./field-loom.sh [agent|gui|demo]" >&2
        exit 2
        ;;
esac
