#!/usr/bin/env bash
# osal's rules, checked on every push before the builds:
#   systems  nothing here is any system's: no header but Vulkan's, no preprocessor, no source or dependency that a manifest has for one system
#   layers   a module imports the standard library, openkal, openhal, opensal and osal's own: never xlings, Luban or a desktop; what
#            Vulkan draws in, mvulkan as well; the tool that starts programs, what starts them and reads its words
#   layout   a package says what it is in a README.md; a README has at most 50 lines
#   privacy  nothing identifies a person; `privacy-ok: <why>` for a line that must
set -euo pipefail
cd "$(dirname "$0")/.."
fail=0
wrong() { echo "$1"; echo "$2"; fail=1; }

hits="$(git ls-files '*.cpp' '*.cppm' | xargs grep -nE '^[[:space:]]*#[[:space:]]*(include|if|ifdef|ifndef|elif|define|pragma)\b' | grep -vE '^(modules/vulkan|apps/triangle)/[^:]+:[0-9]+:#include <vulkan/vulkan_core\.h>$' || true)"
[[ -z "$hits" ]] || wrong "systems: a header or the preprocessor:" "$hits"
hits="$(git ls-files '*/mcpp.toml' | xargs grep -nE '^\[target\.|^\[feature' || true)"
[[ -z "$hits" ]] || wrong "systems: a package that is another on some system:" "$hits"

hits="$(git ls-files '*.cpp' '*.cppm' | xargs grep -nE '^[[:space:]]*(export[[:space:]]+)?import[[:space:]]+' \
        | grep -vE 'import[[:space:]]+(std|openkal(\.[a-z_]+)*|openhal(\.[a-z_]+)*|opensal(\.[a-z_]+)*|osal(\.[a-z_]+)*);' | grep -vE '^(tests|apps/[a-z]+/tests)/[^:]+:[0-9]+:import mcpplibs\.' \
        | grep -vE '^(modules/vulkan|apps/triangle)/[^:]+:[0-9]+:(export )?import luban\.mvulkan;$' | grep -vE '^apps/session/[^:]+:[0-9]+:import mcpplibs\.(cmdline|os\.(env|process));$' || true)"
[[ -z "$hits" ]] || wrong "layers: a module of neither the standard library, openkal, openhal, opensal nor osal:" "$hits"

while IFS= read -r file; do
  git ls-files --error-unmatch "${file%/mcpp.toml}/README.md" >/dev/null 2>&1 || wrong "layout:" "$file: a package without a README.md that says what it is"
done < <(git ls-files 'modules/*/mcpp.toml' 'apps/*/mcpp.toml')
while IFS= read -r file; do
  (( $(wc -l < "$file") <= 50 )) || wrong "layout:" "$file has more than 50 lines"
done < <(git ls-files 'README.md' '*/README.md')

allowed_home='([a-z]|user|runner|you|alice|bob|me|demo|dev|example|root|someone|USER|test|<[^>]*>|\$[A-Za-z_{(]+)'
pat="(?<![A-Za-z0-9_./-])/home/(?!${allowed_home}/)[a-z][a-z0-9_-]*/|(?<![A-Za-z0-9_.-])/Users/(?!${allowed_home}/|Shared/)[A-Za-z][A-Za-z0-9_-]*/|[A-Za-z0-9._%+-]+@(gmail|qq|163|126|outlook|hotmail|yahoo|foxmail|icloud)\\.com"
hits="$(git ls-files -z | xargs -0 grep -nIP -- "$pat" 2>/dev/null | grep -v 'privacy-ok:' | grep -v '^tools/lint.sh:' || true)"
[[ -z "$hits" ]] || wrong "privacy: these lines identify a person:" "$hits"

[[ $fail == 0 ]] && echo "lint: PASS (systems, layers, layout, privacy)"
exit $fail
