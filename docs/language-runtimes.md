# Astra native language runtimes

Astra production images are self-contained. They do not send source code,
browser requests, DNS lookups, or TLS traffic to the build PC.

Currently executable inside Astra:

- Lua 5.5, embedded directly in the kernel.
- Trusted freestanding i386 C executables through the Astra native ELF32 ABI.
  Run `native-test` to execute the embedded example built from
  `native/hello.c`.

The native ABI loader validates ELF32 headers and load ranges, loads `PT_LOAD`
segments, and provides versioned Astra output and memory functions. The
offline QEMU test is built with `make native-selftest-iso` and is tested with
QEMU networking disabled.

Not yet executable inside Astra:

- TinyCC from `upstream/tinycc/`.
- GNU Bash 5.3 from `upstream/bash-5.3/`.

Those are downloaded source trees ready for porting, not Astra runtimes yet.
They require isolated processes, syscalls, libc/POSIX functions, pipes,
signals, a larger filesystem and persistent storage. Astra reports this
honestly from the `languages`, `tcc`, and `bash` commands.

Linux, macOS, or another OS may compile an Astra image, just as a compiler can
cross-build firmware. No facilities from that build OS are available or
required after Astra boots on a real PC.
