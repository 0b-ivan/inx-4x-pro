const { chromium } = require('playwright');
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
(async () => {
  const browser = await chromium.launch({executablePath:process.env.PLAYWRIGHT_CHROMIUM_EXECUTABLE_PATH,headless:true, args:['--no-sandbox']});
  try {
    const page = await browser.newPage({viewport:{width:390,height:844}});
    const errors=[]; page.on('pageerror', e=>errors.push(e.message));
    const posts=[];
    let reading={newestFirst:true,showRead:false};
    let schedule={enabled:false,time:'06:30'};
    let sync={state:'idle',active:false,feedsTotal:1,feedsDone:0,feedsFailed:0,articlesTotal:2,articlesSaved:0,articlesFailed:0};
    const feed={index:0,name:'Nextcloud <news>',url:'https://cloud.example/feed',username:'ivan',hasPassword:true};
    await page.route('http://reader.test/**', async route=>{
      const req=route.request(), url=new URL(req.url());
      if (url.pathname === '/app.css') return route.fulfill({contentType:'text/css',body:fs.readFileSync(path.join(__dirname,'../../src/network/html/app.css'),'utf8')});
      if (url.pathname === '/settings') return route.fulfill({contentType:'text/html',body:fs.readFileSync(path.join(__dirname,'../../src/network/html/SettingsPage.html'),'utf8')});
      if (url.pathname === '/api/rss/sync' && req.method() === 'GET')
        return route.fulfill({json:sync});
      if (url.pathname === '/api/rss/reading') {
        if (req.method() === 'POST') reading=req.postDataJSON();
        return route.fulfill({json:reading});
      }
      if (url.pathname === '/api/rss/schedule') {
        if (req.method() === 'POST') schedule=req.postDataJSON();
        return route.fulfill({json:schedule});
      }
      if (url.pathname === '/api/rss/sync/cancel') {
        sync={...sync,state:'cancelled',active:false};
        return route.fulfill({json:sync});
      }
      if (url.pathname === '/api/rss/sync' && req.method() === 'POST') {
        sync={...sync,state:'articles',active:true,articlesSaved:1};
        return route.fulfill({status:202,json:sync});
      }
      if (req.method()==='POST') {
        posts.push({url:url.pathname,data:req.postDataJSON()});
        return route.fulfill({status:url.pathname.endsWith('/test')?422:200,body:url.pathname.endsWith('/test')?'HTTP 401: login rejected':'OK'});
      }
      return route.fulfill({contentType:'application/json',body:JSON.stringify(url.pathname==='/api/rss'?[feed]:[])});
    });
    await page.goto('http://reader.test/settings');
    await page.locator('#rss-name-0').waitFor();
    assert.equal(await page.locator('#rss-name-0').inputValue(),feed.name);
    assert.equal(await page.locator('#rss-pass-0').inputValue(),'');
    await page.locator('#rss-0 .btn-save-server').click();
    await page.waitForFunction(()=>document.getElementById('message').textContent==='RSS-Feed gespeichert.');
    assert.equal(Object.hasOwn(posts.at(-1).data,'password'),false);
    await page.locator('#rss-pass-0').fill(' app-secret ');
    await page.locator('#rss-0 .btn-save-server').click();
    await page.waitForFunction(()=>document.getElementById('rss-pass-0').value==='');
    assert.equal(posts.at(-1).data.password,' app-secret ');
    await page.locator('#rss-clear-0').check();
    await page.locator('#rss-0 .btn-save-server').click();
    await page.waitForFunction(()=>!document.getElementById('rss-clear-0').checked);
    assert.equal(posts.at(-1).data.password,'');
    await page.getByRole('button',{name:'+ Feed hinzufügen',exact:true}).click();
    await page.locator('#rss-url-new').fill(' https://cloud.example/feed ');
    await page.locator('#rss-user-new').fill(' ivan ');
    await page.locator('#rss-pass-new').fill('secret');
    await page.locator('#rss-new').getByRole('button',{name:'Verbindung testen'}).click();
    await page.waitForFunction(()=>document.getElementById('message').textContent.includes('HTTP 401'));
    assert.equal(posts.at(-1).url,'/api/rss/test');
    assert.equal(posts.at(-1).data.url,'https://cloud.example/feed');
    assert.equal(posts.at(-1).data.username,'ivan');
    assert.equal(Object.hasOwn(posts.at(-1).data,'index'),false);
    assert.equal(await page.locator('#rss-pass-new').inputValue(),'secret');
    assert.equal(await page.locator('#rss-new').getByRole('button',{name:'Verbindung testen'}).isEnabled(),true);
    await page.locator('#rss-newest-first').uncheck();
    await page.locator('#rss-show-read').check();
    await page.getByRole('button',{name:'Ansicht speichern',exact:true}).click();
    await page.waitForFunction(()=>document.getElementById('message').textContent.startsWith('Ansicht gespeichert'));
    await page.reload();
    await page.waitForFunction(()=>document.getElementById('rss-show-read')?.checked);
    assert.equal(await page.locator('#rss-newest-first').isChecked(),false);
    await page.locator('#rss-schedule-enabled').check();
    await page.locator('#rss-schedule-time').fill('07:45');
    await page.getByRole('button',{name:'Zeitplan speichern',exact:true}).click();
    await page.waitForFunction(()=>document.getElementById('message').textContent==='Zeitplan gespeichert');
    await page.reload();
    await page.waitForFunction(()=>document.getElementById('rss-schedule-time')?.value==='07:45');
    assert.equal(await page.locator('#rss-schedule-enabled').isChecked(),true);
    await page.getByRole('button',{name:'Alle Feeds laden',exact:true}).click();
    await page.waitForFunction(()=>document.getElementById('rss-sync-progress').textContent.includes('1/2 geplanten'));
    await page.reload();
    await page.getByRole('button',{name:'Abbrechen',exact:true}).waitFor();
    await page.getByRole('button',{name:'Abbrechen',exact:true}).click();
    await page.waitForFunction(()=>document.getElementById('rss-sync-progress').textContent.includes('abgebrochen'));
    assert.equal(await page.getByRole('button',{name:'Abbrechen',exact:true}).isVisible(),false);
    assert.equal(await page.evaluate(()=>Array.from(document.querySelectorAll('#rss-container *')).every(e=>e.getBoundingClientRect().right<=window.innerWidth)),true);
    await page.locator('#rss-container').screenshot({path:'/tmp/rss-web-mobile.png'});
    page.on('dialog',d=>d.accept());
    await page.locator('#rss-0 .btn-delete').click();
    await page.waitForFunction(()=>document.getElementById('message').textContent==='RSS-Feed gelöscht');
    assert.deepEqual(posts.at(-1),{url:'/api/rss/delete',data:{index:0}});
    assert.deepEqual(errors,[]);
    console.log('PASS: RSS mobile progress, cancellation, reload, schedule persistence (mock API), form, escaping, password preserve/replace/clear, unsaved test, error display, delete');
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exit(1);});
