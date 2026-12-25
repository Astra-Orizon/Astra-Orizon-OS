const apps = {
  terminal: {
    title: "Terminal",
    width: 620,
    height: 390,
    render: renderTerminal
  },
  files: {
    title: "Files",
    width: 680,
    height: 430,
    render: renderFiles
  },
  browser: {
    title: "Browser",
    width: 760,
    height: 470,
    render: renderBrowser
  },
  settings: {
    title: "Settings",
    width: 520,
    height: 390,
    render: renderSettings
  }
};

const workspace = document.querySelector("#workspace");
const launcher = document.querySelector("#launcher");
const launcherToggle = document.querySelector("#launcherToggle");
const clock = document.querySelector("#clock");
let topZ = 10;
let windowCount = 0;
let themeIndex = 0;

const themes = [
  { accent: "#58d6b2", strong: "#f2cc5c", name: "Aurora" },
  { accent: "#7bb7ff", strong: "#ffcf7b", name: "Orbit" },
  { accent: "#ff8ba7", strong: "#8bd3dd", name: "Dawn" }
];

launcherToggle.addEventListener("click", () => {
  const open = launcher.hasAttribute("hidden");
  launcher.toggleAttribute("hidden", !open);
  launcherToggle.setAttribute("aria-expanded", String(open));
});

document.addEventListener("click", event => {
  const openButton = event.target.closest("[data-open-app]");
  if (openButton) {
    openApp(openButton.dataset.openApp);
    launcher.hidden = true;
    launcherToggle.setAttribute("aria-expanded", "false");
    return;
  }

  if (!launcher.contains(event.target) && !launcherToggle.contains(event.target)) {
    launcher.hidden = true;
    launcherToggle.setAttribute("aria-expanded", "false");
  }
});

function updateClock() {
  clock.textContent = new Intl.DateTimeFormat([], {
    hour: "2-digit",
    minute: "2-digit"
  }).format(new Date());
}

setInterval(updateClock, 1000);
updateClock();

function openApp(id) {
  const app = apps[id];
  if (!app) return;

  const windowEl = document.createElement("section");
  const offset = windowCount * 24;
  windowCount = (windowCount + 1) % 8;
  windowEl.className = "window";
  windowEl.style.width = `${Math.min(app.width, workspace.clientWidth)}px`;
  windowEl.style.height = `${Math.min(app.height, workspace.clientHeight)}px`;
  windowEl.style.left = `${Math.max(0, 26 + offset)}px`;
  windowEl.style.top = `${Math.max(0, 20 + offset)}px`;
  windowEl.style.zIndex = String(++topZ);
  windowEl.innerHTML = `
    <div class="titlebar">
      <strong>${app.title}</strong>
      <div class="window-actions">
        <button class="window-action maximize" title="Maximize" aria-label="Maximize">
          <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M8 4h12v12M20 4 4 20"/></svg>
        </button>
        <button class="window-action close" title="Close" aria-label="Close">
          <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M18 6 6 18M6 6l12 12"/></svg>
        </button>
      </div>
    </div>
    <div class="content"></div>
  `;

  workspace.appendChild(windowEl);
  windowEl.querySelector(".content").appendChild(app.render());
  makeWindowInteractive(windowEl);
  focusWindow(windowEl);
}

function makeWindowInteractive(windowEl) {
  const titlebar = windowEl.querySelector(".titlebar");
  const close = windowEl.querySelector(".close");
  const maximize = windowEl.querySelector(".maximize");
  let drag = null;

  windowEl.addEventListener("pointerdown", () => focusWindow(windowEl));

  titlebar.addEventListener("pointerdown", event => {
    if (event.target.closest("button") || windowEl.classList.contains("maximized")) return;
    drag = {
      pointerId: event.pointerId,
      startX: event.clientX,
      startY: event.clientY,
      left: windowEl.offsetLeft,
      top: windowEl.offsetTop
    };
    titlebar.setPointerCapture(event.pointerId);
  });

  titlebar.addEventListener("pointermove", event => {
    if (!drag || drag.pointerId !== event.pointerId) return;
    const nextLeft = drag.left + event.clientX - drag.startX;
    const nextTop = drag.top + event.clientY - drag.startY;
    windowEl.style.left = `${clamp(nextLeft, 0, workspace.clientWidth - 80)}px`;
    windowEl.style.top = `${clamp(nextTop, 0, workspace.clientHeight - 48)}px`;
  });

  titlebar.addEventListener("pointerup", () => {
    drag = null;
  });

  close.addEventListener("click", () => windowEl.remove());
  maximize.addEventListener("click", () => {
    windowEl.classList.toggle("maximized");
    focusWindow(windowEl);
  });
}

function focusWindow(windowEl) {
  windowEl.style.zIndex = String(++topZ);
}

function clamp(value, min, max) {
  return Math.min(Math.max(value, min), max);
}

function renderTerminal() {
  const root = document.createElement("div");
  root.className = "terminal";
  root.innerHTML = `
    <div class="terminal-output" aria-live="polite">AstraOS Shell 0.1
Type "help" to see commands.

</div>
    <form class="terminal-form">
      <span>user@astra:~$</span>
      <input aria-label="Terminal input" autocomplete="off" spellcheck="false">
    </form>
  `;

  const output = root.querySelector(".terminal-output");
  const form = root.querySelector("form");
  const input = root.querySelector("input");
  const commands = {
    help: "Commands: help, apps, ls, cat readme.txt, clear, date, about",
    apps: "terminal  files  browser  settings",
    ls: "Desktop  Documents  readme.txt  system.log",
    "cat readme.txt": "AstraOS Shell is the HTML desktop layer. Linux or the Astra kernel can sit underneath later.",
    about: "A prototype desktop coded in HTML, CSS, and JavaScript.",
    date: () => new Date().toString()
  };

  form.addEventListener("submit", event => {
    event.preventDefault();
    const value = input.value.trim();
    if (!value) return;
    input.value = "";

    if (value === "clear") {
      output.textContent = "";
      return;
    }

    const result = commands[value];
    const text = typeof result === "function" ? result() : result || `Command not found: ${value}`;
    output.textContent += `user@astra:~$ ${value}\n${text}\n\n`;
    output.scrollTop = output.scrollHeight;
  });

  setTimeout(() => input.focus(), 50);
  return root;
}

function renderFiles() {
  const root = document.createElement("div");
  root.className = "files";
  root.innerHTML = `
    <nav class="sidebar" aria-label="Folders">
      <button class="active">Home</button>
      <button>Desktop</button>
      <button>Documents</button>
      <button>System</button>
    </nav>
    <div class="file-grid">
      ${fileCard("Folder", "Desktop")}
      ${fileCard("Folder", "Documents")}
      ${fileCard("File", "readme.txt")}
      ${fileCard("File", "system.log")}
      ${fileCard("App", "Terminal.app")}
      ${fileCard("App", "Browser.app")}
    </div>
  `;
  return root;
}

function fileCard(type, name) {
  const folderPath = '<path d="M3 6.5A2.5 2.5 0 0 1 5.5 4H10l2 2h6.5A2.5 2.5 0 0 1 21 8.5v8A2.5 2.5 0 0 1 18.5 19h-13A2.5 2.5 0 0 1 3 16.5z"/>';
  const filePath = '<path d="M7 3h7l4 4v14H7z"/><path d="M14 3v5h5"/>';
  return `
    <button class="file-card" title="${type}: ${name}">
      <svg viewBox="0 0 24 24" aria-hidden="true">${type === "Folder" ? folderPath : filePath}</svg>
      <span>${name}</span>
    </button>
  `;
}

function renderSettings() {
  const root = document.createElement("div");
  root.className = "settings";
  root.innerHTML = `
    <h2>Settings</h2>
    <div class="setting-row">
      <div>
        <strong>Accent</strong>
        <p id="themeName">Aurora</p>
      </div>
      <button id="themeButton">Change</button>
    </div>
    <div class="setting-row">
      <div>
        <strong>Shell mode</strong>
        <p>Static HTML prototype</p>
      </div>
      <button disabled>Local</button>
    </div>
    <div class="setting-row">
      <div>
        <strong>System bridge</strong>
        <p>Ready for a future Linux, Tauri, Electron, or native backend.</p>
      </div>
      <button disabled>Mocked</button>
    </div>
  `;

  root.querySelector("#themeButton").addEventListener("click", () => {
    themeIndex = (themeIndex + 1) % themes.length;
    const theme = themes[themeIndex];
    document.documentElement.style.setProperty("--accent", theme.accent);
    document.documentElement.style.setProperty("--accent-strong", theme.strong);
    root.querySelector("#themeName").textContent = theme.name;
  });

  return root;
}

function renderBrowser() {
  const root = document.createElement("div");
  root.className = "browser";
  root.innerHTML = `
    <form class="browser-bar">
      <input value="astra://home" aria-label="Address">
      <button>Go</button>
    </form>
    <div class="browser-frame">
      <div class="browser-home">
        <h2>Astra Browser</h2>
        <p>This mock browser is part of the shell. Later it can point at Chromium, WebKit, or Astra's native browser engine.</p>
        <div class="browser-card-row">
          <article class="browser-card">
            <strong>Local docs</strong>
            <span>Open help pages, guides, and system notes.</span>
          </article>
          <article class="browser-card">
            <strong>Web apps</strong>
            <span>Run HTML apps as first-class desktop windows.</span>
          </article>
          <article class="browser-card">
            <strong>System pages</strong>
            <span>Use astra:// routes for settings and tools.</span>
          </article>
        </div>
      </div>
    </div>
  `;

  root.querySelector("form").addEventListener("submit", event => {
    event.preventDefault();
    const input = root.querySelector("input");
    const frame = root.querySelector(".browser-frame");
    frame.innerHTML = `
      <div class="browser-home">
        <h2>${escapeHtml(input.value)}</h2>
        <p>Networking is not wired up in this prototype yet. This is where Chromium or the Astra native browser would render the page.</p>
      </div>
    `;
  });

  return root;
}

function escapeHtml(value) {
  return value.replace(/[&<>"']/g, character => ({
    "&": "&amp;",
    "<": "&lt;",
    ">": "&gt;",
    '"': "&quot;",
    "'": "&#039;"
  }[character]));
}

openApp("terminal");
openApp("files");
