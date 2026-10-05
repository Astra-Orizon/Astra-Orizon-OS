(() => {
  document.querySelectorAll('[data-astra-node]').forEach(e => e.removeAttribute('data-astra-node'));
  const esc = value => String(value ?? '').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
  const selector = 'h1,h2,h3,h4,h5,h6,p,pre,li,tr,a,button,input,textarea,select,label,img[alt],[contenteditable="true"],[role="button"],[role="link"],[role="textbox"],[role="heading"],[role="alert"],div';
  const visible = e => { const s=getComputedStyle(e),r=e.getBoundingClientRect();return s.display!=='none'&&s.visibility!=='hidden'&&Number(s.opacity)!==0&&r.width>0&&r.height>0&&!e.closest('[aria-hidden="true"],[hidden]'); };
  // Keep readable text while fitting Astra's current bitmap font.
  const normalize = t => t.replace(/[\u2018\u2019]/g,"'").replace(/[\u201c\u201d]/g,'"').replace(/[\u2013\u2014]/g,'-').replace(/\u2026/g,'...').replace(/\u00a0/g,' ');
  const wrap = text => {
    const rows=[];
    for(let line of normalize(text).split('\n')) {
      line=line.replace(/[\t ]+/g,' ').trim();
      while(line.length>90){let cut=line.lastIndexOf(' ',90);if(cut<30)cut=90;rows.push(line.slice(0,cut));line=line.slice(cut).trimStart();}
      if(line)rows.push(line);
    }
    return rows;
  };
  let output='<!doctype html><html><head><title>'+esc(document.title||location.host)+'</title><style>html,body,button,input,textarea,select{font-family:-apple-system,BlinkMacSystemFont,"SF Pro Text","Helvetica Neue",Arial,sans-serif;}body{font-size:14px;line-height:1.35;}</style></head><body>',rows=0,node=0;
  for(const e of document.querySelectorAll(selector)) {
    if(rows>=480)break;
    if(!visible(e)||e.closest('pre')&&e.tagName!=='PRE')continue;
    const input=e.matches('textarea,[contenteditable="true"],[role="textbox"]')||e.matches('input:not([type="hidden"]):not([type="button"]):not([type="submit"]):not([type="file"])');
    const clickable=input||e.matches('a,button,select,input,[role="button"],[role="link"]');
    if(!clickable&&e.closest('button,a,[role="button"],[contenteditable="true"]'))continue;
    if(e.tagName==='DIV'&&(e.querySelector(selector)||![...e.childNodes].some(n=>n.nodeType===3&&n.textContent.trim())))continue;
    if(e.matches('li,tr')&&e.querySelector('p,pre,li'))continue;
    let text=e.matches('input[type="password"]')?(e.placeholder||e.getAttribute('aria-label')||'Password'):
      input||e.matches('select')?(e.value||e.innerText||e.placeholder||e.getAttribute('aria-label')||'Type a message'):
      e.tagName==='IMG'?'[Image: '+e.alt+']':e.innerText||e.textContent||e.getAttribute('aria-label')||e.getAttribute('title')||'';
    if(!text.trim())continue;
    const id=node++;e.setAttribute('data-astra-node',String(id));
    const bold=/^H[1-6]$/.test(e.tagName)||Number(getComputedStyle(e).fontWeight)>=600;
    const lines=wrap(text);
    for(const line of lines) {
      if(rows>=480)break;
      output+=clickable?'<button data-astra-id="'+id+'" data-astra-input="'+(input?'1':'0')+'">'+esc(line)+'</button>':
        '<p'+(bold?' style="font-weight:bold"':'')+'>'+esc(line)+'</p>';
      rows++;
    }
  }
  if(rows>=480)output+='<p>Page continues. Press F6 for the full page view.</p>';
  return JSON.stringify({title:document.title||location.host,url:location.href,html:output+'</body></html>'});
})()
