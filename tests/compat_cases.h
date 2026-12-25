static int compat_contains(const char *text){for(int i=0;i<pg_lines;i++)if(scontainsi(pg_content[i],text))return 1;return 0;}
static int astra_compat_selftest(void){
    int failed=0;
    const char *native_doc="HTTP/1.0 200 OK\r\n\r\n"
        "<html><body>"
        "<h1 id='heading'>Hello &lt;Astra&gt;</h1><p>One&nbsp;two &#x26; three</p>"
        "<form><label>Name</label><input type='text' value='Send' data-astra-input='1'>"
        "<button>Go &amp; continue</button></form></body></html>";
    scpy((char*)http_rx,native_doc,HTTP_BUF);http_rxl=(unsigned int)slen(native_doc);parse_html();
    int ok=compat_contains("Hello <Astra>")&&compat_contains("One two & three")&&compat_contains("Go & continue")&&
        !compat_contains("ignored comment");
    failed+=!ok;serial_puts(ok?"PASS native HTML tokenizer\n":"FAIL native HTML tokenizer\n");
    if(!pci_scan()||!dhcp_configure()){serial_puts("FAIL compatibility network\n");return 1;}
    setting_web_compat=setting_cookies=setting_javascript=1;
    open_browser_url("http://127.0.0.1:18094/set");
    ok=web_remote&&compat_contains("JS enabled");failed+=!ok;serial_puts(ok?"PASS compatibility guest page\n":"FAIL compatibility guest page\n");
    open_browser_url("http://127.0.0.1:18094/state");
    ok=web_remote&&compat_contains("server-cookie=astra_test=present");failed+=!ok;serial_puts(ok?"PASS compatibility guest cookies on\n":"FAIL compatibility guest cookies on\n");
    settings_page=2;mx=560;my=222;system_click();switch_mode(MODE_BROWSER);
    ok=!setting_cookies&&web_remote&&!compat_contains("astra_test=present");failed+=!ok;serial_puts(ok?"PASS compatibility guest cookies off\n":"FAIL compatibility guest cookies off\n");
    mx=560;my=170;system_click();switch_mode(MODE_BROWSER);
    ok=!setting_javascript&&web_remote&&compat_contains("JS disabled");failed+=!ok;serial_puts(ok?"PASS compatibility guest JavaScript off\n":"FAIL compatibility guest JavaScript off\n");
    mx=560;my=274;system_click();
    open_browser_url("http://10.0.2.2:18094/state");
    ok=!setting_web_compat&&!web_remote&&compat_contains("JS disabled");failed+=!ok;serial_puts(ok?"PASS compatibility guest native switch\n":"FAIL compatibility guest native switch\n");
    open_browser_url("http://10.0.2.2:18094/long");
    ok=pg_lines>60&&compat_contains("END OF LONG PAGE");failed+=!ok;serial_puts(ok?"PASS long native HTML wrapping\n":"FAIL long native HTML wrapping\n");
    cur_mode=MODE_BROWSER;pg_scroll=10;astra_usb_report_t mouse_test;mset(&mouse_test,0,sizeof(mouse_test));mouse_test.type=ASTRA_USB_REPORT_MOUSE;mouse_test.length=4;mouse_test.data[3]=1;handle_usb_report(&mouse_test);ok=pg_scroll==7;failed+=!ok;serial_puts(ok?"PASS USB mouse wheel\n":"FAIL USB mouse wheel\n");
    pg_scroll=0;browser_key(0xE0);browser_key(0x51);ok=pg_scroll==20;
    browser_key(0xE0);browser_key(0x4F);ok=ok&&pg_scroll==browser_scroll_max();
    browser_scroll(-3);ok=ok&&pg_scroll==browser_scroll_max()-3;
    browser_key(0xE0);browser_key(0x47);ok=ok&&pg_scroll==0;
    mx=BB_W-5;my=400;browser_click();ok=ok&&pg_scroll>0;mouse_button(0);
    failed+=!ok;serial_puts(ok?"PASS scrolling keys wheel bounds and track\n":"FAIL scrolling controls\n");
    serial_puts(failed?"ASTRA COMPATIBILITY FAILED\n":"ASTRA COMPATIBILITY PASSED\n");return failed;
}
