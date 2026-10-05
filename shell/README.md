# AstraOS Shell

AstraOS Shell is a browser-first prototype of the desktop layer. It is not a Linux distribution and it does not replace the existing Astra kernel work. It is the HTML/CSS/JavaScript surface that can later sit on top of Linux, Chromium, Electron, Tauri, or Astra's own native browser engine.

Open `index.html` in any modern browser to try it.

## What is included

- Desktop wallpaper, top bar, dock, and launcher.
- Draggable app windows.
- Mock Terminal, Files, Browser, and Settings apps.
- A simple theme switcher.

## Next steps

- Add persistent app state with `localStorage`.
- Add a small native bridge for safe system commands.
- Run fullscreen in Chromium kiosk mode.
- Package the shell into a bootable Linux image after the interface stabilizes.
