# Astra native language runtimes

Astra production images are self-contained. They do not send source code,
browser requests, DNS lookups, or TLS traffic to the build PC.

Currently executable inside Astra:

- Lua 5.5.1, embedded directly in the kernel from the verified release source.
- A native Bash 5.3.15 compatibility runtime for `.sh` files, assignments,
  `$NAME`/`${NAME}` expansion, `export`, Astra shell commands, and `bash -c`.
  The official patched GNU source remains under `upstream/bash-5.3/`.
- Trusted freestanding i386 C executables through the Astra native ELF32 ABI.
  Run `native-test` to execute the embedded example built from
  `src/apps/native/hello.c`.

The native ABI loader validates ELF32 headers and load ranges, loads `PT_LOAD`
segments, and provides versioned Astra output and memory functions. The
offline QEMU test is built with `make native-selftest-iso` and is tested with
QEMU networking disabled.

Not executable inside Astra:

- TinyCC 0.9.28rc; its source is under `upstream/tinycc/`.
- The complete GNU Bash executable. Job control, subprocesses, pipes,
  redirections, signals, and the full POSIX environment still require Astra's
  future process/syscall/libc layer.
- Python, JavaScript, Rust, Go, Java, and C++; these are editor templates only.

No host execution bridge is present. Full GNU Bash and TinyCC execution requires
isolated processes, syscalls, libc/POSIX functions, pipes, signals, a larger
filesystem, and persistent storage. `make run` and `make run-macos` use the same
self-contained Astra runtime model as the hardware image.

Linux, macOS, or another OS may compile an Astra image, just as a compiler can
cross-build firmware. No facilities from that build OS are available or
required after Astra boots on a real PC.
