# Native JavaScript in Astra

Astra now embeds the official QuickJS 2026-06-04 C engine directly into its
freestanding i386 kernel. It does not execute JavaScript on Linux, macOS,
Node.js, or the optional WebKit service. Build this image with `WEB_COMPAT=0`.

## Implemented

- Real language parsing and evaluation, lexical scope, closures, classes,
  arrays, objects, BigInt, Unicode/regular expressions, JSON, typed arrays,
  generators, proxies, promises and async/await through QuickJS.
- A separate runtime for each page, a 4 MiB allocation budget, a 24 KiB stack
  budget, an interrupt budget and a bounded promise-job drain.
- Inline classic scripts and external classic scripts in document order.
  External scripts use native HTTP/TLS and at most four redirects. HTTPS
  pages cannot load insecure HTTP scripts.
- `window`, `self`, `console.log/warn/error`, `alert`,
  `document.getElementById`, element `textContent`/`innerText`, and colour,
  background and display style setters, connected to Astra's existing rows.
- Inline click handlers run with their element as `this`.
- `location.assign` and `location.href` assignment, with a navigation-depth
  limit. JavaScript obeys the browser setting.
- Page scripts are separated so lexical declarations persist, while a
  trailing comment cannot swallow the next script. JSON script data is ignored.

## Important limits

This is a real JavaScript engine port, not a complete modern web browser.
**ChatGPT's interactive website is not supported yet.** Module fetching/import
resolution, a full DOM tree, element creation, browser event dispatch/timers,
fetch/XHR, streams, storage, cookies/session integration and modern layout
remain unfinished. Unsupported modules produce a browser status message.

The browser currently emits text rows, not DOM nodes. Scripts run after the
HTML rows are parsed; parser-blocking, async and defer scheduling are not yet
implemented. Inline source is limited to 128 KiB total, external source to
256 KiB per response, and a page to 32 classic scripts. Runtime errors appear
in the browser and serial output; the engine does not emulate missing APIs.

The initial Astra x87 math backend is not a correctly-rounded libm and has
known limitations for extreme inputs. Date uses the UTC hardware clock with
one-second precision. This port has not passed the full ECMAScript test262
suite. Kernel-mode execution is not a security boundary against engine bugs.

## Verification

`make javascript-test WEB_COMPAT=0` builds and boots the actual i386 kernel
under QEMU, with no network, disks or host runtime. The suite checks modern
language features, DOM text and inline click handlers, async promise jobs,
infinite-loop interruption, exceptions, repeated runtime creation/destruction,
multiple HTML scripts, JSON data exclusion, and the disabled JavaScript setting.

The native JavaScript suite and existing native CSS suite passed on 2026-09-11.
The UEFI hardware image also built successfully. These are integration checks,
not a claim that arbitrary websites or ChatGPT sign-in work.

## Source provenance

Source: https://bellard.org/quickjs/quickjs-2026-06-04.tar.xz

SHA-256: `b376e839b322978313d929fd20663b11ba58b75df5a46c126dd19ea2fa70ad2a`

The upstream MIT license remains in `upstream/quickjs-2026-06-04/LICENSE`.
The only upstream change disables OS-thread-dependent Atomics when `__astra__`
is defined. Astra's headers and adapters live in `src/runtime/javascript/`.
