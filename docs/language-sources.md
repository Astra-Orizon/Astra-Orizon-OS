# Astra language sources

The project can fetch and refresh the upstream language source inventory:

```sh
make fetch-tool-sources
```

This downloads GNU Bash 5.3 from GNU, applies the current pinned official patch
set, fetches TinyCC from its upstream repository, and refreshes the verified
Lua 5.5.1 release under `upstream/lua/`.

They are source trees, not prebuilt binaries. Astra embeds Lua 5.5.1 directly in
the kernel and can now load a trusted freestanding C ELF32 program through its
bootstrap native ABI. Run `native-test` inside Astra or build the offline boot
test with `make native-selftest-iso`.

`make host-toolchain-check` can compile the vendored trees on the build machine
as a portability check. Those outputs are never placed in an Astra image and
are not Astra runtimes. TinyCC and Bash still require an isolated userspace
process model, syscalls, libc/POSIX support, pipes, signals, persistent storage,
and a larger VFS before they can become native Astra programs. The existing
`astrash` remains Astra's native interactive shell.
