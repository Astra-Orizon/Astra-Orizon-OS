# Astra website compatibility service

This optional service gives Astra a full WebKit JavaScript and cookie engine.
It is required for interactive sites such as `https://chatgpt.com`; Astra's
native row renderer remains the on-screen interface and fallback.

The service listens only on `127.0.0.1:18081`. QEMU exposes that address to
the guest as `10.0.2.2:18081`. TLS certificate errors fail closed. Astra's
System app controls JavaScript, cookies, and whether the service is used.

On a Debian or Ubuntu host, install the WebKitGTK Python bindings and run:

```sh
sudo apt install python3-gi gir1.2-webkit2-4.1 xvfb
xvfb-run -a python3 tools/web-compat/astra-web-engine.py
```

Then launch Astra with QEMU user networking. Open System and leave JavaScript,
Website cookies, and Compatibility engine enabled. In Browser, type
`chatgpt.com` and press Enter.

Cookies belong to the host WebKit profile. Turning Website cookies off blocks
new cookies for subsequent requests. The current Astra VFS does not store
browser preferences, so the toggles reset after a reboot.

This projection does not reproduce ChatGPT's visual layout. Login challenges,
CAPTCHAs, file uploads, voice, canvas-only controls, and rapid live updates may
still be unavailable through Astra's text-oriented interface.
