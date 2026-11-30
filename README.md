# Astra OS

## What is Astra?

Astra is an experimental operating system I'm building, with its own kernel and a desktop called Orizon. Think of it as a small computer system being built from the ground up, with a terminal, file manager, settings and browser — it isn't a Linux distribution.

## What works right now?

- **Booting:** Astra boots in QEMU, and the build can produce a UEFI disk image.
- **Desktop:** Orizon draws a graphical desktop with compact text, app views, themes and accent colours.
- **Input:** Keyboard and mouse input work on supported hardware and emulator configurations. USB drivers are also included, but hardware support is still limited.
- **Terminal:** Print text, navigate directories, list files, create folders and use Astra's built-in commands. Type `help` to see them.
- **Files and editing:** Terminal and Files share the same filesystem. A folder created with `mkdir` appears in Files, and the built-in Nano-style editor can edit small text files.
- **Settings:** The System app has General, Appearance, Browser, Network and Privacy pages.
- **Networking:** Native DHCP, DNS, TCP, HTTP and HTTPS are implemented. HTTPS includes certificate checking.
- **Browser:** Basic HTML, a subset of CSS, links, buttons and text-based page rendering work.
- **JavaScript:** The official QuickJS engine runs inside Astra. It supports modern language features, including classes, BigInt and async/await, with a small set of browser APIs for text updates and click handlers.
- **Lua:** The embedded Lua core runs scripts inside Astra.

**Files currently live in RAM, so changes disappear when you reboot.** Files are also very small: roughly 511 bytes of text each.

Astra is still a prototype. The browser cannot yet run ChatGPT's interactive website or arbitrary modern web apps. Full GNU Bash and TinyCC ports are unfinished; the existing shell commands are not evidence that the official GNU Bash executable runs here.

## How do I run it?

The current documented route is to build on macOS and boot Astra in QEMU. You need the complete project folder, including `upstream/` and the bundled `tools/gnu-efi/` files.

### 1. Set up the build tools

Install Apple's Command Line Tools if you don't already have them:

```sh
xcode-select --install
```

With [Homebrew](https://docs.brew.sh/Installation) installed, install the dependencies:

```sh
brew install llvm lld rustup binutils mtools qemu python coreutils
export PATH="$(brew --prefix rustup)/bin:$(brew --prefix coreutils)/libexec/gnubin:$PATH"
rustup default stable
rustup target add i686-unknown-linux-gnu
```

The Rust target is used by the current build configuration. It does not make Astra a Linux system or add a Linux runtime. See [Rust's target setup documentation](https://rust-lang.github.io/rustup/cross-compilation.html) if you already use a different Rust toolchain.

### 2. Build and launch

Open a terminal in the Astra project folder and run:

```sh
make macos-check
make run-macos WEB_COMPAT=0
```

This builds Astra and opens it in a QEMU window with 512 MB of guest RAM, a virtual network card and keyboard/mouse input. `WEB_COMPAT=0` uses Astra's native browser; it does not require the optional host WebKit service.

To build the image without launching it:

```sh
make macos-uefi-image WEB_COMPAT=0
```

The result is `build/images/astra-hardware.img`. QEMU is the best place to try it first; a UEFI image does not mean every physical computer is supported.

### 3. Try a few things

Open Terminal and enter:

```sh
help
ls
mkdir photos
nano notes.txt
lua /home/user/hello.lua
```

Open Files to find `photos`, try the appearance controls in System, or open a simple website in Browser.

For development checks, `make javascript-test`, `make css-test` and `make lua-host-test` exercise the JavaScript, browser styling and Lua integrations. The JavaScript and CSS suites include tests inside the actual Astra guest.

## What's next?

- Finish and integrate JavaScript module loading, DOM events, timers and browser networking APIs.
- Replace the browser's simple row-based rendering with a fuller document tree and layout system, including better forms, images and CSS support.
- Add the session, storage and streaming support needed by modern web apps, then test sites such as ChatGPT end to end.
- Add larger files and persistent storage so documents survive a reboot.
- Build Astra's own libc and process support to run the official GNU Bash source properly.
- Improve hardware compatibility and keep testing real guest behaviour as features are added.

More detail: [JavaScript status](docs/javascript.md), [browser support](docs/native-browser.md), [HTTPS support](docs/https-security.md), and [language runtimes](docs/language-runtimes.md).

## Licence

Original Astra OS code is available under the [PolyForm Internal Use License
1.0.0](LICENSE). Individuals and companies may use and modify it for their own
internal purposes, but may not distribute, resell, sublicense, repackage, host
or supply original or modified copies to third parties. Those activities
require a separate written licence personally signed by Henry Macleod.

See [NOTICE](NOTICE) for authorship and third-party component details. Vendored
components retain their respective licences.
