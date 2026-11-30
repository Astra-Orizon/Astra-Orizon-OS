static const char*js_test_resource(const char*url,int*status){
    *status=200;
    if(seq(url,"https://example.test/pkg/value.js"))return "globalThis.moduleRuns=(globalThis.moduleRuns||0)+1;export const value=42;";
    if(seq(url,"https://example.test/pkg/nested/reexport.js"))return "export {value} from '../value.js';";
    if(seq(url,"https://example.test/data"))return "{\"answer\":42}";
    *status=404;return 0;
}
static int astra_js_selftest(void){
    const char*cases[]={
      "const a=[1,2,3].map(x=>x*2);if(a.join(',')!=='2,4,6')throw Error('arrow');",
      "class Counter{#n=0;next(){return ++this.#n}};if(new Counter().next()!==1)throw Error('class');",
      "{const {a=3,...rest}={b:4};if(a+rest.b!==7)throw Error('destructure');}",
      "if((12345678901234567890n+1n).toString()!=='12345678901234567891')throw Error('BigInt');",
      "if(new Map([['a',3]]).get('a')!==3||new Set([1,1]).size!==1)throw Error('collections');",
      "if(!/héllo/u.test('héllo')||'é'.normalize('NFD').length!==2)throw Error('unicode');",
      "if(JSON.parse(JSON.stringify({x:[1,2]})).x[1]!==2)throw Error('JSON');",
      "const b=new Uint8Array([1,2,255]);if(b[2]!==255)throw Error('typed array');",
      "if(new Proxy({a:2},{get:(o,k)=>o[k]*3}).a!==6)throw Error('proxy');",
      "function* gen(){yield 7;}if(gen().next().value!==7)throw Error('generator');",
      "globalThis.asyncResult=0;(async()=>{asyncResult=await Promise.resolve(42)})();",
      "if(asyncResult!==42)throw Error('async/await');",
      "if(Math.sqrt(9)!==3||Math.floor(-1.2)!==-2||Math.abs(Math.log(Math.E)-1)>1e-12)throw Error('Math');",
      "document.getElementById('result').textContent=`answer ${[20,22].reduce((a,b)=>a+b,0)}`;",
      0};
    astra_js_host h={js_message,web_find_id,js_text,web_set_text,js_style,js_navigate,js_resolve,js_test_resource,"https://example.test/pkg/index.html",js_element};int failed=0;
    pg_lines=1;scpy(pg_id[0],"result",32);scpy(pg_content[0],"before",94);
    if(astra_js_reset(&h)){serial_puts("FAIL JS init\n");return 1;}
    for(int i=0;cases[i];i++){int ok=astra_js_eval(cases[i],-1)==0;serial_puts(ok?"PASS JS ":"FAIL JS ");serial_putn((unsigned int)i);serial_putc('\n');if(!ok){serial_puts(astra_js_error());serial_putc('\n');failed++;}}
    if(!seq(pg_content[0],"answer 42"))failed++;
    if(astra_js_eval("this.textContent='clicked';this.style.display='none'",0)||!seq(pg_content[0],"clicked")||!pg_hidden[0])failed++;
    if(astra_js_eval("while(true){}",-1)==0){serial_puts("FAIL JS timeout\n");failed++;}else serial_puts("PASS JS timeout\n");
    if(astra_js_eval("throw Error('expected')",-1)==0)failed++;
    const char*api_cases[]={
      "{const t=new EventTarget();let n=0;const f=()=>n++;t.addEventListener('x',f);t.addEventListener('x',f);t.dispatchEvent(new Event('x'));t.removeEventListener('x',f);t.dispatchEvent(new Event('x'));if(n!==1)throw Error('listeners');}",
      "{const t=new EventTarget();let n=0;t.addEventListener('x',()=>n++,{once:true});t.dispatchEvent(new Event('x'));t.dispatchEvent(new Event('x'));if(n!==1)throw Error('once');}",
      "{const t=new EventTarget();t.addEventListener('x',e=>e.preventDefault());if(t.dispatchEvent(new Event('x',{cancelable:true})))throw Error('cancel');}",
      "{const t=new EventTarget(),a=new AbortController();let n=0;t.addEventListener('x',()=>n++,{signal:a.signal});a.abort();t.dispatchEvent(new Event('x'));if(n)throw Error('abort');}",
      "{let order=[];const child=new EventTarget(),parent=new EventTarget();child.parentNode=parent;parent.addEventListener('x',()=>order.push('capture'),true);parent.addEventListener('x',()=>order.push('bubble'));child.addEventListener('x',()=>order.push('target'));child.dispatchEvent(new Event('x',{bubbles:true}));if(order.join()!= 'capture,target,bubble')throw Error('propagation');}",
      "globalThis.timerResult=0;clearTimeout(setTimeout(()=>timerResult=999,0));setTimeout((n)=>timerResult=n,20,42);",
      "globalThis.fetched=0;fetch('/data').then(r=>r.json()).then(x=>fetched=x.answer);",
      "if(fetched!==42)throw Error('fetch JSON');",
      "{const box=document.createElement('div'),text=document.createTextNode('hello');box.id='dynamic';box.appendChild(text);document.body.appendChild(box);if(document.getElementById('dynamic')!==box||box.textContent!=='hello'||text.parentNode!==box)throw Error('DOM insertion');box.removeChild(text);if(text.isConnected||box.textContent!=='')throw Error('DOM removal');box.remove();if(document.getElementById('dynamic')!==null)throw Error('detached DOM');}",
      0};
    for(int i=0;api_cases[i];i++){int ok=astra_js_eval(api_cases[i],-1)==0;serial_puts(ok?"PASS API ":"FAIL JS API ");serial_putn(i);serial_putc('\n');if(!ok){serial_puts(astra_js_error());failed++;}}
    if(astra_js_eval("globalThis.propertyClicks=0;document.getElementById('result').onclick=function(e){propertyClicks++;if(this!==e.target)throw Error('target');return false;};",-1)||astra_js_dispatch(0,"click")!=1||astra_js_eval("if(propertyClicks!==1)throw Error('onclick');document.getElementById('result').onclick=null;",-1)){serial_puts("FAIL JS onclick property\n");failed++;}else serial_puts("PASS API onclick property and cancellation\n");
    if(astra_js_tick(19)||astra_js_eval("if(timerResult!==0)throw Error('early timer')",-1)||astra_js_tick(20)||astra_js_eval("if(timerResult!==42)throw Error('late timer')",-1)){serial_puts("FAIL JS timers\n");failed++;}else serial_puts("PASS API timers\n");
    if(astra_js_module("import {value} from './nested/reexport.js';import {value as again} from './value.js';if(value!==42||again!==42||moduleRuns!==1)throw Error('imports');globalThis.moduleResult=await Promise.resolve(value);", "https://example.test/pkg/main.js")||astra_js_eval("if(moduleResult!==42)throw Error('top level await')",-1)){serial_puts("FAIL JS modules ");serial_puts(astra_js_error());serial_putc('\n');failed++;}else serial_puts("PASS API modules and top-level await\n");
    if(astra_js_module("globalThis.dynamic=(await import('./value.js')).value;", "https://example.test/pkg/dynamic.js")||astra_js_eval("if(dynamic!==42||moduleRuns!==1)throw Error('dynamic import')",-1)){serial_puts("FAIL JS dynamic import\n");failed++;}else serial_puts("PASS API dynamic import and cache\n");
    if(astra_js_module("import './missing.js';", "https://example.test/pkg/fail.js")==0){serial_puts("FAIL JS missing import accepted\n");failed++;}
    astra_js_destroy();
    for(int i=0;i<10;i++){if(astra_js_reset(&h)||astra_js_eval("let garbage=Array.from({length:1000},(_,i)=>({i}));",-1))failed++;astra_js_destroy();}
    const char*html="HTTP/1.1 200 OK\r\n\r\n<html><p id='result'>before</p><script>let value=40;</script><script>document.getElementById('result').textContent=String(value+2);</script><script type='application/json'>{\"unused\":true}</script></html>";
    mcpy(http_rx,html,(unsigned int)slen(html));http_rxl=(unsigned int)slen(html);parse_html();web_run_scripts();
    int row=web_find_id("result");if(row<0||!seq(pg_content[row],"42")){serial_puts("FAIL JS HTML scripts\n");failed++;}else serial_puts("PASS JS HTML scripts\n");
    setting_javascript=0;web_execute_js("document.getElementById('result').textContent='disabled failed'",-1);setting_javascript=1;
    if(row<0||!seq(pg_content[row],"42")){serial_puts("FAIL JS disabled setting\n");failed++;}else serial_puts("PASS JS disabled setting\n");
    const char*module_html="HTTP/1.1 200 OK\r\n\r\n<p id='result'>before</p><script type='module'>globalThis.pageModule=20;</script><script type='module'>pageModule+=22;document.addEventListener('DOMContentLoaded',()=>{document.getElementById('result').textContent=String(pageModule);});</script>";
    scpy(burl,"https://example.test/pkg/index.html",URL_MAX);
    mcpy(http_rx,module_html,(unsigned int)slen(module_html));http_rxl=(unsigned int)slen(module_html);parse_html();web_run_scripts();
    row=web_find_id("result");
    if(row<0||!seq(pg_content[row],"42")||astra_js_eval("if(document.readyState!=='complete')throw Error('ready state');",-1)){serial_puts("FAIL JS HTML modules and ready event\n");failed++;}else serial_puts("PASS API HTML modules and ready event\n");
    if(astra_js_eval("localStorage.setItem('astra','ok');if(localStorage.getItem('astra')!=='ok')throw Error('storage');if(!navigator.cookieEnabled)throw Error('navigator');if(new URL('/x','https://astra.test/a').origin!=='https://astra.test')throw Error('url');",-1)){serial_puts("FAIL browser storage and URL APIs\n");failed++;}else serial_puts("PASS browser storage and URL APIs\n");
    settings_page=2;browser_setting_row=0;mx=560;my=170;
    system_click();
    int settings_ok=!setting_javascript&&!js_ready&&browser_settings_pending&&astra_js_eval("1",-1)<0;
    scpy(burl,"about:blank",URL_MAX);switch_mode(MODE_BROWSER);
    settings_ok=settings_ok&&!browser_settings_pending&&!js_ready;
    system_key(0x39);
    settings_ok=settings_ok&&setting_javascript&&browser_settings_pending;
    switch_mode(MODE_BROWSER);
    settings_ok=settings_ok&&!browser_settings_pending;
#if !ASTRA_HOST_BRIDGES
    /* Native mode exposes its own cookie toggle; compatibility-only controls
     * are intentionally absent from this JavaScript self-test. */
    settings_page=2;browser_setting_row=1;mx=560;my=222;system_click();
    setting_cookies=1;browser_settings_pending=0;
#endif
    if(!settings_ok){serial_puts("FAIL JS browser settings application\n");failed++;}else serial_puts("PASS API settings mouse keyboard reload and unavailable controls\n");
    settings_page=0;browser_setting_row=0;
    astra_js_destroy();js_ready=0;
#ifdef ASTRA_JS_NETWORK_TEST
    if(!pci_scan()||!dhcp_configure()){serial_puts("FAIL JS network setup\n");failed++;}
    else{
        scpy(burl,"http://10.0.2.2:18093/index.html",URL_MAX);
        astra_js_host network_host={js_message,web_find_id,js_text,web_set_text,js_style,js_navigate,js_resolve,js_resource,burl,js_element};
        int status=0;const char*source=js_resource("http://10.0.2.2:18093/main.js",&status);
        char source_copy[512];if(source)scpy(source_copy,source,sizeof(source_copy));
        if(!source||status!=200||astra_js_reset(&network_host)||astra_js_module(source_copy,"http://10.0.2.2:18093/main.js")||astra_js_eval("if(networkAnswer!==42)throw Error('network imports/fetch')",-1)){serial_puts("FAIL JS native network ");serial_puts(astra_js_error());serial_putc('\n');failed++;}else serial_puts("PASS API native HTTP imports and fetch\n");
        astra_js_destroy();js_ready=0;
    }
#endif
    serial_puts(failed?"ASTRA JS SELFTEST FAILED\n":"ASTRA JS SELFTEST PASSED\n");return failed;
}
