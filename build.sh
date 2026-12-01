#!/usr/bin/env bash
set -euo pipefail

# Helper script to build SynthPlayer 3000 EBOOT.PBP.
# Uses local psp-gcc if installed, otherwise builds inside the pspdev/pspdev Docker image.

if command -v psp-gcc >/dev/null 2>&1; then
    echo "Building with local PSPSDK..."
    make "$@"
elif command -v docker >/dev/null 2>&1; then
    echo "Building with Docker (pspdev/pspdev)..."
    docker run --rm --platform linux/amd64 -v "$(pwd):/src" -w /src pspdev/pspdev make "$@"
else
    echo "Error: Neither psp-gcc nor docker was found."
    exit 1
fi
