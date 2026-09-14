# Chromium Port Notes

Native upstream HTML/CSS/JavaScript support is now Astra's first implementation
priority. See [priorities and acceptance criteria](PRIORITIES.md).

An earlier version of this document referred to a Chromium archive on another
machine. No Chromium source checkout or usable archive was located in this
project or the current Mac's Downloads search on 2026-09-05. A source snapshot,
if obtained, would still require its dependencies and an Astra platform port.

## Current Astra Browser

Astra currently has a kernel-resident browser:

- HTTP/1.0 and partial HTTPS transport
- DNS/TCP/TLS code in `src/kernel/kernel.c`
- a text renderer over the framebuffer
- a basic HTML stripper

That design can be improved into a small native renderer, but it cannot run
Chromium directly.

## Why Chromium Does Not Link Into This Kernel

Chromium expects a full host operating system. Before Chromium can run, Astra
would need at least:

- user processes and an ELF loader
- virtual memory, `mmap`, shared libraries, and page protection
- threads, futexes, timers, signals, and process isolation
- a POSIX-like filesystem and file descriptors
- sockets compatible with Chromium's networking stack
- fonts, text shaping, Unicode/ICU data, image codecs, and certificates
- a graphics/window stack usable by Skia/Ozone
- sandbox primitives or a supported way to disable/rework them
- a C++ runtime, libc/libstdc++, compiler-rt, and unwind/runtime support

Blink and V8 are also not standalone parsers. They are tightly coupled to
Chromium's platform, scheduler, memory, IPC, and build systems.

## Feasible Routes

1. Native Astra browser

   Keep the current kernel browser and implement a deliberately small subset of
   HTML/CSS/JS:

   - parse common block/inline tags
   - render styled text, boxes, links, images, and forms
   - support simple CSS selectors and inline style attributes
   - add a tiny script interpreter for simple DOM text updates

   This keeps Astra small and bootable, but it will never be "full Chromium".

2. Chromium-capable Astra

   Grow Astra into a Unix-like OS or add a Linux-compatible userland layer, then
   build Chromium as a userspace app. This is the route for full HTML, CSS, and
   JavaScript compatibility.

   Milestones:

   - process model and virtual memory
   - syscall ABI and libc port
   - ELF userspace loader
   - pthread/futex/timer/signal support
   - VFS and persistent storage
   - socket API mapped to the existing network stack
   - framebuffer/window/input service
   - C++ runtime support
   - build or cross-build Chromium against that environment

## Build status

There is currently no Chromium build or run target in Astra's Makefile.
`make run` starts Astra's limited kernel browser. It does not launch Chromium.
