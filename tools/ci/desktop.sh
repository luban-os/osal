#!/usr/bin/env bash
# Before a system's own windows (CI job `desktop`): opensal's checks of windows, what a card draws, and the images, the same files on
# every system: tools/ci/desktop.sh <directory of the images>. On Linux an X server without a monitor is made. OSAL_TEST_DISPLAYS,
# OPENHAL_GPU and VK_DRIVER_FILES: ohal.sh.
set -euo pipefail
cd "$(dirname "$0")/../.."
images="$(cd "${1:?usage: desktop.sh <images>}" && pwd)"
case "$(uname -s)" in Linux) host=linux ;; Darwin) host=macos ;; *) host=windows; images="$(cygpath -m "$images")" ;; esac

if [ "$host" = linux ]; then
  sudo apt-get update
  sudo apt-get install -y xvfb
  Xvfb :99 -screen 0 1280x800x24 >/dev/null 2>&1 &
  for _ in $(seq 100); do [ -e /tmp/.X11-unix/X99 ] && break; sleep 0.1; done
  export DISPLAY=:99
fi

for program in '*system_test' '*triangle_test'; do
  MTEST_HOST=$host-desktop mtest run --set full --program "$program" --group "$GITHUB_RUN_ID-desktop-$host" \
    --env "OSAL_TEST_DISPLAYS=$OSAL_TEST_DISPLAYS" ${DISPLAY:+--env "DISPLAY=$DISPLAY"} | tee run.txt
  grep -qE '^run .* 0 skipped' run.txt || { echo "::error::a case was skipped"; exit 1; }
done
MTEST_HOST=$host-desktop mtest gate --set full --group "$GITHUB_RUN_ID-desktop-$host"

echo "::group::the images"
chmod +x "$images"/*.oke
for image in letter triangle; do
  OPENSAL="$images/osal.oke" OPENHAL_DISPLAY="$OSAL_TEST_DISPLAYS" okrun "$images/$image.oke" --check
done
echo "::endgroup::"

# What happened to a program is the same on every system: a session of a person at `letter`, recorded on Linux, is played here, and its
# pictures are those of the repository, byte for byte. One recorded here is played as well. Where `letter` draws otherwise, by intent,
# a person records another: osal-session record tests/session/letter.session -- letter, and takes the pictures of `play --seen`.
echo "::group::a session"
session() { okrun "$images/osal-session.oke" "$@"; }
session play tests/session/letter.session --seen seen -- "$images/letter.oke"
for surface in 1 2; do cmp "seen/$surface.png" "tests/session/letter-$surface.png"; done
OPENSAL="$images/osal.oke" OPENHAL_DISPLAY="$OSAL_TEST_DISPLAYS" session record here.session -- "$images/letter.oke" --check
session play here.session -- "$images/letter.oke" --check
echo "::endgroup::"
