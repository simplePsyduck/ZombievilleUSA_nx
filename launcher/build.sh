#!/bin/sh
# Build zombievilleusa_nx.nro (the launcher) with the runtime's launcher build
# (devkitPro's 64-bit toolchain container). Build the wrapper first
# (../build.sh): the NRO carries ../zombievilleusa_nx.nsp and its .build file.
HERE="$(cd "$(dirname "$0")" && pwd)"
LAUNCHER_DIR="$HERE" PAYLOAD=zombievilleusa_nx exec "$HERE/../runtime/launcher/build.sh" "$@"
