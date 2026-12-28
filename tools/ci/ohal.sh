#!/usr/bin/env bash
# ohal's `openhal-display` and `openhal-gpu`, at the commit osal is built over, for this system: tools/ci/ohal.sh <directory>. Their
# paths are said to the steps after this one, as OSAL_TEST_DISPLAYS and OPENHAL_GPU, and a card's driver as VK_DRIVER_FILES.
set -euo pipefail
into="${1:?usage: ohal.sh <directory>}"
rev=$(sed -n 's/^openhal\.link *=.*rev *= *"\([0-9a-f]*\)".*/\1/p' "$(dirname "$0")/../../modules/server/mcpp.toml")
git clone -q https://github.com/luban-os/ohal.git "$into"
git -C "$into" checkout -q "$rev"
# As its own CI does: xlings lets a tool run in a tree that names it once it is installed for that tree.
(cd "$into" && bash tools/ci/tools.sh mcpp && bash tools/ci/card.sh && mcpp build -p modules/display -p modules/gpu)
says() {    # <variable> <program>
  local program; program=$(find "$into/target" -type f \( -name "$2" -o -name "$2.exe" \) -path '*/bin/*' | head -n 1)
  [ -n "$program" ] || { echo "::error::$2 was not built"; exit 1; }
  program="$(cd "$(dirname "$program")" && pwd)/$(basename "$program")"
  if command -v cygpath >/dev/null; then program="$(cygpath -m "$program")"; fi
  echo "$1=$program" | tee -a "${GITHUB_ENV:-/dev/null}"
}
says OSAL_TEST_DISPLAYS openhal-display
says OPENHAL_GPU openhal-gpu
