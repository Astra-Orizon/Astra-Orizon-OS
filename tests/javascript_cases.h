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
    astra_js_host h={js_message,web_find_id,js_text,web_set_text,js_style,js_navigate};int failed=0;
    pg_lines=1;scpy(pg_id[0],"result",32);scpy(pg_content[0],"before",94);
    if(astra_js_reset(&h)){serial_puts("FAIL JS init\n");return 1;}
    for(int i=0;cases[i];i++){int ok=astra_js_eval(cases[i],-1)==0;serial_puts(ok?"PASS JS ":"FAIL JS ");serial_putn((unsigned int)i);serial_putc('\n');if(!ok){serial_puts(astra_js_error());serial_putc('\n');failed++;}}
    if(!seq(pg_content[0],"answer 42"))failed++;
    if(astra_js_eval("this.textContent='clicked';this.style.display='none'",0)||!seq(pg_content[0],"clicked")||!pg_hidden[0])failed++;
    if(astra_js_eval("while(true){}",-1)==0){serial_puts("FAIL JS timeout\n");failed++;}else serial_puts("PASS JS timeout\n");
    if(astra_js_eval("throw Error('expected')",-1)==0)failed++;
    astra_js_destroy();
    for(int i=0;i<10;i++){if(astra_js_reset(&h)||astra_js_eval("let garbage=Array.from({length:1000},(_,i)=>({i}));",-1))failed++;astra_js_destroy();}
    const char*html="HTTP/1.1 200 OK\r\n\r\n<html><p id='result'>before</p><script>let value=40;</script><script>document.getElementById('result').textContent=String(value+2);</script><script type='application/json'>{\"unused\":true}</script></html>";
    mcpy(http_rx,html,(unsigned int)slen(html));http_rxl=(unsigned int)slen(html);parse_html();web_run_scripts();
    int row=web_find_id("result");if(row<0||!seq(pg_content[row],"42")){serial_puts("FAIL JS HTML scripts\n");failed++;}else serial_puts("PASS JS HTML scripts\n");
    setting_javascript=0;web_execute_js("document.getElementById('result').textContent='disabled failed'",-1);setting_javascript=1;
    if(row<0||!seq(pg_content[row],"42")){serial_puts("FAIL JS disabled setting\n");failed++;}else serial_puts("PASS JS disabled setting\n");
    astra_js_destroy();js_ready=0;
    serial_puts(failed?"ASTRA JS SELFTEST FAILED\n":"ASTRA JS SELFTEST PASSED\n");return failed;
}
