#!/usr/bin/env bash

set -Eeuo pipefail

project=$(cd "$(dirname "$0")/.." && pwd)
runtime="$project/build/language-runtime"
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.logicalcpu 2>/dev/null || printf '2')

[[ -x "$project/upstream/bash-5.3/configure" ]] || {
    printf 'Missing GNU Bash source; run make fetch-tool-sources first.\n' >&2
    exit 1
}
[[ -x "$project/upstream/tinycc/configure" ]] || {
    printf 'Missing TinyCC source; run make fetch-tool-sources first.\n' >&2
    exit 1
}

mkdir -p "$runtime/tinycc-build" "$runtime/bash-build"

tinycc_source_version=$(cat "$project/upstream/tinycc/VERSION")
bash_patchlevel=$(sed -n 's/^#define[[:space:]][[:space:]]*PATCHLEVEL[[:space:]][[:space:]]*//p' \
    "$project/upstream/bash-5.3/patchlevel.h")
tinycc_stamp="tinycc-${tinycc_source_version}"
bash_stamp="bash-5.3.${bash_patchlevel}"

if [[ ! -x "$runtime/tinycc/bin/tcc" ]] || \
   [[ "$(cat "$runtime/.tinycc-source-version" 2>/dev/null || true)" != "$tinycc_stamp" ]]; then
    rm -rf "$runtime/tinycc-build" "$runtime/tinycc"
    mkdir -p "$runtime/tinycc-build"
    (
        cd "$runtime/tinycc-build"
        "$project/upstream/tinycc/configure" --prefix="$runtime/tinycc"
        make -j"$jobs"
        make install
    )
fi

if [[ ! -x "$runtime/bash/bin/bash" ]] || \
   [[ "$(cat "$runtime/.bash-source-version" 2>/dev/null || true)" != "$bash_stamp" ]]; then
    rm -rf "$runtime/bash-build" "$runtime/bash"
    mkdir -p "$runtime/bash-build"
    (
        cd "$runtime/bash-build"
        "$project/upstream/bash-5.3/configure" \
            --prefix="$runtime/bash" --without-bash-malloc
        make -j"$jobs"
        make install
    )
fi

printf '%s\n' "$tinycc_stamp" > "$runtime/.tinycc-source-version"
printf '%s\n' "$bash_stamp" > "$runtime/.bash-source-version"
printf '%s-%s\n' "$bash_stamp" "$tinycc_stamp" > "$runtime/.source-version"

"$runtime/tinycc/bin/tcc" -v
"$runtime/bash/bin/bash" --version | sed -n '1p'
