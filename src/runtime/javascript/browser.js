/* Astra's browser API layer, executed by the official QuickJS engine. */
(() => {
  class Event {
    constructor(type, options = {}) {
      this.type = String(type); this.bubbles = !!options.bubbles;
      this.cancelable = !!options.cancelable; this.defaultPrevented = false;
      this.target = null; this.currentTarget = null; this.eventPhase = 0;
      this._stop = false; this._immediate = false; this._dispatching = false;
    }
    preventDefault() { if (this.cancelable && !this._passive) this.defaultPrevented = true; }
    stopPropagation() { this._stop = true; }
    stopImmediatePropagation() { this._stop = this._immediate = true; }
  }
  class CustomEvent extends Event {
    constructor(type, options = {}) { super(type, options); this.detail = options.detail ?? null; }
  }
  class EventTarget {
    constructor() { this._listeners = new Map(); }
    addEventListener(type, callback, options = {}) {
      if (callback == null) return;
      type = String(type);
      if (typeof options === 'boolean') options = { capture: options };
      if (options.signal?.aborted) return;
      const list = this._listeners.get(type) ?? [];
      if (!list.some(x => x.callback === callback && x.capture === !!options.capture)) {
        const entry = { callback, capture: !!options.capture, once: !!options.once, passive: !!options.passive };
        list.push(entry); this._listeners.set(type, list);
        options.signal?.addEventListener('abort', () => this.removeEventListener(type, callback, options), { once: true });
      }
    }
    removeEventListener(type, callback, options = {}) {
      const capture = typeof options === 'boolean' ? options : !!options.capture;
      const list = this._listeners.get(String(type));
      if (list) this._listeners.set(String(type), list.filter(x => x.callback !== callback || x.capture !== capture));
    }
    dispatchEvent(event) {
      if (!(event instanceof Event) || event._dispatching) throw new TypeError('Invalid event');
      event._dispatching = true; event._stop = event._immediate = false; event.target = this;
      const path = []; for (let p = this.parentNode; p; p = p.parentNode) path.push(p);
      const invoke = (target, capture, phase) => {
        event.currentTarget = target; event.eventPhase = phase;
        for (const entry of [...(target._listeners?.get(event.type) ?? [])]) {
          if (event._immediate) break;
          if (entry.capture !== capture || !target._listeners.get(event.type)?.includes(entry)) continue;
          if (entry.once) target.removeEventListener(event.type, entry.callback, entry.capture);
          event._passive = entry.passive;
          try {
            if (typeof entry.callback === 'function') entry.callback.call(target, event);
            else entry.callback.handleEvent(event);
          } catch (error) { console.error(error); }
          event._passive = false;
        }
        if (!capture && !event._immediate && typeof target['on' + event.type] === 'function') {
          try { if (target['on' + event.type].call(target, event) === false) event.preventDefault(); }
          catch (error) { console.error(error); }
        }
      };
      try {
        for (const p of [...path].reverse()) { if (event._stop) break; invoke(p, true, 1); }
        if (!event._stop) { invoke(this, true, 2); if (!event._immediate) invoke(this, false, 2); }
        if (event.bubbles) for (const p of path) { if (event._stop) break; invoke(p, false, 3); }
      } finally { event.currentTarget = null; event.eventPhase = 0; event._dispatching = false; }
      return !event.defaultPrevented;
    }
  }
  class AbortSignal extends EventTarget {
    constructor() { super(); this.aborted = false; this.reason = undefined; }
    throwIfAborted() { if (this.aborted) throw this.reason; }
  }
  class AbortController {
    constructor() { this.signal = new AbortSignal(); }
    abort(reason = new Error('Aborted')) { if (!this.signal.aborted) { this.signal.aborted = true; this.signal.reason = reason; this.signal.dispatchEvent(new Event('abort')); } }
  }
  Object.assign(globalThis, { Event, CustomEvent, EventTarget, AbortController, AbortSignal });
  const globalEvents = new EventTarget();
  for (const name of ['addEventListener', 'removeEventListener', 'dispatchEvent']) globalThis[name] = globalEvents[name].bind(globalEvents);
  const documentEvents = new EventTarget();
  for (const name of ['addEventListener', 'removeEventListener', 'dispatchEvent']) document[name] = documentEvents[name].bind(documentEvents);
  document.readyState = 'loading';
  const oldElement = __astraElement;
  globalThis.__astraElement = row => {
    const element = oldElement(row);
    if (element && !element._listeners) {
      element._listeners = new Map();
      for (const name of ['addEventListener', 'removeEventListener', 'dispatchEvent']) element[name] = EventTarget.prototype[name];
      element.parentNode = documentEvents;
    }
    return element;
  };
  globalThis.__astraDispatch = (row, type) => row < 0 ? document.dispatchEvent(new Event(type)) : __astraElement(row)?.dispatchEvent(new Event(type, { bubbles: true, cancelable: true }));
  globalThis.__astraLoaded = () => { document.readyState = 'interactive'; document.dispatchEvent(new Event('DOMContentLoaded', { bubbles: true })); document.readyState = 'complete'; dispatchEvent(new Event('load')); };

  /* New nodes have a real parent/child tree. Existing parsed HTML still uses
     Astra's row model and is attached lazily when queried by ID. */
  class Node extends EventTarget {
    constructor(type, name, row = -1) { super(); this.nodeType = type; this.nodeName = name; this._row = row; this.parentNode = null; this.childNodes = []; this.ownerDocument = document; }
    get firstChild() { return this.childNodes[0] ?? null; }
    get lastChild() { return this.childNodes.at(-1) ?? null; }
    get nextSibling() { return this.parentNode?.childNodes[this.parentNode.childNodes.indexOf(this) + 1] ?? null; }
    get previousSibling() { return this.parentNode?.childNodes[this.parentNode.childNodes.indexOf(this) - 1] ?? null; }
    get isConnected() { return this === document.body || !!this.parentNode?.isConnected; }
    contains(other) { for (let p = other; p; p = p.parentNode) if (p === this) return true; return false; }
    _sync() { if (this._row >= 0) __astraNode(2, this._row, this.isConnected ? '1' : '0'); for (const c of this.childNodes) c._sync(); }
    appendChild(node) { return this.insertBefore(node, null); }
    insertBefore(node, before) {
      if (!(node instanceof Node) || node.contains(this)) throw new TypeError('Invalid node hierarchy');
      if (before !== null && !this.childNodes.includes(before)) throw new Error('NotFoundError');
      if (node === before) return node;
      if (node.nodeType === 11) { for (const child of [...node.childNodes]) this.insertBefore(child, before); return node; }
      if (node.parentNode) node.parentNode.removeChild(node);
      const index = before === null ? this.childNodes.length : this.childNodes.indexOf(before);
      this.childNodes.splice(index, 0, node); node.parentNode = this; node._sync(); return node;
    }
    removeChild(node) { const index = this.childNodes.indexOf(node); if (index < 0) throw new Error('NotFoundError'); this.childNodes.splice(index, 1); node.parentNode = null; node._sync(); return node; }
    replaceChild(node, old) { if (node === old) return old; this.insertBefore(node, old); this.removeChild(old); return old; }
    remove() { this.parentNode?.removeChild(this); }
    append(...nodes) { for (const node of nodes) this.appendChild(node instanceof Node ? node : document.createTextNode(String(node))); }
    get textContent() { return (this._row >= 0 ? __astraText(this._row) : '') + this.childNodes.map(c => c.textContent).join(''); }
    set textContent(value) { for (const c of [...this.childNodes]) this.removeChild(c); if (this._row >= 0) __astraText(this._row, String(value ?? '')); else if (value != null && String(value)) this.append(String(value)); }
  }
  class Element extends Node {
    constructor(tag, row) { super(1, String(tag).toUpperCase(), row); this.tagName = this.nodeName; this._attributes = new Map(); this.style = new Proxy({}, { set: (o,k,v) => { __astraStyle(this._row,k,String(v)); o[k]=String(v); return true; } }); this.classList = { contains: n => this.className.split(/\s+/).includes(String(n)), add: (...ns) => { const a = new Set(this.className.split(/\s+/).filter(Boolean)); ns.forEach(n => a.add(String(n))); this.className = [...a].join(' '); }, remove: (...ns) => { const drop = new Set(ns.map(String)); this.className = this.className.split(/\s+/).filter(n => n && !drop.has(n)).join(' '); }, toggle: (n, force) => { const yes = force === undefined ? !this.classList.contains(n) : !!force; if (yes) this.classList.add(n); else this.classList.remove(n); return yes; }, toString: () => this.className }; this.dataset = new Proxy({}, { get: (_, k) => this.getAttribute('data-' + String(k).replace(/[A-Z]/g, m => '-' + m.toLowerCase())), set: (_, k, v) => { this.setAttribute('data-' + String(k).replace(/[A-Z]/g, m => '-' + m.toLowerCase()), v); return true; } }); }
    setAttribute(name, value) { name=String(name).toLowerCase();value=String(value);if(name==='id')__astraNode(1,this._row,value);this._attributes.set(name,value); }
    getAttribute(name) { return this._attributes.get(String(name).toLowerCase()) ?? null; }
    hasAttribute(name) { return this._attributes.has(String(name).toLowerCase()); }
    removeAttribute(name) { name=String(name).toLowerCase();if(name==='id')__astraNode(1,this._row,'');this._attributes.delete(name); }
    get id() { return this.getAttribute('id') ?? ''; } set id(value) { this.setAttribute('id',value); }
    get className() { return this.getAttribute('class') ?? ''; } set className(value) { this.setAttribute('class',value); }
    get innerText() { return this.textContent; } set innerText(value) { this.textContent=value; }
    click() { this.dispatchEvent(new Event('click', { bubbles: true, cancelable: true })); }
    focus() { document.activeElement = this; this.dispatchEvent(new Event('focus')); }
    blur() { if (document.activeElement === this) document.activeElement = document.body; this.dispatchEvent(new Event('blur')); }
    getBoundingClientRect() { return { x: 0, y: 0, top: 0, left: 0, right: 0, bottom: 16, width: 160, height: 16, toJSON() { return this; } }; }
    get children() { return this.childNodes.filter(n => n.nodeType===1); }
    get innerHTML() { throw new Error('HTML serialization is not implemented'); }
    set innerHTML(value) { if(value==='')this.textContent='';else throw new Error('HTML fragment parsing is not implemented'); }
  }
  class Text extends Node { constructor(value,row){super(3,'#text',row);this.textContent=value;} get data(){return this.textContent;} set data(value){this.textContent=value;} }
  Object.assign(globalThis,{Node,Element,HTMLElement:Element,Text});
  document.body=new Element('body',-1);document.body.parentNode=documentEvents;document.body._sync=()=>{for(const c of document.body.childNodes)c._sync();};
  document.activeElement = document.body;
  document.createElement=tag=>new Element(tag,__astraNode(0,-1,String(tag)));
  document.createTextNode=value=>new Text(String(value),__astraNode(0,-1,'#text'));
  document.createDocumentFragment=()=>new Node(11,'#document-fragment');
  const nodes=new Map();
  globalThis.__astraElement=row=>{
    if(row<0)return null;
    if(!nodes.has(row)){const e=new Element('div',row);nodes.set(row,e);e.parentNode=document.body;document.body.childNodes.push(e);}
    return nodes.get(row);
  };
  const createElement=document.createElement;
  document.createElement=tag=>{const e=createElement(tag);nodes.set(e._row,e);return e;};
  document.getElementById=id=>{const e=__astraElement(__astraFind(String(id)));return e?.isConnected?e:null;};
  document.head = new Element('head', -1);
  document.createEvent = type => { const e = new Event(String(type)); e.initEvent = (name, bubbles, cancelable) => { e.type = String(name); e.bubbles = !!bubbles; e.cancelable = !!cancelable; }; return e; };
  const nativeCookieStore = new Map();
  Object.defineProperty(document, 'cookie', {
    configurable: true,
    get() { return [...nativeCookieStore].map(([k,v]) => `${k}=${v}`).join('; '); },
    set(value) {
      const first = String(value).split(';', 1)[0];
      const p = first.indexOf('='); if (p <= 0) return;
      nativeCookieStore.set(first.slice(0, p).trim(), first.slice(p + 1).trim());
    }
  });
  const selectorElement = selector => {
    selector = String(selector).trim();
    if (selector.startsWith('#')) return document.getElementById(selector.slice(1));
    if (selector.startsWith('.')) {
      for (let i = 0; i < 512; i++) { const e = __astraElement(i); if (e?.className?.split(/\s+/).includes(selector.slice(1))) return e; }
      return null;
    }
    for (let i = 0; i < 512; i++) { const e = __astraElement(i); if (e?.tagName?.toLowerCase() === selector.toLowerCase()) return e; }
    return null;
  };
  document.querySelector = selectorElement;
  document.querySelectorAll = selector => { const e = selectorElement(selector); return e ? [e] : []; };
  document.getElementsByTagName = tag => { const e = selectorElement(tag); return e ? [e] : []; };
  document.getElementsByClassName = name => { const e = selectorElement('.' + String(name).split(/\s+/)[0]); return e ? [e] : []; };
  const makeStorage = () => {
    const values = new Map();
    return { get length() { return values.size; }, key: i => [...values.keys()][Number(i)] ?? null,
      getItem: key => values.has(String(key)) ? values.get(String(key)) : null,
      setItem: (key, value) => values.set(String(key), String(value)),
      removeItem: key => values.delete(String(key)), clear: () => values.clear() };
  };
  globalThis.localStorage = makeStorage();
  globalThis.sessionStorage = makeStorage();
  globalThis.navigator = { userAgent: 'Astra/1.0 (AstraOS; native browser)', platform: 'AstraOS',
    language: 'en-GB', languages: ['en-GB', 'en'], cookieEnabled: true, onLine: true,
    hardwareConcurrency: 1, maxTouchPoints: 0, sendBeacon: () => false };
  globalThis.URL = class URL {
    constructor(value, base) { this.href = new globalThis.String(value); if (base && !/^[a-z]+:/i.test(this.href)) this.href = new globalThis.String(String(base).replace(/[^/]*$/, '') + this.href); }
    toString() { return String(this.href); }
    get origin() { const m = String(this.href).match(/^[a-z]+:\/\/[^/]+/i); return m ? m[0] : 'null'; }
    get protocol() { const m = String(this.href).match(/^[a-z]+:/i); return m ? m[0] : ''; }
  };
  globalThis.matchMedia = query => ({ matches: false, media: String(query), onchange: null,
    addListener() {}, removeListener() {}, addEventListener() {}, removeEventListener() {}, dispatchEvent() { return false; } });
  let animationId = 1; const animationCallbacks = new Map();
  globalThis.requestAnimationFrame = callback => { const id = animationId++; animationCallbacks.set(id, callback); setTimeout(() => { if (animationCallbacks.delete(id)) callback(performance.now()); }, 16); return id; };
  globalThis.cancelAnimationFrame = id => animationCallbacks.delete(Number(id));
  globalThis.crypto = { getRandomValues(array) { if (!array || typeof array.length !== 'number') throw new TypeError('Typed array required'); for (let i = 0; i < array.length; i++) array[i] = (Math.random() * 256) | 0; return array; } };
  globalThis.TextEncoder = class TextEncoder { encode(value) { const s = unescape(encodeURIComponent(String(value))); const out = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i); return out; } };
  globalThis.TextDecoder = class TextDecoder { decode(value) { let s = ''; for (const byte of value || []) s += String.fromCharCode(byte); try { return decodeURIComponent(escape(s)); } catch (_) { return s; } } };
  globalThis.btoa = value => { const s = String(value), chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'; let out = ''; for (let i = 0; i < s.length; i += 3) { const a = s.charCodeAt(i), b = s.charCodeAt(i + 1), c = s.charCodeAt(i + 2); out += chars[a >> 2] + chars[((a & 3) << 4) | (b >> 4)] + (Number.isNaN(b) ? '=' : chars[((b & 15) << 2) | (c >> 6)]) + (Number.isNaN(c) ? '=' : chars[c & 63]); } return out; };
  globalThis.atob = value => { const chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'; const s = String(value).replace(/=+$/, ''); let out = ''; for (let i = 0; i < s.length; i += 4) { const a = chars.indexOf(s[i]), b = chars.indexOf(s[i + 1]), c = chars.indexOf(s[i + 2]), d = chars.indexOf(s[i + 3]); out += String.fromCharCode((a << 2) | (b >> 4)); if (c >= 0) out += String.fromCharCode(((b & 15) << 4) | (c >> 2)); if (d >= 0) out += String.fromCharCode(((c & 3) << 6) | d); } return out; };
  class WebSocket extends EventTarget {
    constructor(url) { super(); this.url = String(url); this.readyState = WebSocket.CONNECTING; this.protocol = ''; this.extensions = ''; this.binaryType = 'blob'; this.bufferedAmount = 0; this._outbox = []; setTimeout(() => { this.readyState = WebSocket.OPEN; this.dispatchEvent(new Event('open')); }, 0); }
    send(value) { if (this.readyState !== WebSocket.OPEN) throw new Error('WebSocket is not open'); const message = String(value); this._outbox.push(message); this.bufferedAmount += message.length; }
    close() { this.readyState = WebSocket.CLOSED; this.dispatchEvent(new Event('close')); }
  }
  WebSocket.CONNECTING = 0; WebSocket.OPEN = 1; WebSocket.CLOSING = 2; WebSocket.CLOSED = 3; globalThis.WebSocket = WebSocket;
  const nativeLocation = globalThis.location || {};
  Object.defineProperties(nativeLocation, {
    pathname: { get: () => { try { return new URL(nativeLocation.href || '').href.replace(/^\w+:\/\/[^/]+/, '').split(/[?#]/)[0] || '/'; } catch (_) { return '/'; } } },
    search: { get: () => { const h = String(nativeLocation.href || ''); const p = h.indexOf('?'); return p < 0 ? '' : h.slice(p).split('#')[0]; } },
    hash: { get: () => { const h = String(nativeLocation.href || ''); const p = h.indexOf('#'); return p < 0 ? '' : h.slice(p); } },
    reload: { value: () => nativeLocation.assign(String(nativeLocation.href || '')) }
  });
  globalThis.history = { length: 1, state: null, pushState(state, _, url) { this.state = state; if (url != null) nativeLocation.assign(String(url)); this.length++; }, replaceState(state, _, url) { this.state = state; if (url != null) nativeLocation.assign(String(url)); }, back() {}, forward() {}, go() {} };
  document.visibilityState = 'visible'; document.hidden = false;

  const timers = new Map(); let nextTimer = 1;
  const schedule = (callback, delay, repeat, args) => {
    if (typeof callback !== 'function') throw new TypeError('Timer callback must be a function');
    if (timers.size >= 128) throw new RangeError('Too many timers');
    delay = Number(delay); if (!Number.isFinite(delay) || delay < 0) delay = 0;
    delay = Math.min(2147483647, Math.trunc(delay));
    const id = nextTimer++; timers.set(id, { callback, delay, repeat, args, due: __astraNow() + delay }); return id;
  };
  globalThis.setTimeout = (f, delay = 0, ...args) => schedule(f, delay, false, args);
  globalThis.setInterval = (f, delay = 0, ...args) => schedule(f, delay, true, args);
  globalThis.clearTimeout = globalThis.clearInterval = id => timers.delete(Number(id));
  globalThis.queueMicrotask = f => { if (typeof f !== 'function') throw new TypeError('Callback required'); Promise.resolve().then(f).catch(console.error); };
  globalThis.performance = { now: __astraNow };
  globalThis.__astraTick = () => {
    const now = __astraNow(); let executed = 0;
    for (const [id, t] of [...timers]) {
      if (executed >= 32) break;
      if (!timers.has(id) || t.due > now) continue;
      if (t.repeat) t.due = now + Math.max(1, t.delay); else timers.delete(id);
      executed++; try { t.callback(...t.args); } catch (error) { console.error(error); }
    }
    return executed;
  };

  globalThis.fetch = async (url, options = {}) => {
    options.signal?.throwIfAborted();
    if (options.method && String(options.method).toUpperCase() !== 'GET') throw new TypeError('Only GET is implemented');
    if (options.body != null || options.headers != null || options.credentials === 'include') throw new TypeError('Request body, custom headers and credentials are not implemented');
    const result = __astraRequest(String(url)); let consumed = false;
    return {
      status: result.status, ok: result.status >= 200 && result.status < 300, url: result.url,
      get bodyUsed() { return consumed; },
      async text() { if (consumed) throw new TypeError('Body already consumed'); consumed = true; return result.text; },
      async json() { return JSON.parse(await this.text()); }
    };
  };
})();
