# Astra language sources

The project can fetch upstream source trees for the planned C and Bash
components:

```sh
make fetch-tool-sources
```

This downloads GNU Bash 5.3 from the GNU FTP archive and TinyCC from its
upstream Git repository into `upstream/bash-5.3/` and `upstream/tinycc/`.

They are source trees, not prebuilt binaries. Astra embeds Lua 5.5 directly in
the kernel and can now load a trusted freestanding C ELF32 program through its
bootstrap native ABI. Run `native-test` inside Astra or build the offline boot
test with `make native-selftest-iso`.

TinyCC and GNU Bash themselves still require an isolated userspace process
model, syscalls, libc/POSIX support, pipes, signals, persistent storage, and a
larger VFS. Until those pieces and the source ports are complete, `languages`
reports TinyCC and Bash as unavailable rather than delegating execution to
Linux. The existing `astrash` remains Astra's native interactive shell.
