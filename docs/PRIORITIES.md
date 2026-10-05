# Astra implementation priorities

Updated 2026-09-05 from Henry's request for the headteacher's HTML assessment.

## 1. Improve Astra\'s own native browser

HTML/CSS rendering and the HTML editing workflow take priority over adding
Bash, TinyCC, CPython, Node.js, Rust, Go, or OpenJDK. Work on shared OS services
should serve the browser's concrete requirements first.

Henry has chosen to improve Astra's own renderer first. WebKit/WPE/Blink
remain research options, not active port commitments. No browser engine or
supporting Linux libraries have been added.

The present kernel renderer is a limited implementation, not Blink, Gecko,
WebKit, or a completed modern browser. Improving a demonstration page alone
does not satisfy this priority.

## Acceptance criteria

- Open ordinary local HTML files from Astra's file manager and URL bar.
- Edit a file inside Astra, save it, and reload the actual changed document.
- Load relative stylesheets, images, fonts, scripts, and linked HTML pages
  from the guest filesystem. A 512-byte per-file limit is insufficient.
- Render nested HTML, headings, lists, tables, forms, Unicode, images, and
  CSS layouts, including flexbox and grid, against a reference browser.
- Eventually run real DOM events and JavaScript inside the guest. The present
  literal-statement recognizer is not a complete JavaScript engine.
- Permit the assessor to change content, layout, and links during the test.
- Boot and run the local assessment with QEMU networking disabled, with no
  Mac/Linux helper, remote renderer, or required post-boot download.
- Record actual guest test results and remaining failures. If upstream code
  is adopted, record its revision and licence. Host builds alone are not a pass.

## Current gaps

The existing browser uses text rows and a small CSS/JavaScript subset in
`src/kernel/kernel.c`, with CSS in `src/browser/astra_css.h`. The RAM filesystem allows 512 bytes per file. The native ELF32
example calls only output and memory-information callbacks. Astra lacks the
process, memory-management, C/C++ runtime, filesystem, scheduling, and graphics
services needed for a current Chromium port. Each service must be implemented
and exercised by guest programs before it can be described as available.

The first native CSS upgrade is documented in `docs/native-browser.md`.
It improves the author cascade, not layout or the local-file workflow.

The existing Chromium notes provide background, not completed milestones.
No deadline for a modern browser port has been established.

## 2. Official language runtimes

Keep the requirement for GNU Bash 5.3.15, TinyCC, CPython, Node.js, Rust, Go,
and OpenJDK from upstream source. Lua's embedded core already runs in Astra.
Shared browser work may help the other ports; it does not automatically
complete any of them.

## School assessment scope

Astra is an experimental operating system with its own kernel; it is not a
Linux distribution. An Astra browser test evaluates Astra. School decisions
about Linux browser compatibility should also consider an approved test of
the actual proposed Linux distribution and browser.

References:
- HTML standard: https://html.spec.whatwg.org/multipage/
- Blink and its platform requirements: https://www.chromium.org/blink/
- Chromium build requirements: https://chromium.googlesource.com/chromium/src/+/main/docs/linux/build_instructions.md
