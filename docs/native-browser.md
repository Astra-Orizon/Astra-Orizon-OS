# Astra native browser: first CSS upgrade

Updated 2026-09-05. This is Astra-owned freestanding C code, not a WebKit,
Blink or Linux-library port. Production rendering runs in the guest.

## Implemented and tested

- Type, universal, class and ID selectors; compound selectors such as
  `p.notice.active#message`; comma-separated selector groups.
- Multiple whitespace-separated classes. HTML tag matching ignores ASCII
  case; class and ID values are case-sensitive in this supported mode.
- Per-property author specificity, source order, inline declarations and
  `!important`. A selector group uses the specificity of its matching members.
- `color`, solid-colour `background` / `background-color`,
  `font-weight: normal|400|bold|700`, and the hidden/visible part of
  `display: none|block|inline|inline-block`.
- Three-/six-digit hex; comma-form integer RGB and integer-percentage RGB;
  the 16 basic CSS colour names, plus grey and orange, using standard values.
- Transparent backgrounds, explicit black foreground/background, and author
  rules that clear previously selected bold/hidden values.
- CSS comment handling, bounded rule storage, and recovery after oversized
  selectors/declarations. Unsupported selector groups are rejected as a whole.

These behaviours follow the relevant subsets of
[Selectors](https://www.w3.org/TR/selectors-3/),
[the CSS cascade](https://www.w3.org/TR/CSS22/cascade.html), and
[CSS colours](https://www.w3.org/TR/css-color-3/).
This is not a standards-conformance claim.

## Verification

`make css-test` runs 41 shared CSS regression cases plus 20,000 deterministic
malformed-input trials under address/undefined-behaviour sanitizers on the
build machine. Then it boots the actual i386 Astra kernel and runs the same
41 cases plus four HTML-to-row integration checks (45 guest checks total).
The guest has no disks, network or host bridge. The test-only build exits
before framebuffer/driver initialization; it tests parser output, not pixels.

On 2026-09-05 all of those checks passed, as did the Lua host regression test
and the production kernel build. Compiler warnings remain in older kernel code.

## Limits still present

- No descendant/child/sibling selectors, attribute selectors, pseudo-classes,
  escaped/non-ASCII identifiers, CSS variables, media queries or cascade layers.
- No complete inheritance or nested HTML tree. The current parser emits rows.
- Display values above only control row visibility, not CSS layout. No box
  model, flexbox, grid, proper inline layout, or removal of hidden-row gaps.
- No complete colour syntax, images, font loading or browser-grade Unicode.
- CSS is collected from embedded style blocks; external stylesheets and the
  ordinary local HTML edit/save/reload workflow are not implemented.
- The script recognizer has been replaced by native QuickJS; see
  [JavaScript status and limits](javascript.md). The DOM remains a small subset.
- The RAM filesystem still limits each file to 511 content bytes.
- At most 64 CSS rules, 191-byte selector lists and 767-byte declarations in
  the CSS core. Existing HTML attribute/tag buffers impose additional limits.
- No claim that arbitrary modern sites or the school assessment now pass.

Next substantive work should address the local-file workflow and nested
document/layout model, with offline guest tests, not just a curated demo.
