#!/usr/bin/env bash

set -Eeuo pipefail

project=$(cd "$(dirname "$0")/.." && pwd)
runtime="$project/build/language-runtime"
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf '2')

[[ -x "$project/upstream/bash-5.3/configure" ]] || {
    printf 'Missing GNU Bash source; run make fetch-tool-sources first.\n' >&2
    exit 1
}
[[ -x "$project/upstream/tinycc/configure" ]] || {
    printf 'Missing TinyCC source; run make fetch-tool-sources first.\n' >&2
    exit 1
}

mkdir -p "$runtime/tinycc-build" "$runtime/bash-build"

if [[ ! -x "$runtime/tinycc/bin/tcc" ]]; then
    (
        cd "$runtime/tinycc-build"
        "$project/upstream/tinycc/configure" --prefix="$runtime/tinycc"
        make -j"$jobs"
        make install
    )
fi

if [[ ! -x "$runtime/bash/bin/bash" ]]; then
    (
        cd "$runtime/bash-build"
        "$project/upstream/bash-5.3/configure" \
            --prefix="$runtime/bash" --without-bash-malloc
        make -j"$jobs"
        make install
    )
fi

"$runtime/tinycc/bin/tcc" -v
"$runtime/bash/bin/bash" --version | sed -n '1p'
