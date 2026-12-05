#!/usr/bin/env bash
# C2: regenerate the release-compatibility fixtures of ONE release with that release's own code.
#
#   JUCE_DIR=<juce 9.0.6 checkout> bash tools/compat_releases/regenerate.sh <release> <release_src_dir> <out_dir>
#
# <release>          v0.1.1 | v0.1.2 | v0.2.0 | v0.2.1 | v0.2.2 | v0.2.3
# <release_src_dir>  plain export (no .git needed) of that release's commit
# <out_dir>          empty directory (created if missing); receives exactly the files of
#                    tests/data/compat_releases/<release>/
#
# Builds tools/compat_releases/generate.cpp against <release_src_dir>/core (scratch build under $TMPDIR), runs it, and
# removes the scratch build. Offline; the output does not depend on the machine, the paths, the time or the locale.
set -euo pipefail
export LC_ALL=C LANG=C TZ=UTC
umask 022

die() { echo "regenerate.sh: $*" >&2; exit 1; }
[ $# -eq 3 ] || die "usage: JUCE_DIR=<juce> bash $0 <release> <release_src_dir> <out_dir>"
release="$1"; src="$2"; out="$3"
[ -n "${JUCE_DIR:-}" ] || die "JUCE_DIR is not set (JUCE 9.0.6, commit 654bdbc7)"
[ -f "$JUCE_DIR/CMakeLists.txt" ] || die "JUCE_DIR=$JUCE_DIR is not a JUCE source tree"

case "$release" in
  v0.1.1) level=0 ;; v0.1.2) level=1 ;; v0.2.0) level=2 ;;
  v0.2.1) level=3 ;; v0.2.2) level=4 ;; v0.2.3) level=5 ;;
  *) die "unknown release '$release'" ;;
esac

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
src="$(cd "$src" && pwd -P)" || die "release_src_dir does not exist"
juce="$(cd "$JUCE_DIR" && pwd -P)"
[ -f "$src/core/include/sd/Kit.h" ] && [ -f "$src/CMakeLists.txt" ] || die "$src is not a Sampler Dudu source tree"
version="$(sed -n 's/^project(SamplerDudu VERSION \([0-9.]*\).*/\1/p' "$src/CMakeLists.txt")"
[ "v$version" = "$release" ] || die "$src is version '$version', not $release"

mkdir -p "$out"
out="$(cd "$out" && pwd -P)"
[ -z "$(ls -A "$out")" ] || die "$out is not empty"

# the release's own core source list (add_library(sd_core ...) in its CMakeLists.txt)
core_srcs="$(sed -n '/add_library(sd_core/,/SrcAvx\.cpp)/p' "$src/CMakeLists.txt" | grep -o 'core/src/[A-Za-z0-9_]*\.cpp' || true)"
[ -n "$core_srcs" ] || die "cannot read the core source list from $src/CMakeLists.txt"

scratch="$(mktemp -d "${TMPDIR:-/tmp}/compat_regen.XXXXXXXX")"
trap 'rm -rf "$scratch"' EXIT
mkdir -p "$scratch/proj" "$scratch/build"

{
  echo 'cmake_minimum_required(VERSION 3.22)'
  echo 'project(CompatGenerate VERSION 1.0.0 LANGUAGES C CXX)'
  echo 'set(CMAKE_CXX_STANDARD 20)'
  echo 'set(CMAKE_CXX_STANDARD_REQUIRED ON)'
  echo "add_subdirectory(\"$juce\" juce)"
  echo 'juce_add_console_app(compat_generate PRODUCT_NAME "compat_generate")'
  echo 'target_sources(compat_generate PRIVATE'
  echo "  \"$here/generate.cpp\""
  for f in $core_srcs; do echo "  \"$src/$f\""; done
  echo ')'
  echo "target_include_directories(compat_generate PRIVATE \"$src/core/include\")"
  echo "set_source_files_properties(\"$src/core/src/SrcAvx.cpp\" PROPERTIES COMPILE_OPTIONS \"-mavx\")"
  echo "target_compile_definitions(compat_generate PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0"
  echo "  JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_STANDALONE_APPLICATION=1 SD_VERSION_STRING=\"$version\" CR_LEVEL=$level CR_RELEASE=\"$release\")"
  echo 'target_compile_options(compat_generate PRIVATE -ffp-contract=off)'
  echo 'target_link_libraries(compat_generate PRIVATE juce::juce_audio_formats juce::juce_audio_basics juce::juce_core'
  echo '  juce::juce_recommended_config_flags ${CMAKE_DL_LIBS} pthread)'
} > "$scratch/proj/CMakeLists.txt"

gen=()
command -v ninja >/dev/null 2>&1 && gen=(-G Ninja)
echo "regenerate.sh: building the $release generator (scratch: $scratch)"
cmake "${gen[@]}" -S "$scratch/proj" -B "$scratch/build" -DCMAKE_BUILD_TYPE=Release > "$scratch/configure.log" 2>&1 \
  || { tail -40 "$scratch/configure.log" >&2; die "configure failed"; }
cmake --build "$scratch/build" --target compat_generate -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)" > "$scratch/build.log" 2>&1 \
  || { tail -60 "$scratch/build.log" >&2; die "build failed"; }
exe="$(find "$scratch/build" -type f -name compat_generate -perm -u+x | head -1)"
[ -n "$exe" ] || die "generator binary not found"

( cd "$scratch" && "$exe" "$out" ) || die "generator failed"
echo "regenerate.sh: $release fixtures written to $out"
