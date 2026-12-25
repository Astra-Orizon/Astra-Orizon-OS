# Astra browser compatibility

On macOS 14 or later, double-click `Launch Astra.command` or run `make run-macos`.
The launcher builds and starts the Mac WebKit service and a compatibility-enabled
Astra image. System > Browser contains working JavaScript, Website cookies and
Compatibility engine controls. Changes apply when returning to Browser.

The WebKit engine runs on the Mac; Astra displays its text-and-controls projection.
Turning compatibility off returns to the native browser. The cookie setting applies
to compatibility pages only. JavaScript can be disabled independently in either mode.

The service listens on loopback port 18081. It has its own in-memory cookie profile,
separate from Safari. Cookies persist across pages while the service runs, and are
lost when it exits. Turning cookies off uses a separate profile with WebKit's cookie
policy set to disallow; turning them on restores the enabled session. Astra browser
preferences reset on reboot. Only one Astra browser session is supported per service.

HTTPS is enabled in both modes. The Mac engine uses WebKit's normal certificate
validation; native Astra uses BearSSL TLS 1.2 with its bundled trust anchors.
Neither mode bypasses invalid certificates. Modern TLS is used rather than obsolete SSL.
The local guest-to-service connection is loopback HTTP; remote HTTPS is established
by WebKit on the Mac.

Full page JavaScript, cookies, buttons and text inputs work, but the projection is
not a complete browser UI. CAPTCHA, uploads, voice, canvas-only controls and live
updates may need features that are not exposed yet. This does not guarantee every
website or ChatGPT sign-in works.

Use `make run-macos-native` for the standalone native browser without the Mac service.
The existing `astra-web-engine.py` is the separate Linux/WebKitGTK implementation.

Verification: `make compatibility-selftest-kernel WEB_COMPAT=1`, then
`python3 tests/test_mac_web_engine.py --guest --tls`. The test exercises both cookie
states, JavaScript on/off, clicks/input, trusted and untrusted HTTPS, and guest
settings transitions. `make network-test` verifies native TLS/DNS including expired,
untrusted, and wrong-host certificate rejection.

## Page rendering and scrolling

Astra's text view now wraps long paragraphs and keeps up to 512 rows. Compatibility
projection includes headings, lists, tables, code blocks, image descriptions,
editable fields and controls labelled for accessibility. The full HTML/CSS engine
is Mac WebKit; the guest's native renderer remains a limited implementation.

Scroll with the QEMU mouse wheel, supported USB mouse wheels, arrow keys,
Page Up/Down, Home/End, or drag/click the scrollbar. F5 updates the compatibility
view without reloading the website. F6 opens the same WebKit page in a full Mac
window, with its original layout and native scrolling. This shares the compatibility
session and is not a separate in-kernel browser. Escape text editing before using
these keys, or press Enter to apply the typed text first.

ChatGPT's signed-out page was loaded and its composer and controls were visible.
Signed-in chats, voice, uploads and all ChatGPT workflows have not been verified.
