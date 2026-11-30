#!/bin/sh
# Configure bounded Fast appraisals against the canonical native implementation.
set -eu

usage() {
    cat <<'HELP'
Usage:
  _appraisal/algorithms-fastModem/build.sh configure [CMAKE_ARGS...]
  _appraisal/algorithms-fastModem/build.sh build TARGET [TARGET...]

configure creates the dedicated build/fast-appraisal tree. CMake arguments
follow configure and may be used to select a compiler or other build options.
build configures a new tree, then builds the named appraisal targets.

Set FAST_APPRAISAL_BUILD_DIR to use another dedicated output directory.
Set CMAKE_BUILD_PARALLEL_LEVEL or DATAPUMP_JOBS to choose build concurrency.
HELP
}

die() {
    printf '%s\n' "fast appraisal build: $*" >&2
    exit 2
}

script_directory=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_directory=$(CDPATH= cd -- "$script_directory/../.." && pwd -P)
appraisal_hook=$script_directory/cmake/register.cmake
appraisal_build=${FAST_APPRAISAL_BUILD_DIR:-"$repo_directory/build/fast-appraisal"}
case "$appraisal_build" in
    /*) ;;
    *) appraisal_build=$repo_directory/$appraisal_build ;;
esac

has_executable() {
    type "$1" >/dev/null 2>&1
}

check_owned_build() {
    [ -f "$appraisal_build/CMakeCache.txt" ] ||
        die "build directory has no CMake cache: $appraisal_build"
    cached_hook=$(sed -n 's/^CMAKE_PROJECT_DataPump_INCLUDE:[^=]*=//p' \
        "$appraisal_build/CMakeCache.txt")
    [ "$cached_hook" = "$appraisal_hook" ] ||
        die "build directory belongs to another CMake project; choose a fresh FAST_APPRAISAL_BUILD_DIR"
    testing=$(sed -n 's/^BUILD_TESTING:BOOL=//p' "$appraisal_build/CMakeCache.txt")
    cli=$(sed -n 's/^DATAPUMP_BUILD_CLI:BOOL=//p' "$appraisal_build/CMakeCache.txt")
    [ "$testing" = OFF ] && [ "$cli" = OFF ] ||
        die "appraisal build must keep the main test suite and CLI disabled"
}

configure_build() {
    [ -f "$appraisal_hook" ] || die "appraisal CMake registration is missing: $appraisal_hook"
    has_executable "$repo_directory/build.sh" || die "the repository build wrapper is not executable"
    if [ -f "$appraisal_build/CMakeCache.txt" ]; then
        check_owned_build
    fi
    "$repo_directory/build.sh" configure --cli --build-dir "$appraisal_build" -- \
        -DDATAPUMP_TRIAD_VULKAN=OFF "$@" \
        "-DCMAKE_PROJECT_DataPump_INCLUDE=$appraisal_hook" \
        -DBUILD_TESTING=OFF -DDATAPUMP_BUILD_CLI=OFF
    check_owned_build
}

build_jobs() {
    selected_jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-${DATAPUMP_JOBS:-}}
    if [ -z "$selected_jobs" ]; then
        if has_executable python3; then
            selected_jobs=$(python3 -B "$repo_directory/tools/build_capacity.py" 2>/dev/null || printf '')
        fi
    fi
    case "$selected_jobs" in
        ''|*[!0-9]*|0) selected_jobs=1 ;;
    esac
    printf '%s\n' "$selected_jobs"
}

[ "$#" -gt 0 ] || { usage >&2; exit 2; }
action=$1
shift
case "$action" in
    configure)
        if [ "${1:-}" = -- ]; then shift; fi
        configure_build "$@"
        ;;
    build)
        [ "$#" -gt 0 ] || die "build needs at least one appraisal target"
        if [ -f "$appraisal_build/CMakeCache.txt" ]; then
            check_owned_build
        else
            configure_build
        fi
        cmake --build "$appraisal_build" --config Release --target "$@" --parallel "$(build_jobs)"
        ;;
    --help|-h)
        usage
        ;;
    *)
        usage >&2
        die "unknown action: $action"
        ;;
esac
