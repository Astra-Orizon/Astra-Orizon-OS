# Chromium Port Notes

Native upstream HTML/CSS/JavaScript support is now Astra's first implementation
priority. See [priorities and acceptance criteria](PRIORITIES.md).

The pinned Chromium source checkout lives in `chromium-src/` and is used as the
reference for portable parser data and process boundaries. It is not a host
browser and is never launched as a dependency.

## Current Astra Browser

Astra currently has a kernel-resident browser:

- HTTP/1.0 and partial HTTPS transport
- DNS/TCP/TLS code in `src/kernel/kernel.c`
- a text renderer over the framebuffer
- a basic HTML stripper

That design can be improved into a small native renderer, but it cannot run
Chromium directly.

## Why the Full Engine Is Not Linked Yet

The complete Chromium engine expects platform services that Astra is still
implementing. Before its C++ engine can run, Astra needs:

- native user processes and an Astra executable loader
- virtual memory, `mmap`, shared libraries, and page protection
- threads, futexes, timers, signals, and process isolation
- an Astra filesystem and handle model
- sockets mapped to Astra's networking stack
- fonts, text shaping, Unicode/ICU data, image codecs, and certificates
- a graphics/window stack usable by Skia/Ozone
- sandbox primitives or a supported way to disable/rework them
- a C++ runtime and Astra compiler/runtime support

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

   Grow Astra's native services until Chromium's engine can be built as an
   Astra application. This is the route for full HTML, CSS, and JavaScript
   compatibility.

   Milestones:

   - process model and virtual memory
   - syscall ABI and libc port
   - Astra userspace executable loader
   - pthread/futex/timer/signal support
   - VFS and persistent storage
   - socket API mapped to the Astra network stack
   - framebuffer/window/input service
   - C++ runtime support
   - build or cross-build Chromium against that environment

## Build status

## Source checkout and Astra boundary

An official shallow Chromium checkout is now present at `chromium-src/` at
revision `81d639ff0f`. It is reference source only until Astra's platform
boundary is implemented. Chromium's documented browser, renderer, GPU, and
network process split maps to Astra's native process roles in
`src/kernel/astra_process.h`.

The checkout is not built as a Mac application and is not linked to a host
browser. The Astra port will consume the engine layers behind a native
platform adapter, with Astra-owned memory, scheduling, IPC, graphics, storage,
and networking. `make run` remains the boot gate: it must launch the adapted
browser process before this port can be called Chromium support.

`make chromium-entities` regenerates `src/kernel/astra_html_entities.h` from
Blink's checked-in HTML entity data. The native parser now uses that generated
table, while retaining its numeric-reference path for values outside the
single-byte framebuffer range.
