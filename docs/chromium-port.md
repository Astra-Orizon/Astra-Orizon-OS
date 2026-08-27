# Chromium Port Notes

`/home/henry/Downloads/chromium-main.zip` is a Chromium source snapshot. It contains
Blink, V8, Skia, network code, UI code, and build metadata, but it is not a
drop-in HTML/CSS/JS library for Astra Orizon.

## Current Astra Browser

Astra currently has a kernel-resident browser:

- HTTP/1.0 and partial HTTPS transport
- DNS/TCP/TLS code in `kernel.c`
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

## Useful Command

Run:

```sh
make chromium-info
```

That checks the local archive and confirms the Chromium source files Astra would
eventually need to build against.
