/* Optional offline smoke test for the teaching panel, using Playwright and
   Edge. Loads only the local HTML string. All serial data and credentials are fake. */
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {chromium}=require('playwright');
const root=path.resolve(__dirname,'..'), output=path.join(root,'OBJ','output','playwright');
const html=fs.readFileSync(path.join(root,'B板联调台.html'),'utf8')
 .replace(/src="(DOC\/pins\/\w+\.png)"/g,(_,file)=>'src="data:image/png;base64,'+fs.readFileSync(path.join(root,file)).toString('base64')+'"');
fs.mkdirSync(output,{recursive:true});
(async()=>{
 const b=await chromium.launch({channel:'msedge',headless:true});
 try {
  const page=await b.newPage({viewport:{width:1330,height:1050}});
  const errors=[];
  page.on('pageerror', e=>errors.push(e.message));
  await page.route('**/*',r=>r.abort());
  await page.evaluate(()=>{
   const stream=new ReadableStream({start(c){window.incoming=s=>c.enqueue(new TextEncoder().encode(s));incoming('TEST OK\r\n')}});
   window.sent=[];
   Object.defineProperty(navigator,'clipboard',{value:{writeText:async line=>window.copied=line}});
   window.bmfReady=false;
   const mock={open:async options=>window.options=options,close:async()=>{},readable:stream,
    writable:new WritableStream({write(v){
      const s=new TextDecoder().decode(v);window.sent.push(s);
      if(s==='BMF?\r\n'){incoming('[BM');incoming(bmfReady?'F] READY\r\n':'F] BUSY\r\n')}
      if(s.startsWith('BMF '))incoming('[ESP] BEMFA whstate / whcmd / whack\r\n[ESP] USERCFG\r\n[ESP] SUB_SET\r\n[ESP] MQTT ONLINE\r\n[BMF] whstate sent\r\n');
    }})};
   Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>mock}});
   window.showSaveFilePicker=async()=>({name:'esp_config.h',createWritable:async()=>({
    write:async text=>window.generated=text, close:async()=>{}})});
  });
  await page.setContent(html);
  const button=name=>page.getByRole('button',{name,exact:true}).click({timeout:3000});
  const shot=name=>page.screenshot({path:path.join(output,name+'.png'),fullPage:true});
  await shot('dashboard');
  await page.locator('[data-tab=bench]').click();
  await shot('bench');
  await button('读取状态');
  assert.equal(await page.locator('#command').inputValue(),'STATUS');
  await button('连接战舰串口'); await button('进入模拟'); await button('改阈值 900 / 42.5 ℃');
  assert.deepEqual(await page.evaluate(()=>sent),['SIM ON\r\n','CLOUD {"GasThreshold":900,"TempThreshold":42.5}\r\n']);
  assert.equal(await page.evaluate(()=>options.baudRate),115200);
  assert.match(await page.locator('#output').innerText(),/TEST OK/);
  await page.locator('[data-tab=bemfa]').click();await shot('bemfa');
  const fake='f00d0000f00d0000f00d0000f00d0000';
  await page.fill('#bmSsid','lab,ap'); await page.fill('#bmWifi','password');
  await page.fill('#bmUid','****'); await button('连接巴法云');
  assert.match(await page.innerText('#bmResult'),/完整/);
  assert.equal(await page.evaluate(()=>sent.length),2);
  await page.fill('#bmUid',fake);
  await page.locator('#bmForm summary').click();
  await button('生成开机配置 esp_config.h');
  const bm=await page.evaluate(()=>window.generated);
  assert.match(bm,/#define MQTT_PROVIDER CLOUD_BEMFA/);
  assert.ok(bm.includes('#define MQTT_CLIENT_ID "'+fake+'"'));
  assert.match(bm,/#define MQTT_PORT BEMFA_PORT/);
  await page.locator('#bmForm summary').click();
  await button('连接巴法云');
  await page.waitForFunction(()=>!document.querySelector('#bmConnect').disabled);
  assert.equal(await page.evaluate(()=>sent.length),3);
  assert.match(await page.innerText('#bmResult'),/正在联网/);
  await page.evaluate(()=>window.bmfReady=true);
  await button('连接巴法云');
  await page.waitForFunction(()=>document.querySelector('#bmResult').textContent.includes('首条'),null,{timeout:4000});
  assert.deepEqual(await page.evaluate(()=>sent.slice(-2)),['BMF?\r\n','BMF 6c61622c6170 70617373776f7264 '+fake+'\r\n']);
  for(const field of ['#bmWifi','#bmUid'])assert.equal(await page.inputValue(field),'');
  for(const field of ['#output','#bmTrace','#command'])assert.doesNotMatch(await page.textContent(field),/f00d0000|password|70617373/);
  assert.equal(await page.locator('#bmStages li.done').count(),5);
  await page.evaluate(()=>incoming('[BMF] whstate matched\r\n[ESP] PUB_DATA +MQTTPUB:FAIL\r\n[ESP] PUB_CHECK\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmResult').textContent.includes('正在核实 MQTT 订阅'),null,{timeout:3000});
  await page.evaluate(()=>incoming('[BMF] whstate verified by echo and subscription\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmResult').textContent.includes('订阅正常'),null,{timeout:3000});
  assert.equal(await page.locator('#bmStages li.done').count(),5);
  await button('读取状态');
  assert.equal(await page.evaluate(()=>sent.at(-1)),'STATUS\r\n');
  await page.evaluate(()=>incoming('[SIM] 09:00:01 A=1 RFchip=0\r\nT=25.6 H=58 Gas=412 TH=45.0/900 Alarm=00 Armed=1 Q=0 ACK=1 Fail=0 Cards=1 UID=12345678 AI=0\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmReadback').textContent.includes('900，排队'),null,{timeout:3000});
  assert.doesNotMatch(await page.innerText('#bmTrace'),/12345678/);
  await button('核对刷卡上报');
  assert.equal(await page.evaluate(()=>sent.at(-1)),'STATUS\r\n');
  await page.evaluate(()=>{
    incoming('[BMF] TX id=45 bytes=182 A=1 CardRe');
    incoming('sult=1 format=COMPACT SUB=1 RXid=45\r\n');
  });
  await page.waitForFunction(()=>document.querySelector('#bmUplink').textContent.includes('已回读同一包 #45'),null,{timeout:3000});
  assert.match(await page.innerText('#bmUplink'),/182 字节.*合法签到/);
  await button('切到短包');
  assert.equal(await page.evaluate(()=>sent.at(-1)),'POST MINI\r\n');
  await page.evaluate(()=>incoming('[BMF] TX id=46 bytes=115 A=0 CardResult=2 format=MINI SUB=1 RXid=0\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmUplink').textContent.includes('尚无匹配回读'),null,{timeout:3000});
  assert.match(await page.innerText('#bmUplink'),/短包.*离线.*拒绝签到/);
  await button('恢复默认包');
  assert.equal(await page.evaluate(()=>sent.at(-1)),'POST COMPACT\r\n');
  await page.evaluate(()=>incoming('[BMF] TX id=47 bytes=182 A=1 CardResult=0 format=COMPACT SUB=0 RXid=0\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmUplink').textContent.includes('回读订阅未开启'),null,{timeout:3000});
  const prior=await page.evaluate(()=>sent.length);
  for (const line of ['ArmedMode 1','ArmedMode 0','ArmedMode 2','TriggerAlarm 1','ClearAlarm 1','TempThreshold 42.5','GasThreshold 900']){
    await page.locator('[data-short="'+line.replace(/(Threshold) .+$/, '$1')+'"]').click();
    assert.equal(await page.evaluate(()=>copied),line);
  }
  await page.fill('#bmTemp','-0.5');await button('复制温度 ℃指令');
  assert.equal(await page.evaluate(()=>copied),'TempThreshold -0.5');
  await page.fill('#bmGas','4096');await button('复制气体 ADC指令');
  assert.equal(await page.evaluate(()=>copied),'TempThreshold -0.5');
  assert.match(await page.innerText('#bmCopyStatus'),/4095/);
  await page.fill('#bmGas','1200');await button('复制气体 ADC指令');
  assert.equal(await page.evaluate(()=>copied),'GasThreshold 1200');
  assert.equal(await page.evaluate(()=>sent.length),prior);
  await page.evaluate(()=>incoming('[UI] LCD=5510 Screen=1 Page=1 CMD=1\r\n'));
  await page.waitForFunction(()=>document.querySelector('#cmdVersion').textContent.includes('已识别短指令'),null,{timeout:3000});
  await page.setViewportSize({width:390,height:844});
  assert.ok(await page.evaluate(()=>document.body.scrollWidth<=innerWidth));
  await page.setViewportSize({width:1330,height:1050});
  await page.locator('#bmLegacy summary').click();
  await button('换一个指令 id');
  const example=JSON.parse(await page.innerText('#bmExample'));
  assert.match(example.id,/^[0-9]{13}$/);assert.deepEqual(example.params,{GasThreshold:900});
  await page.evaluate(()=>incoming('[ESP] Failed at CWJAP, retry in 5s\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmResult').textContent.includes('2.4 GHz'),null,{timeout:3000});
  for(const [reason,word] of [['+CWJAP:1','超时'],['+CWJAP:2','密码错误'],['+CWJAP:3','找不到热点'],
      ['+CWJAP:4','未能加入'],['CWJAP no reply (20s)','20 秒'],['Module busy','正忙']]){
    await page.evaluate(why=>{
      incoming('[ESP] ATE0\r\n[ESP] CWJAP\r\n[ESP] '+why.slice(0,3));
      incoming(why.slice(3)+'\r\n[ESP] Failed at CWJAP, retry in 5s\r\n');
    },reason);
    await page.waitForFunction(t=>document.querySelector('#bmResult').textContent.includes(t),word,{timeout:3000});
  }
  await page.evaluate(()=>incoming('[ESP] ATE0\r\n[ESP] CWJAP\r\n[ESP] WIFI CONNECTED\r\n[ESP] WIFI GOT IP\r\n[ESP] USERCFG\r\n'));
  await page.waitForFunction(()=>document.querySelector('#bmResult').textContent.includes('配网完成'),null,{timeout:3000});
  assert.equal(await page.locator('#bmStages li.done').count(),2);
  await button('清空输入');
  // Read the same serial stream as the live dashboard. Deliberately split lines.
  await page.locator('[data-tab=live]').click();
  await page.waitForFunction(()=>sent.at(-1)==='STATUS\r\n');
  const push=async line=>page.evaluate(text=>incoming(text),line);
  const sample=(mode,ok,alarm,t,h,gas,pageNo=1,extra='')=>
    '['+mode+'] 09:26:08 A='+ok+' RFchip=1 RX=3045 Bad=0 TXfail=0 ESP=ONLINE SD=0 RAM=16 RC=18 OLED=3C\r\n'+
    'T='+t+' H='+h+' Gas='+gas+' TH=45.0/1200 Alarm='+alarm+' Armed=1 Q=0 ACK=253 Fail=0 Cards=1 UID=A3F29104 AI=0\r\n'+
    '[UI] LCD=5510 Screen=1 Page='+pageNo+' Enroll=0 Mute=0 AMute=0 Cloud=1 Bypass=0 Result=1 Visits=3 Fan=0 Light=1 Flame=0 PIR=0 Manual=0 Local='+(ok?0:32)+' LastCmd=0 CmdOK=0 RTC=0'+extra+'\r\n';
  const until=async (sel,text)=>page.waitForFunction(([s,t])=>document.querySelector(s).textContent.includes(t),[sel,text],{timeout:2500});
  const lost=sample('RF',0,'20','17.0',54,333);
  await push(lost.slice(0,14)); await push(lost.slice(14,133)); await push(lost.slice(133));
  await until('#liveAlarm','离线');
  assert.equal(await page.innerText('#mT'),'—');
  assert.match(await page.innerText('#rfState'),/通过/);
  assert.equal(await page.locator('#simKeys button').first().isDisabled(),true);
  await button('进入模拟');assert.ok(await page.evaluate(()=>sent.includes('SIM ON\r\n')));
  for (let i=0;i<14;i++) await push(sample('SIM',1,'00',(25.2+i*.03).toFixed(1),58,412));
  await push('2026-12-29 09:25:18,SIM_ENROLL,A3F29104,ADDED,25.6,58,412,0\r\n2026-12-29 09:25:38,SIM_CARD,A3F29104,OK,25.6,58,412,0\r\n2026-12-29 09:26:05,SIM_COMMAND,,03-253-ACK,25.6,58,412,0\r\n');
  await until('#mT','25.6');await until('#lcdState','NT35510');await until('#events','已确认');
  assert.equal(await page.innerText('#mG'),'412');
  assert.equal(await page.innerText('#lastCard'),'签到通过');
  assert.equal(await page.innerText('#sampleCount'),'趋势 · 最近 14 次读取');
  assert.match(await page.innerText('#lvMode'),/模拟/);
  assert.match(await page.innerText('#pageHint'),/环境监测/);
  assert.ok(await page.locator('#lineG').getAttribute('d'));
  await shot('live-sim');
  await button('双屏翻页');
  await push(sample('SIM',1,'03','51.2',86,1422,2,' Enroll=4 Fan=1 Flame=1'));
  await until('#liveAlarm','火情、燃气');await until('#enrollState','4 秒');
  assert.match(await page.innerText('#pageHint'),/门禁巡更/);
  await button('请求消警');
  assert.ok(await page.evaluate(()=>sent.includes('CLOUD {"ClearAlarm":1}\r\n')));
  await push('2026-12-29 09:26:06,SIM_COMMAND,,04-253-ACK,25.6,58,412,0\r\n');
  await push(sample('SIM',1,'00','25.6',58,412,3,' Bypass=21 LastCmd=4 CmdOK=1 Exempt=1'));
  await until('#events','巡更豁免已确认');
  await until('#liveDesc','21 秒');
  await page.setViewportSize({width:390,height:844});
  await shot('live-mobile');
  assert.ok(await page.evaluate(()=>document.body.scrollWidth<=innerWidth));
  await page.setViewportSize({width:1330,height:1050});
  await page.evaluate(()=>lv.at=Date.now()-7500);
  await until('#liveAlarm','过期');assert.equal(await page.innerText('#mT'),'—');
  await push(lost);
  await until('#liveAlarm','离线');
  await button('自动刷新 · 开');
  const beforePause=await page.evaluate(()=>sent.length);
  await page.evaluate(()=>takeReading());
  assert.equal(await page.evaluate(()=>sent.length),beforePause);
  await button('自动刷新 · 关');
  await button('断开串口');
  await until('#liveAlarm','等待串口连接');assert.equal(await page.innerText('#lastUID'),'—');
  assert.equal(await page.locator('#modeButton').isDisabled(),true);
  assert.doesNotMatch(await page.innerText('#cmdVersion'),/已识别短指令/);


  await page.locator('[data-tab=pins]').click();
  assert.equal(await page.evaluate(()=>Array.from(document.images).every(i=>i.naturalWidth>0)),true);
  await shot('pins');
  await page.locator('[data-tab=model]').click();
  assert.equal(await page.locator('#modelRows tr').count(),20);
  await page.locator('[data-tab=cloud]').click();
  await shot('config');
  const fields={ssid:'test,ap',wifi:'test"wifi',pk:'abc',device:'d',client:'device|s=1,t=2|',
      user:'wrong',signature:'fake',host:'test.invalid'};
  for(const [key,v] of Object.entries(fields))await page.fill('#'+key,v);
  await button('生成 esp_config.h');
  assert.match(await page.locator('#configResult').innerText(),/不一致/);
  await page.fill('#user','d&abc');
  await button('生成 esp_config.h');
  const cfg=await page.evaluate(()=>window.generated);
  assert.match(cfg,/#define WIFI_PASS "test\\042wifi"/);
  assert.match(cfg,/#define MQTT_CLIENT_ID "device\|s=1,t=2\|"/);
  await button('清空表单');
  assert.equal(await page.locator('#signature').inputValue(),'');
  await page.setViewportSize({width:390,height:844});
  for (const id of ['live','bench','bemfa','cloud','pins','model']){
   await page.locator('[data-tab='+id+']').click();
   if(id==='bemfa')await shot('bemfa-mobile');
   assert.ok(await page.evaluate(()=>document.body.scrollWidth<=window.innerWidth),id+' exceeds viewport');
  }
  const {pathToFileURL}=require('node:url');
  const preview=await b.newPage({viewport:{width:1200,height:960}});
  preview.on('pageerror',e=>errors.push(e.message));
  await preview.goto(pathToFileURL(path.join(root,'DOC','双屏预览.html')).href);
  assert.equal(await preview.locator('#options button').count(),9);
  for(const option of await preview.locator('#options button').all()){
    await option.click();
    await preview.evaluate(()=>Promise.all([...document.images].map(i=>i.decode())));
    assert.deepEqual(await preview.evaluate(()=>[...document.images].map(i=>[i.naturalWidth,i.naturalHeight])),[[128,64],[480,800]]);
  }
  await preview.locator('#options button').first().click();
  await preview.screenshot({path:path.join(output,'preview.png'),fullPage:true});
  await preview.setViewportSize({width:390,height:844});
  assert.ok(await preview.evaluate(()=>document.body.scrollWidth<=innerWidth));
  await preview.close();
  assert.deepEqual(errors,[]);
  console.log('PASS panel: dashboard, split frames, live/offline/SIM, alarms, enrollment, stale and disconnected states, serial mock, CRLF, Bemfa handshake/credentials/redaction/progress, short commands, clipboard, bounds, version detection, both configs, pins, 20 properties, 390/1330 px');
 } finally { await b.close(); }
})().catch(e=>{console.error(e);process.exitCode=1});
