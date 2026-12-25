#!/usr/bin/env python3
"""Real JavaScript/DOM backend for Astra's text-oriented browser.

WebKit executes the page on the Linux host. Astra receives a bounded,
accessibility-like HTML projection and sends button clicks back by node id.
This gives the guest a genuine modern JavaScript engine without pretending
that its tiny in-kernel HTML renderer is Chromium.
"""

import html
import http.server
import json
import threading
import time
import urllib.parse

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("WebKit2", "4.1")
from gi.repository import GLib, Gtk, WebKit2


LISTEN = ("127.0.0.1", 18081)
MAX_HTML = 56 * 1024
LOAD_TIMEOUT = 35

FULL_JS_FIXTURE = """<!doctype html><html><head><title>Real JavaScript Test</title>
<style>body{background:#eef2f8;color:#172033}button{background:#245cff;color:white}</style></head>
<body><h1>WebKit JavaScript engine</h1><p id="result">Waiting for JavaScript</p>
<button id="action">Run external-style JS</button>
<label for="message">Message</label><textarea id="message" placeholder="Type here"></textarea>
<p id="typed">Nothing typed</p>
<script>
const result = document.querySelector('#result');
Promise.resolve('Promises, querySelector and addEventListener work').then(v => result.textContent = v);
document.querySelector('#action').addEventListener('click', async () => {
  const value = await Promise.resolve('Clicked through the real JavaScript engine');
  result.textContent = value;
  document.querySelector('#action').textContent = 'Done';
});
document.querySelector('#message').addEventListener('input', event => {
  document.querySelector('#typed').textContent = `Typed: ${event.target.value}`;
});
</script></body></html>"""

PROJECT_SCRIPT = r"""
(() => {
  document.querySelectorAll('[data-astra-node]').forEach(element =>
    element.removeAttribute('data-astra-node'));
  const esc = value => String(value ?? '')
    .replaceAll('&', '&amp;').replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;').replaceAll('"', '&quot;');
  const hex = value => {
    const match = String(value).match(/rgba?\((\d+),\s*(\d+),\s*(\d+)/i);
    if (!match) return '#20242c';
    return '#' + [match[1], match[2], match[3]]
      .map(v => Math.max(0, Math.min(255, Number(v))).toString(16).padStart(2, '0')).join('');
  };
  const visible = element => {
    const style = getComputedStyle(element);
    const rect = element.getBoundingClientRect();
    return style.display !== 'none' && style.visibility !== 'hidden' &&
      Number(style.opacity || 1) !== 0 && rect.width > 0 && rect.height > 0;
  };
  const candidates = [...document.querySelectorAll(
    'h1,h2,h3,p,li,a,button,input,textarea,select,label,[contenteditable],[role="button"],[role="link"],[role="textbox"],[role="heading"],[role="alert"]'
  )];
  let output = '<!doctype html><html><head><title>' + esc(document.title || location.host) + '</title>' +
    '<style>html,body,button,input,textarea,select{font-family:-apple-system,BlinkMacSystemFont,"SF Pro Text","Helvetica Neue",Arial,sans-serif;}body{font-size:14px;line-height:1.35;}</style></head><body>';
  let emitted = 0;
  for (const element of candidates) {
    if (emitted >= 55 || !visible(element)) continue;
    if (element.closest('[aria-hidden="true"]')) continue;
    const inputType = String(element.getAttribute('type') || 'text').toLowerCase();
    const inputLike = element.matches('textarea') || element.isContentEditable ||
      (element.matches('input') && !['button','submit','reset','checkbox','radio','file','range',
        'color','date','datetime-local','month','time','week','image','hidden'].includes(inputType));
    let text = '';
    if (element.matches('input[type="password"]'))
      text = element.placeholder || element.getAttribute('aria-label') || element.name || 'Password';
    else if (element.matches('input,textarea,select'))
      text = element.value || element.placeholder || element.getAttribute('aria-label') || element.name || 'Input';
    else text = element.innerText || element.textContent || element.getAttribute('aria-label') || '';
    text = text.replace(/\s+/g, ' ').trim();
    if (!text && inputLike) text = 'Text input';
    if (!text) continue;
    if (text.length > 150) text = text.slice(0, 147) + '...';
    const node = String(emitted++);
    element.setAttribute('data-astra-node', node);
    const style = getComputedStyle(element);
    const css = 'color:' + hex(style.color) + ';background-color:' + hex(style.backgroundColor) +
      ';font-weight:' + (Number(style.fontWeight) >= 600 ? 'bold' : 'normal');
    const clickable = element.matches('a,button,input,select,textarea,[role="button"],[role="link"]') ||
      typeof element.onclick === 'function' || getComputedStyle(element).cursor === 'pointer';
    if (clickable || inputLike)
      output += '<button data-astra-id="' + node + '" data-astra-input="' + (inputLike ? '1' : '0') + '" style="' + css + '">' + esc(text) + '</button>';
    else
      output += '<p style="' + css + '">' + esc(text) + '</p>';
  }
  output += '</body></html>';
  return JSON.stringify({title: document.title || location.host, url: location.href, html: output});
})()
"""


class Engine:
    def __init__(self) -> None:
        context = WebKit2.WebContext.get_default()
        context.set_tls_errors_policy(WebKit2.TLSErrorsPolicy.FAIL)
        self.cookie_manager = context.get_cookie_manager()
        self.window = Gtk.OffscreenWindow()
        self.window.set_default_size(1024, 720)
        self.view = WebKit2.WebView.new_with_context(context)
        settings = self.view.get_settings()
        settings.set_enable_javascript(True)
        settings.set_enable_webgl(False)
        settings.set_hardware_acceleration_policy(WebKit2.HardwareAccelerationPolicy.NEVER)
        settings.set_user_agent(
            "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 "
            "(KHTML, like Gecko) Version/18.0 Safari/605.1.15 Astra/1.0"
        )
        self.window.add(self.view)
        self.window.show_all()
        self.operation_lock = threading.Lock()
        self.load_event: threading.Event | None = None
        self.load_error = ""
        self.view.connect("load-changed", self._load_changed)
        self.view.connect("load-failed", self._load_failed)

    def configure(self, javascript: bool, cookies: bool) -> None:
        done = threading.Event()

        def apply() -> None:
            self.view.get_settings().set_enable_javascript(javascript)
            policy = (
                WebKit2.CookieAcceptPolicy.ALWAYS
                if cookies
                else WebKit2.CookieAcceptPolicy.NEVER
            )
            self.cookie_manager.set_accept_policy(policy)
            done.set()

        self._idle(apply)
        if not done.wait(5):
            raise TimeoutError("WebKit settings update timed out")

    def _load_changed(self, _view, event) -> None:
        if event == WebKit2.LoadEvent.FINISHED and self.load_event:
            self.load_event.set()

    def _load_failed(self, _view, _event, _uri, error) -> bool:
        self.load_error = str(error)
        if self.load_event:
            self.load_event.set()
        return False

    def _idle(self, callback) -> None:
        def run() -> bool:
            callback()
            return False

        GLib.idle_add(run)

    def _javascript(self, script: str, timeout: int = 12) -> str:
        done = threading.Event()
        result = {"value": "", "error": ""}

        def finished(webview, async_result, _data) -> None:
            try:
                js_result = webview.run_javascript_finish(async_result)
                result["value"] = js_result.get_js_value().to_string()
            except Exception as error:
                result["error"] = str(error)
            done.set()

        self._idle(lambda: self.view.run_javascript(script, None, finished, None))
        if not done.wait(timeout):
            raise TimeoutError("WebKit JavaScript evaluation timed out")
        if result["error"]:
            raise RuntimeError(result["error"])
        return result["value"]

    def _project(self) -> dict[str, str]:
        raw = self._javascript(PROJECT_SCRIPT)
        result = json.loads(raw)
        projected = result.get("html", "")
        if len(projected.encode("utf-8")) > MAX_HTML:
            projected = projected.encode("utf-8")[:MAX_HTML].decode("utf-8", "ignore") + "</body></html>"
        return {
            "title": str(result.get("title", "Web page")),
            "url": str(result.get("url", self.view.get_uri() or "")),
            "html": projected,
        }

    def open(self, url: str) -> dict[str, str]:
        with self.operation_lock:
            self.load_event = threading.Event()
            self.load_error = ""
            if url == "https://astra.test/real-js":
                self._idle(lambda: self.view.load_html(FULL_JS_FIXTURE, url))
            else:
                self._idle(lambda: self.view.load_uri(url))
            if not self.load_event.wait(LOAD_TIMEOUT):
                raise TimeoutError("WebKit page load timed out")
            if self.load_error:
                raise RuntimeError(self.load_error)
            time.sleep(1.5)
            return self._project()

    def click(self, node: int) -> dict[str, str]:
        with self.operation_lock:
            code = (
                "(() => { const e=document.querySelector('[data-astra-node=\""
                + str(node)
                + "\"]'); if(!e)return false; e.scrollIntoView({block:'center'}); "
                "if(e.focus)e.focus(); e.click(); return true; })()"
            )
            if self._javascript(code).lower() != "true":
                raise LookupError("click target is no longer present")
            time.sleep(1.5)
            return self._project()

    def input_text(self, node: int, text: str) -> dict[str, str]:
        with self.operation_lock:
            encoded = json.dumps(text)
            code = (
                "(() => { const e=document.querySelector('[data-astra-node=\""
                + str(node)
                + "\"]'); if(!e)return false; const value=" + encoded + "; e.focus(); "
                "if(e instanceof HTMLTextAreaElement){const s=Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value').set;s.call(e,value);}"
                "else if(e instanceof HTMLInputElement){const s=Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set;s.call(e,value);}"
                "else if(e.isContentEditable){e.textContent=value;}"
                "else return false;"
                "e.dispatchEvent(new InputEvent('input',{bubbles:true,inputType:'insertText',data:value}));"
                "e.dispatchEvent(new Event('change',{bubbles:true})); return true; })()"
            )
            if self._javascript(code).lower() != "true":
                raise LookupError("input target is no longer present")
            time.sleep(0.4)
            return self._project()


ENGINE: Engine | None = None


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def _reply(self, result: dict[str, str]) -> None:
        body = result["html"].encode("utf-8", "replace")
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("X-Astra-WebKit", "active")
        self.send_header("X-Astra-URL", result["url"][:500])
        if result["url"].lower().startswith("https://"):
            self.send_header("X-Astra-TLS", "validated")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        assert ENGINE is not None
        try:
            if self.path == "/health":
                body = b"Astra WebKit engine ready\n"
                self.send_response(200)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            javascript = self.headers.get("X-Astra-JavaScript", "1") == "1"
            cookies = self.headers.get("X-Astra-Cookies", "1") == "1"
            ENGINE.configure(javascript, cookies)
            if self.path == "/open":
                url = self.headers.get("X-Astra-URL", "").strip()
                parsed = urllib.parse.urlsplit(url)
                if parsed.scheme not in {"http", "https"} or not parsed.hostname:
                    raise ValueError("an absolute HTTP(S) URL is required")
                self._reply(ENGINE.open(url))
                return
            if self.path == "/click":
                node = int(self.headers.get("X-Astra-Node", "-1"))
                if node < 0 or node > 1000:
                    raise ValueError("invalid node id")
                self._reply(ENGINE.click(node))
                return
            if self.path == "/input":
                node = int(self.headers.get("X-Astra-Node", "-1"))
                encoded = self.headers.get("X-Astra-Text-Hex", "")
                if node < 0 or node > 1000 or len(encoded) > 640 or len(encoded) % 2:
                    raise ValueError("invalid text input request")
                text = bytes.fromhex(encoded).decode("utf-8", "replace")
                self._reply(ENGINE.input_text(node, text))
                return
            self.send_error(404, "unknown Astra WebKit endpoint")
        except Exception as error:
            message = ("WebKit engine error: " + str(error) + "\n").encode("utf-8", "replace")
            self.send_response(502)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(message)))
            self.end_headers()
            self.wfile.write(message)

    def log_message(self, format: str, *args: object) -> None:
        print(f"astra-web-engine: {format % args}", flush=True)


def main() -> None:
    global ENGINE
    ENGINE = Engine()
    server = http.server.ThreadingHTTPServer(LISTEN, Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    print(f"astra-web-engine: listening on {LISTEN[0]}:{LISTEN[1]}", flush=True)
    Gtk.main()


if __name__ == "__main__":
    main()
