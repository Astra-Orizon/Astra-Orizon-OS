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

## Browser API update

- Inline and external ES modules, relative imports, dynamic import, module caching,
  `import.meta.url`, and top-level await run through QuickJS.
- `EventTarget`, event listeners, capture/bubble dispatch, once/passive listeners,
  cancellation, `onclick`, `CustomEvent`, and basic abort signals are available.
- `setTimeout`, `setInterval`, cancellation, `queueMicrotask`, and `performance.now`
  use the browser event loop and a calibrated clock.
- Basic element/text/fragment creation, insertion/removal, IDs, text updates and
  click dispatch connect to the existing renderer.
- `fetch` supports GET with text/JSON responses, same-origin requests and a basic
  Access-Control-Allow-Origin check. TLS validation and mixed-content blocking
  remain enabled. Network I/O is synchronous internally.
- Module pages receive DOMContentLoaded and load notifications.

## Limits

This remains a small browser implementation. ChatGPT's interactive website is
not supported. Parsed HTML is still represented as rows, not a complete DOM tree;
selectors, HTML fragment parsing, full attributes, layout, cookies, storage,
POST requests, custom request headers, streaming and XHR remain incomplete.
Scripts execute after HTML parsing rather than using browser-standard async/defer
scheduling. Timer callbacks are bounded and microtasks drain after each tick.

Source sizes, node counts and memory are bounded. Text rows hold 93 characters;
JavaScript has a 4 MiB heap and 24 KiB stack budget. The x87 math backend has
extreme-input limitations. This port has not passed the full test262 suite.

## Verification

`make javascript-test` boots the guest and checks language features, imports,
module caching, top-level await, timers, events, onclick cancellation, dynamic
nodes, page-load events, exceptions and execution limits.

`make javascript-network-test` adds a local HTTP fixture and verifies imported
modules and JSON fetch through Astra's native guest network stack.
`make css-test` checks the existing CSS renderer. Build with
`make macos-uefi-image WEB_COMPAT=0` and launch with `Launch Astra.command`.

## Source provenance

Source: https://bellard.org/quickjs/quickjs-2026-06-04.tar.xz

SHA-256: `b376e839b322978313d929fd20663b11ba58b75df5a46c126dd19ea2fa70ad2a`

The upstream MIT license remains in `upstream/quickjs-2026-06-04/LICENSE`.
The only upstream change disables OS-thread-dependent Atomics when `__astra__`
is defined. Astra's headers and adapters live in `src/runtime/javascript/`.

## Optional Mac compatibility engine

`Launch Astra.command` now starts WebKit on the Mac by default. Its cookie and
JavaScript settings are applied by the service. Turn Compatibility engine off to
use the native engine documented above. See [compatibility details](../tools/web-compat/README.md).
