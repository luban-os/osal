#!/usr/bin/env bash
# Compiles the shaders beside it into ../src/shaders.cppm, with the glslc of shaderc: apps/triangle/shaders/make.sh
set -euo pipefail
cd "$(dirname "$0")"
{
  echo "// Made from shaders/ by shaders/make.sh; not written by hand."
  echo "export module osal.triangle.shaders;"
  echo
  echo "import std;"
  echo
  echo "export namespace osal::shaders {"
  for f in *.vert *.frag; do
    echo; echo "inline constexpr std::uint32_t ${f/./_}[] {"
    glslc -O --target-env=vulkan1.1 -mfmt=num "$f" -o - | sed 's/^/    /; s/$/,/; s/,,$/,/'
    echo "};"
  done
  echo; echo "}  // namespace osal::shaders"
} > ../src/shaders.cppm
