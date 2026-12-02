#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${SCRIPT_DIR}/skia/common.sh"

target="${SKIA_TARGET:-native}"
case "${target}" in
    native) target=$(host_platform) ;;
    linux|windows|macos|android|wasm) ;;
    *)
        echo "ERROR: SKIA_TARGET must be native, linux, windows, macos, android, or wasm"
        exit 1
        ;;
esac
exec bash "${SCRIPT_DIR}/skia/${target}.sh" "$@"
