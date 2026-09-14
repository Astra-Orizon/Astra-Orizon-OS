#!/usr/bin/env bash

set -Eeuo pipefail

project=$(cd "$(dirname "$0")/.." && pwd)
upstream="$project/upstream"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/astra-tool-sources.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

bash_version="5.3"
bash_patchlevel="15"
bash_url="https://ftp.gnu.org/gnu/bash/bash-${bash_version}.tar.gz"
bash_patch_url="https://ftp.gnu.org/gnu/bash/bash-${bash_version}-patches"
lua_version="5.5.1"
lua_sha256="1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce"
lua_url="https://www.lua.org/ftp/lua-${lua_version}.tar.gz"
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

current_patchlevel=$(sed -n 's/^#define[[:space:]][[:space:]]*PATCHLEVEL[[:space:]][[:space:]]*//p' \
    "$upstream/bash-${bash_version}/patchlevel.h")
if (( current_patchlevel > bash_patchlevel )); then
    printf 'GNU Bash tree patch level %s is newer than pinned level %s.\n' \
        "$current_patchlevel" "$bash_patchlevel" >&2
    exit 1
fi
if (( current_patchlevel < bash_patchlevel )); then
    for ((patch_number=current_patchlevel + 1; patch_number<=bash_patchlevel; patch_number++)); do
        patch_name=$(printf 'bash53-%03d' "$patch_number")
        patch_file="$tmp/$patch_name"
        curl --fail --location --proto '=https' --tlsv1.2 --retry 3 \
            "$bash_patch_url/$patch_name" --output "$patch_file"
        (
            cd "$upstream/bash-${bash_version}"
            patch --batch --forward -p0 < "$patch_file"
        )
        printf 'Applied GNU Bash patch %s.\n' "$patch_name"
    done
else
    printf 'GNU Bash source is current: %s.%s\n' "$bash_version" "$bash_patchlevel"
fi

current_lua_version=""
if [[ -f "$upstream/lua/lua.h" ]]; then
    current_lua_version=$(awk '
        $2 == "LUA_VERSION_MAJOR_N" { major=$3 }
        $2 == "LUA_VERSION_MINOR_N" { minor=$3 }
        $2 == "LUA_VERSION_RELEASE_N" { release=$3 }
        END { if (major != "" && minor != "" && release != "") print major "." minor "." release }
    ' "$upstream/lua/lua.h")
fi
if [[ "$current_lua_version" == "$lua_version" ]]; then
    printf 'Lua source is current: %s\n' "$lua_version"
else
    lua_archive="$tmp/lua-${lua_version}.tar.gz"
    curl --fail --location --proto '=https' --tlsv1.2 --retry 3 \
        "$lua_url" --output "$lua_archive"
    actual_lua_sha256=$(shasum -a 256 "$lua_archive" | awk '{print $1}')
    if [[ "$actual_lua_sha256" != "$lua_sha256" ]]; then
        printf 'Lua source checksum mismatch: expected %s, got %s\n' \
            "$lua_sha256" "$actual_lua_sha256" >&2
        exit 1
    fi
    tar -xzf "$lua_archive" -C "$tmp"
    mkdir -p "$upstream/lua"
    cp -R "$tmp/lua-${lua_version}/src/." "$upstream/lua/"
    cp "$tmp/lua-${lua_version}/README" "$upstream/lua/UPSTREAM_README"
    printf 'Refreshed embedded Lua source to %s from %s\n' "$lua_version" "$lua_url"
fi

if [[ -e "$upstream/tinycc" ]]; then
    printf 'TinyCC source already exists: %s\n' "$upstream/tinycc"
else
    git clone --depth 1 "$tcc_url" "$upstream/tinycc"
    printf 'Fetched TinyCC source from %s\n' "$tcc_url"
fi

cat > "$upstream/SOURCES.txt" <<EOF
Astra language source inventory

GNU Bash ${bash_version}, official patch level ${bash_patchlevel}
  URL: ${bash_url}
  Patches: ${bash_patch_url}/bash53-001 through bash53-$(printf '%03d' "$bash_patchlevel")
  Tree: upstream/bash-${bash_version}

TinyCC
  URL: ${tcc_url}
  Tree: upstream/tinycc

Lua ${lua_version}
  URL: ${lua_url}
  SHA-256: ${lua_sha256}
  Tree: upstream/lua

Lua is compiled into Astra. Bash and TinyCC are source-only port inputs and
are not executable inside Astra. No host execution bridge is used.
EOF

printf 'Language source trees are ready under %s/upstream.\n' "$project"
