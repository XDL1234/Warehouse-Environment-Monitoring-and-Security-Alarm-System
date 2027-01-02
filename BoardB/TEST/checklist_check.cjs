/* Offline checklist regression. Edge uses a fresh, isolated profile. */
const {chromium}=require('playwright');
const {pathToFileURL}=require('node:url');
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..'),out=path.join(root,'OBJ','output','playwright');
fs.mkdirSync(out,{recursive:true});
(async()=>{
 const browser=await chromium.launch({channel:'msedge',headless:true});
 try{
  const page=await browser.newPage({viewport:{width:1340,height:920}});
  const errors=[];
  page.setDefaultTimeout(3500);page.on('pageerror',e=>errors.push(e.message));
  await page.route(/^https?:/,r=>r.abort());
  await page.addInitScript(()=>Object.defineProperty(navigator,'clipboard',{value:{writeText:async v=>window.last=v}}));
  await page.goto(pathToFileURL(path.join(root,'..','B板逐项验收.html')).href);
  const q=s=>page.locator(s);
  assert.equal(await q('#nav button').count(),13);
  assert.equal(await q('.case').count(),9);
  assert.match(await q('#count').innerText(),/0 \/ 108/);
  await page.screenshot({path:path.join(out,'checklist.png')});
  await q('.case .code button').first().click();
  assert.equal(await page.evaluate(()=>window.last),'STATUS');
  await page.click('#item-01-01 [data-v=p]');
  await page.click('#next');
  assert.equal(await q('.focus').getAttribute('id'),'item-01-02');
  await page.click('#item-01-02 [data-v=f]');
  await page.fill('#item-01-02 textarea','模拟异常 <em> 线缆');
  await page.click('#item-01-03 [data-v=s]');
  await page.reload();
  assert.match(await q('#count').innerText(),/3 \/ 108/);
  assert.equal(await q('#item-01-02 textarea').inputValue(),'模拟异常 <em> 线缆');
  for(const v of ['p','f','s','u','all']){
    await page.selectOption('#filter',v);
    assert.equal(await q('.case').count(),v==='all'?108:v==='u'?105:1);
  }
  assert.equal(await q('#item-04-05 .code').count(),9);
  assert.equal(await q('#item-09-06 .cloud').count(),2);
  await q('#item-09-06 .cloud button').first().click();
  assert.equal(await page.evaluate(()=>window.last),'TempThreshold 42.5');
  await page.click('#item-09-01 .cloud button');assert.equal(await page.evaluate(()=>window.last),'ArmedMode 1');
  const legacy=async()=>JSON.parse(await q('#item-09-10 code').innerText());
  const req=await legacy();assert.deepEqual(req.params,{TempThreshold:45});
  await q('#item-09-10 button').nth(1).click();
  assert.notEqual((await legacy()).id,req.id);
  await page.selectOption('.cardpicker','13');assert.equal(await q('#item-11-06 code').last().innerText(),'CARD CAFE0013');
  await page.fill('#search','ArmedMode');
  assert.ok(await q('.case').count()>5);
  await page.evaluate(()=>window.dispatchEvent(new Event('beforeprint')));
  assert.equal(await q('.case').count(),108);
  assert.equal(await q('.case .print-only').count(),109);
  await page.evaluate(()=>window.dispatchEvent(new Event('afterprint')));
  assert.ok(await q('.case').count()<108);
  await page.fill('#search','');
  const received=page.waitForEvent('download');await page.click('#save');
  const download=await received;
  const md=fs.readFileSync(await download.path(),'utf8');
  assert.match(md,/01-02　\[异常\]/);assert.ok(md.includes('模拟异常')&&md.includes('13-04'));
  assert.equal(md.split('\n').filter(s=>s.startsWith('- ')).length,108);
  for(const w of [1340,980,768,390,330]){
    await page.setViewportSize({width:w,height:850});
    assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),w+' px overflow');
  }
  await page.setViewportSize({width:390,height:844});
  await page.selectOption('#mobile','8');
  assert.equal(await q('.case').count(),14);
  await page.screenshot({path:path.join(out,'checklist-mobile.png')});
  await page.reload();assert.equal(await q('.case').count(),14);
  assert.deepEqual(errors,[]);
  console.log('PASS checklist: 13 groups / 108 cases, serial and whcmd, storage, filters, export, print, 330-1340 px');
 } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
