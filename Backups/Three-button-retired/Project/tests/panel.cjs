// Exercise the packaged toolbar script against the simulator's CommBus and panel lifecycle contracts.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const pkg = path.resolve(__dirname, "../MSFS-Package/vr-cockpit-align-panel");
const files = fs.readdirSync(pkg, {recursive:true}).filter(f => fs.statSync(path.join(pkg,f)).isFile())
    .map(f => f.replaceAll("\\","/")).sort();
const layout = JSON.parse(fs.readFileSync(path.join(pkg,"layout.json"))).content;
assert.deepEqual(layout.map(x => x.path).sort(), files.filter(f => !["layout.json","manifest.json"].includes(f)));
for (const entry of layout) assert.equal(fs.statSync(path.join(pkg,entry.path)).size, entry.size);
const ui = path.join(pkg, "html_ui/InGamePanels/VRCockpitAlign");
const html = fs.readFileSync(path.join(ui,"Panel.html"),"utf8");
const nodes = [];
class Element {
    constructor(){ this.dataset={}; this.events={}; this.classList={toggle:(name,value)=>{this[name]=value;}}; }
    addEventListener(event, fn){ this.events[event]=fn; }
    removeEventListener(event){ delete this.events[event]; }
    setAttribute(k,v){ this[k]=v; }
    getAttribute(k){ return k.startsWith("data-") ? this.dataset[k.slice(5)] || null : this[k] || null; }
}
for (const tag of html.matchAll(/<(\w[\w-]*)([^<>]*)>/g)) {
    const el=new Element(); el.tag=tag[1];
    for (const attr of tag[2].matchAll(/(id|data-act|data-tab|data-view)="([^"]+)"/g)) {
        if (attr[1]==="id") el.id=attr[2]; else el.dataset[attr[1].slice(5)]=attr[2];
    }
    nodes.push(el);
}
const buttons=nodes.filter(n=>n.dataset.act);
class Template extends Element {
    connectedCallback(){}
    disconnectedCallback(){}
    querySelector(sel){ return nodes.find(n=>sel.startsWith("#") ? n.id===sel.slice(1) : n.tag===sel); }
    querySelectorAll(sel){ return sel==="#align button" ? nodes.filter(n=>n.tag==="button") : nodes.filter(n=>n.dataset[sel.slice(6,-1)]); }
}
let Klass, clock=1700000000000, interval, callback, disconnected=0;
const sent=[];
const ctx={
    Date:{ now:()=>clock }, TemplateElement:Template, checkAutoload(){}, document:new Element(),
    customElements:{define(name,k){ assert.equal(name,"ingamepanel-vrcockpitalign"); Klass=k; }},
    window:{ setInterval(fn,ms){ assert.ok(ms>=500); interval=fn; return 1; }, clearInterval(){interval=null;},
        setTimeout(fn,ms){holdTimer={fn,ms}; return 2;}, clearTimeout(){holdTimer=null;} },
    RegisterCommBusListener(){ return {
        on(name,fn){ assert.equal(name,"VRCockpitAlign.State.v1"); callback=fn; },
        off(){callback=null;}, unregister(){disconnected++;},
        callSimConnect(name,value){ assert.equal(name,"VRCockpitAlign.Request.v1"); sent.push(JSON.parse(value)); }
    }; }
};
let holdTimer;
vm.runInNewContext(fs.readFileSync(path.join(ui,"Panel.js"),"utf8"),ctx);
const panel=new Klass(); panel.connectedCallback();
assert.equal(sent.length,0);
const frame=panel.querySelector("ingame-ui");
frame.events.panelActive();
assert.equal(sent.length,1); assert.equal(sent[0].action,"status");
let state={actions:["start"],status:"Ready",note:"",ticket:"t1",context:1,aircraft:"737",camera:2,runtime:"VDXR",
    checks:0,entry:1,tracked:true,step:1,offset:[0,0,0,0]};
function reply(overrides={}, id=sent.at(-1).id){
    state={...state,...overrides};
    callback(JSON.stringify({...state,v:1,id})+"\u0000");
}
function click(node){if(!node.disabled) node.events.click({currentTarget:node});}
const act=name=>buttons.find(b=>b.dataset.act===name);
// Opening setup always shows a screen, even before the first status reply.
click(act("start"));
assert.equal(sent.length,1); assert.equal(panel.querySelector("#prompt").hidden,false);
assert.equal(panel.querySelector("#yes").disabled,true);
assert.match(panel.querySelector("#readiness").textContent,/Waiting for the desktop companion/);
reply({actions:["manual"], status:"Waiting for focused VR", setupHint:"Return focus to MSFS VR."});
assert.equal(panel.querySelector("#prompt").hidden,false);
assert.match(panel.querySelector("#readiness").textContent,/Return focus/);
click(panel.querySelector("#yes")); assert.equal(sent.length,1);
interval(); reply({context:2,camera:3,actions:["start"],status:"Ready",setupHint:""});
assert.equal(panel.querySelector("#yes").disabled,false);
assert.equal(panel.querySelector("#yes").textContent,"Use current alignment");
assert.match(panel.querySelector("#readiness").textContent,/same head position/);
interval(); reply({spaceObserved:true});
assert.match(panel.querySelector("#readiness").textContent,/Spacebar pose recorded/);
assert.match(panel.querySelector("#question").textContent,/Seat 3/);
click(panel.querySelector("#yes"));
assert.equal(sent.at(-1).action,"start"); assert.equal(sent.at(-1).ticket,"t1");
reply({context:3,ticket:"t2",actions:["right","save"],tuning:true});
assert.equal(panel.tab,"tune");
click(act("right")); click(act("right"));
assert.equal(sent.filter(x=>x.action==="right").length,1);
assert.ok(act("right").disabled);
reply({context:4,ticket:"t3",offset:[1,0,0,0]}); assert.match(panel.querySelector("#offset").textContent,/Right 1.00 mm/);
click(act("save")); assert.equal(panel.querySelector("#prompt").hidden,false);
frame.events.panelInactive(); assert.equal(interval,null); assert.equal(callback,null); assert.equal(disconnected,1);
frame.events.panelActive(); assert.equal(sent.at(-1).action,"status");
const reconnect=sent.at(-1).id;
reply({actions:["verify"],testing:true,tuning:false}, "old-client");
assert.equal(panel.state,null);
reply({context:5,ticket:"t4"},reconnect);
assert.equal(panel.tab,"flight");
assert.match(panel.querySelector("#guide").textContent,/autopilot panel/);
assert.equal(act("start").hidden,true);
click(act("verify"));
assert.equal(panel.querySelector("#yes").textContent,"Yes, they line up");
click(panel.querySelector("#yes")); assert.equal(sent.at(-1).action,"verify");
clock+=2600; interval(); assert.equal(sent.at(-1).action,"status"); assert.equal(panel.state,null);
assert.ok(act("right").disabled);
reply({context:6,checks:1,actions:["cancel","pause"],status:"Waiting for another VR entry"});
assert.equal(sent.filter(x=>x.action==="verify").length,1);
assert.match(panel.querySelector("#guide").textContent,/1 of 2/);
assert.match(panel.querySelector("#guide").textContent,/Switch MSFS to 2D/);
assert.equal(act("verify").hidden,true);
for (const [status,actions,guide] of [
    ["Waiting for the OpenXR layer",[],/Enter MSFS VR/],
    ["Alignment in progress",[],/while alignment is applied/],
    ["Waiting for your recenter",["manualConfirm"],/press your usual VR recenter/],
    ["Waiting for another VR entry",["retryVerify"],/Select Retry this entry/],
]) {
    interval(); reply({status,actions});
    assert.match(panel.querySelector("#guide").textContent,guide);
}
interval(); reply({testing:false,profile:true,checks:2});
assert.match(panel.querySelector("#guide").textContent,/2 of 2 entries confirmed. Your alignment is saved/);
interval(); reply({actions:["saveMount","checkMount","restore"],mounted:true,recovery:true});
assert.match(panel.querySelector("#guide").textContent,/Wake the right controller/);
assert.equal(act("restore").hidden,false);
click(act("saveMount"));
assert.match(panel.querySelector("#question").textContent,/RIGHT Touch controller/);
click(panel.querySelector("#no"));
interval(); reply({mounted:false});
for (const [actions,guide] of [
    [[],/parked captain view/],
    [["start","fine"],/press MSFS Spacebar once/],
    [["fine","origin"],/Review room-origin change/],
]) {
    interval(); reply({status:"Room recovery required",actions,recovery:true});
    assert.match(panel.querySelector("#guide").textContent,guide);
    assert.doesNotMatch(panel.querySelector("#guide").textContent,/2 of 2 entries confirmed/);
}
interval(); reply({recovery:false,hasPoints:true,actions:["usePoints"]});
click(act("usePoints")); assert.equal(sent.at(-1).action,"usePoints");
reply({pointMode:3,pointIndex:0,seconds:5,placementMs:4800,actions:["cancelPoints"]});
assert.equal(panel.querySelector("#point-progress").hidden,false);
assert.match(panel.querySelector("#point-instruction").textContent,/Guide 1 of 3/);
assert.match(panel.querySelector("#point-count").textContent,/5 s/);
assert.equal(holdTimer.ms,4800);
clock+=4800; holdTimer.fn();
assert.match(panel.querySelector("#point-count").textContent,/HOLD.*beep/);
interval(); reply({pointMode:2,pointRound:2,pointIndex:1,seconds:3,placementMs:2700,reseat:true});
assert.match(panel.querySelector("#point-instruction").textContent,/Round 2 of 2.*Guide 2 of 3/);
assert.match(panel.querySelector("#point-count").textContent,/Lift and reseat/);
interval(); reply({pointRetry:true,actions:["retryPoint","cancelPoints"]});
click(act("retryPoint")); assert.equal(sent.at(-1).action,"retryPoint");
reply({pointMode:0,pointRetry:false,actions:[]});
assert.equal(panel.querySelector("#point-progress").hidden,true);
frame.events.panelInactive(); panel.disconnectedCallback();
assert.equal(interval,null); assert.equal(callback,null);
assert.equal(act("start").events.click,undefined);
console.log("Packaged files, confirmations, duplicate suppression, dropped replies and visibility lifecycle passed.");
