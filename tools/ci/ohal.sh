#!/usr/bin/env bash
# ohal's `openhal-display`, at the commit osal is built over, for this system: tools/ci/ohal.sh <directory>. Its path is said to the
# steps after this one as OSAL_TEST_DISPLAYS.
set -euo pipefail
into="${1:?usage: ohal.sh <directory>}"
rev=$(sed -n 's/^openhal\.link *=.*rev *= *"\([0-9a-f]*\)".*/\1/p' "$(dirname "$0")/../../modules/server/mcpp.toml")
git clone -q https://github.com/luban-os/ohal.git "$into"
git -C "$into" checkout -q "$rev"
(cd "$into" && mcpp build -p modules/display)
program=$(find "$into/target" -type f \( -name openhal-display -o -name openhal-display.exe \) -path '*/bin/*' | head -n 1)
[ -n "$program" ] || { echo "::error::openhal-display was not built"; exit 1; }
program="$(cd "$(dirname "$program")" && pwd)/$(basename "$program")"
command -v cygpath >/dev/null && program="$(cygpath -m "$program")"
echo "OSAL_TEST_DISPLAYS=$program" | tee -a "${GITHUB_ENV:-/dev/null}"
