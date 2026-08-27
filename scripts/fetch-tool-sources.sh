#!/usr/bin/env bash

set -Eeuo pipefail

project=$(cd "$(dirname "$0")/.." && pwd)
upstream="$project/upstream"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/astra-tool-sources.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

bash_version="5.3"
bash_url="https://ftp.gnu.org/gnu/bash/bash-${bash_version}.tar.gz"
tcc_url="https://github.com/TinyCC/tinycc.git"

mkdir -p "$upstream"

if [[ -e "$upstream/bash-${bash_version}" ]]; then
    printf 'Bash source already exists: %s\n' "$upstream/bash-${bash_version}"
else
    archive="$tmp/bash-${bash_version}.tar.gz"
    curl --fail --location --proto '=https' --tlsv1.2 --retry 3 \
        "$bash_url" --output "$archive"
    mkdir "$upstream/bash-${bash_version}"
    tar -xzf "$archive" --strip-components=1 -C "$upstream/bash-${bash_version}"
    printf 'Fetched GNU Bash %s source from %s\n' "$bash_version" "$bash_url"
fi

if [[ -e "$upstream/tinycc" ]]; then
    printf 'TinyCC source already exists: %s\n' "$upstream/tinycc"
else
    git clone --depth 1 "$tcc_url" "$upstream/tinycc"
    printf 'Fetched TinyCC source from %s\n' "$tcc_url"
fi

cat > "$upstream/SOURCES.txt" <<EOF
Astra language sources

GNU Bash ${bash_version}
  URL: ${bash_url}
  Tree: upstream/bash-${bash_version}

TinyCC
  URL: ${tcc_url}
  Tree: upstream/tinycc

These are upstream source trees, not binaries. Astra's current kernel can
build and execute embedded Lua, but it cannot yet execute Bash or compiled C:
that requires userspace processes, an ELF loader, libc, and persistent files.
EOF

printf 'Language source trees are ready under %s/upstream.\n' "$project"
