const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const folder = __dirname;
const root = path.resolve(folder,'../..');
const base = path.join(root,'MSFS-Package/vr-cockpit-align-panel/html_ui/InGamePanels/VRCockpitAlign');
const tmp = path.join(folder, 'browser-temp'); fs.mkdirSync(tmp,{recursive:true});
process.env.TMP=process.env.TEMP=tmp;
const {chromium}=require(process.argv[2]);
const shell=process.argv[3];
(async()=>{
  const browser=await chromium.launchPersistentContext(path.join(folder,'browser-profile'), {executablePath:shell,headless:true,args:['--disable-background-networking','--disable-sync','--disable-breakpad']});
  try {
    const page=await browser.newPage();
    const html=fs.readFileSync(path.join(base,'Panel.html'),'utf8').replace(/<link[^>]*>/g,'').replace(/<script[^>]*><\/script>/g,'');
    for(const width of [520,1000]) {
      await page.goto('about:blank');
      await page.setViewportSize({width,height:650});
      await page.setContent(html);
      await page.addStyleTag({content:fs.readFileSync(path.join(base,'Panel.css'),'utf8')});
      await page.evaluate(()=>{
        window.TemplateElement=class extends HTMLElement {connectedCallback(){} disconnectedCallback(){}};
        window.checkAutoload=()=>{};
        window.sent=[]; window.RegisterCommBusListener=()=>({on(name,fn){window.reply=fn;},off(){},unregister(){},callSimConnect(name,json){window.sent.push(JSON.parse(json));}});
      });
      await page.addScriptTag({path:path.join(base,'Panel.js')});
      // Opening via a real pointer must work even if the simulator has not yet sent panelActive.
      await page.getByRole('button',{name:'Set up alignment',exact:true}).click();
      const capture=page.getByRole('button',{name:'Use current alignment',exact:true});
      assert.ok(await capture.isVisible()); assert.ok(await capture.isDisabled());
      await page.evaluate(()=>window.reply(JSON.stringify({id:window.sent.at(-1).id,v:1,ticket:'fresh',context:1,status:'Ready',actions:['start'],aircraft:'737-800 PAX BW HD',camera:1,entry:1,runtime:'VDXR'})));
      assert.ok(await capture.isEnabled());
      const metrics=await capture.evaluate(el=>({font:getComputedStyle(el).fontSize,height:el.offsetHeight,y:el.getBoundingClientRect().y,scroll:document.querySelector('#align').scrollWidth,viewport:document.querySelector('#align').clientWidth}));
      assert.equal(metrics.font,'36px');assert.ok(metrics.height>=76);assert.ok(metrics.y>=0 && metrics.y+metrics.height<650);assert.ok(metrics.scroll<=metrics.viewport);
      await page.screenshot({path:path.join(folder,'setup-'+width+'.png')});
      await capture.click();
      assert.equal(await page.evaluate(()=>window.sent.at(-1).action),'start');
      console.log(width,JSON.stringify(metrics),'capture dispatched from pointer click');
    }
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
