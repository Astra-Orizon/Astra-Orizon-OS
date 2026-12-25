import AppKit
import WebKit
import Network

// A private, session-only profile; never uses the user's Safari profile.
@available(macOS 14.0, *)
final class Engine: NSObject, WKNavigationDelegate {
    let root: URL
    let cookiesStore = WKWebsiteDataStore.nonPersistent()
    let blockedStore = WKWebsiteDataStore.nonPersistent()
    var view: WKWebView!
    var window: NSWindow!
    var cookieMode = true
    var javascriptMode = true
    var complete: ((Int, String, String?) -> Void)?
    var generation = 0
    var listener: NWListener!
    init(root: URL) {
        self.root = root
        super.init()
        makeView()
        let params = NWParameters.tcp
        params.requiredLocalEndpoint = .hostPort(host: "127.0.0.1", port: NWEndpoint.Port(rawValue: UInt16(CommandLine.arguments.count > 2 ? CommandLine.arguments[2] : "18081")!)!)
        do { listener = try NWListener(using: params) }
        catch { fatalError("Cannot start Astra browser service: \(error)") }
        listener.stateUpdateHandler = { state in
            if case .failed(let error) = state { fputs("Service failed: \(error)\n", stderr); exit(1) }
        }
        listener.newConnectionHandler = { [weak self] connection in
            connection.start(queue: .main)
            self?.receive(connection, Data())
        }
        listener.start(queue: .main)
    }
    func makeView() {
        view?.stopLoading()
        let config = WKWebViewConfiguration()
        config.websiteDataStore = cookieMode ? cookiesStore : blockedStore
        config.defaultWebpagePreferences.allowsContentJavaScript = javascriptMode
        view = WKWebView(frame: NSRect(x: 0, y: 0, width: 1024, height: 720), configuration: config)
        view.navigationDelegate = self
        if window == nil {
            window = NSWindow(contentRect: view.frame, styleMask: [.borderless], backing: .buffered, defer: false)
            window.isReleasedWhenClosed = false
        }
        window.contentView = view
    }
    func receive(_ connection: NWConnection, _ previous: Data) {
        connection.receive(minimumIncompleteLength: 1, maximumLength: 8192) { [weak self] data, _, done, error in
            guard let self = self else { return }
            var bytes = previous; if let data = data { bytes.append(data) }
            if bytes.count > 8192 { self.reply(connection, 400, "Request too large", nil); return }
            if let raw = String(data: bytes, encoding: .utf8), raw.contains("\r\n\r\n") {
                self.handle(connection, raw); return
            }
            if done || error != nil { connection.cancel(); return }
            self.receive(connection, bytes)
        }
    }
    func reply(_ connection: NWConnection, _ code: Int, _ body: String, _ url: String?) {
        let bytes = Data(body.utf8)
        var headers = "HTTP/1.0 \(code) \(code == 200 ? "OK" : "Error")\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: \(bytes.count)\r\nConnection: close\r\n"
        if let url = url {
            let safe = url.replacingOccurrences(of: "\r", with: "").replacingOccurrences(of: "\n", with: "")
            headers += "X-Astra-WebKit: active\r\nX-Astra-URL: \(safe)\r\n"
            if safe.hasPrefix("https://") { headers += "X-Astra-TLS: validated\r\n" }
        }
        var response = Data((headers + "\r\n").utf8); response.append(bytes)
        connection.send(content: response, completion: .contentProcessed { _ in connection.cancel() })
    }
    func finish(_ code: Int, _ text: String, _ url: String? = nil) {
        guard let callback = complete else { return }
        complete = nil; callback(code, text, url)
    }
    func handle(_ connection: NWConnection, _ raw: String) {
        let lines = raw.components(separatedBy: "\r\n")
        let first = lines[0].split(separator: " ")
        guard first.count == 3, first[0] == "GET" else { reply(connection, 400, "GET required", nil); return }
        let path = String(first[1]); var headers = [String: String]()
        for line in lines.dropFirst() {
            if let colon = line.firstIndex(of: ":") {
                headers[String(line[..<colon]).lowercased()] = String(line[line.index(after: colon)...]).trimmingCharacters(in: .whitespaces)
            }
        }
        if path == "/health" { reply(connection, 200, "Astra Mac WebKit engine ready", nil); return }
        guard ["/open", "/click", "/input", "/refresh", "/show"].contains(path) else { reply(connection, 404, "Unknown endpoint", nil); return }
        // Browser pages may not use this local control API via fetch/navigation.
        guard headers["origin"] == nil, headers["sec-fetch-site"] == nil else { reply(connection, 403, "Guest control only", nil); return }
        guard complete == nil else { reply(connection, 503, "Browser is busy", nil); return }
        complete = { [weak self] code, text, url in self?.reply(connection, code, text, url) }
        generation += 1; let token = generation
        DispatchQueue.main.asyncAfter(deadline: .now() + 30) { [weak self] in
            guard let self = self, self.generation == token, self.complete != nil else { return }
            self.view.stopLoading(); self.finish(504, "Page load timed out")
        }
        let cookies = headers["x-astra-cookies"] != "0"
        let js = headers["x-astra-javascript"] != "0"
        if path == "/open" {
            guard let value = headers["x-astra-url"], let url = URL(string: value), ["http", "https"].contains(url.scheme ?? ""), url.host != nil else { finish(400, "An HTTP(S) URL is required"); return }
            cookieMode = cookies; javascriptMode = js; makeView()
            view.configuration.websiteDataStore.httpCookieStore.setCookiePolicy(cookies ? .allow : .disallow) { [weak self] in
                guard let self = self, self.generation == token, self.complete != nil else { return }
                self.view.load(URLRequest(url: url))
            }
        } else {
            if path == "/show" {
                window.styleMask = [.titled, .closable, .miniaturizable, .resizable]
                window.title = "Astra — Full Page"
                window.setContentSize(NSSize(width: 1100, height: 800))
                window.center(); window.makeKeyAndOrderFront(nil); NSApp.activate(ignoringOtherApps: true)
                projectSoon(token); return
            }
            if path == "/refresh" { projectSoon(token); return }
            guard cookies == cookieMode, js == javascriptMode else { finish(409, "Reload the page after changing settings"); return }
            guard let node = Int(headers["x-astra-node"] ?? ""), (0...1000).contains(node) else { finish(400, "Invalid node"); return }
            let selector = "document.querySelector('[data-astra-node=\"\(node)\"]')"
            var script = "(()=>{const e=\(selector);if(!e)throw Error('Missing control');e.focus();e.click();return true})()"
            if path == "/input" {
                let hex = headers["x-astra-text-hex"] ?? ""
                guard hex.count <= 640, hex.count % 2 == 0 else { finish(400, "Invalid input"); return }
                var data = Data(); var i = hex.startIndex
                while i < hex.endIndex { let end = hex.index(i, offsetBy: 2); guard let byte = UInt8(hex[i..<end], radix: 16) else { finish(400, "Invalid input"); return }; data.append(byte); i = end }
                let value = String(data: data, encoding: .utf8) ?? ""
                let encoded = String(data: try! JSONSerialization.data(withJSONObject: [value]), encoding: .utf8)!
                script = "(()=>{const e=\(selector),v=\(encoded)[0];if(!e)throw Error('Missing control');e.focus();if(e instanceof HTMLInputElement||e instanceof HTMLTextAreaElement){Object.getOwnPropertyDescriptor(e instanceof HTMLInputElement?HTMLInputElement.prototype:HTMLTextAreaElement.prototype,'value').set.call(e,v)}else if(e.isContentEditable)e.textContent=v;else throw Error('Not editable');e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}));return true})()"
            }
            view.evaluateJavaScript(script) { [weak self] _, error in
                guard let self = self, self.generation == token else { return }
                if let error = error { self.finish(502, error.localizedDescription) } else { self.projectSoon(token) }
            }
        }
    }
    func projectSoon(_ token: Int) {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { [weak self] in
            guard let self = self, self.generation == token, self.complete != nil else { return }
            if self.view.isLoading { self.projectSoon(token); return }
            do {
                let script = try String(contentsOf: self.root.appendingPathComponent("projection.js"), encoding: .utf8)
                self.view.evaluateJavaScript(script) { value, error in
                    guard self.generation == token, self.complete != nil else { return }
                    guard error == nil, let value = value as? String, let data = value.data(using: .utf8), let result = try? JSONSerialization.jsonObject(with: data) as? [String: String], let html = result["html"], html.utf8.count < 60 * 1024 else { self.finish(502, error?.localizedDescription ?? "Page projection failed"); return }
                    self.finish(200, html, result["url"])
                }
            } catch { self.finish(500, error.localizedDescription) }
        }
    }
    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) { projectSoon(generation) }
    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { finish(502, error.localizedDescription) }
    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) { finish(502, error.localizedDescription) }
    func webView(_ webView: WKWebView, decidePolicyFor navigationAction: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        let scheme = navigationAction.request.url?.scheme ?? ""
        decisionHandler(["http", "https", "about"].contains(scheme) ? .allow : .cancel)
    }
}
if #available(macOS 14.0, *) {
    let app = NSApplication.shared
    app.setActivationPolicy(.accessory)
    let root = URL(fileURLWithPath: CommandLine.arguments[1], isDirectory: true)
    let engine = Engine(root: root)
    withExtendedLifetime(engine) { app.run() }
} else { fputs("Astra compatibility requires macOS 14 or later.\n", stderr); exit(1) }
