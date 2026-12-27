"use strict";
// Run the embedded page script with inert DOM, timers and HTTP peers only.
const assert=require("node:assert/strict");
const fs=require("node:fs");
const vm=require("node:vm");
const asset=ext=>fs.readFileSync("firmware/esp32c3/main/studio."+ext,"utf8");
const html=asset("html");
const studio=new vm.Script(asset("js"));
const warning=/may erase the previous fallback firmware even if the update fails/i;
const panel=html.split('<details hidden id="firmware">')[1].split("</details>")[0];
assert.match(panel.split('<input id="package"')[0],warning);
assert.match(panel,/<button id="install" disabled/);
assert.match(html,/<section id="diagnostics" hidden>\s*<p id="trial" [^>]*hidden>.*trial in progress.*Reloading does not confirm/i);

// A hidden attribute alone can lose to the ID selector's grid layout.
assert.match(html,/<dl id="stats">/);
assert.match(html,/#stats\[hidden\]\s*\{\s*display:\s*none\s*;?\s*\}/);
const firmware={release:1,trial:false,max:4096};
const diagnostics={release:1,slot:"A",uptime:20,free:1,minimum:1,largest:1};
const changed={...diagnostics,release:2,slot:"B",uptime:1};
const settle=()=>new Promise(setImmediate);
async function page({mode="ota",manual=false,trial=false}={}) {
  const elements=new Map();
  function get(id) {
    if(!elements.has(id)) elements.set(id,{
      value:0,textContent:"",style:{},hidden:false,disabled:false,
      options:[],add(option){this.options.push(option);},append(){}
    });
    return elements.get(id);
  }
  for(const id of ["diagnostics","firmware","trial","prefs"]) get(id).hidden=true;
  const save=get("save"), install=get("install"), file=get("package");
  install.disabled=true;
  get("prefs").querySelector=()=>save;
  get("prefs").elements=new Proxy({},{get:(_,id)=>get(id)});
  const log={confirm:false,requests:[],redirects:[],prompts:[]};
  const pending=new Map(),timers=new Set();
  async function reply(path,data,code=200){
    const resolve=pending.get(path);
    assert(resolve,path);
    pending.delete(path);
    resolve({ok:code===200,status:code,json:async()=>data});
    await settle();
  }
  function tick(){
    assert.equal(timers.size,1);
    const [fn]=timers;
    timers.delete(fn);
    fn();
  }
  const poll=(data,code)=>{tick();return reply("/diagnostics",data,code);};
  const submit=()=>get("prefs").onsubmit({preventDefault(){}});
  studio.runInNewContext({
    document:{getElementById:get,createElement:()=>({append(){}}),addEventListener(){}},
    window:{addEventListener(){}},navigator:{},Option:class{},TextDecoder,
    location:{protocol:mode==="ap"?"http:":"https:",hostname:"vox.local",replace:url=>log.redirects.push(url)},
    confirm(message){
      log.prompts.push(message);
      if(!message.startsWith("Give another browser")) assert.match(message,warning);
      return log.confirm;
    },
    FormData:class{},URLSearchParams:class{toString(){return "sample";}},
    clearInterval(){},clearTimeout(fn){timers.delete(fn);},
    setTimeout(fn,ms){assert.equal(ms,5000);timers.add(fn);return fn;},AbortSignal:{timeout(){}},
    async fetch(path,options){
      log.requests.push((options.method || "GET")+" "+path);
      if(path==="/settings" && !options.method) return {
        ok:true,headers:{get:()=>mode==="ota"?"1":null},json:async()=>({enabled:1,name:"Desk"})};
      assert(!pending.has(path));
      return new Promise(resolve=>pending.set(path,resolve));
    },
    XMLHttpRequest:class {
      upload={};
      open(method,path){this.request=method+" "+path;}
      setRequestHeader(){}
      send(item){
        assert.equal(item,file.files[0]);
        log.requests.push(this.request);
        log.xhr=this;
      }
    }
  });
  await settle();
  assert.deepEqual(log.requests,["GET /settings",...(mode==="ota"?["GET /firmware"]:[]),
    ...(mode==="ap"?[]:["GET /diagnostics"])]);
  const p={get,log,file,install,save,reply,submit,tick,poll,timers,status:()=>get("updateStatus").textContent};
  if(manual) return p;
  await reply("/firmware",{...firmware,trial});
  await reply("/diagnostics",diagnostics);
  assert(!get("firmware").hidden && !get("diagnostics").hidden);
  assert.equal(get("trial").hidden,!trial);
  assert.equal(file.disabled,trial);
  assert.equal(save.disabled,trial);
  assert(install.disabled);
  log.requests.length=0;
  return p;
}

function choose(file,version=2,delay=false){
  // Only the 16-byte browser preview, never a firmware image or signature.
  assert(!file.disabled);
  const header=new ArrayBuffer(16);
  new Uint8Array(header).set(Buffer.from("VOXOTA01"));
  new DataView(header).setUint32(8,128,true);
  new DataView(header).setUint32(12,version,true);
  let resolve;
  const buffer=new Promise(done=>{resolve=done;});
  file.value="sample.vox";
  file.files=[{name:file.value,size:256,slice:()=>({arrayBuffer:()=>buffer})}];
  const reading=file.onchange();
  const finish=()=>{resolve(header);return reading;};
  return delay ? finish : finish();
}

async function upload(code,body,expected) {
  const {get,log,file,install,status}=await page();
  await choose(file);
  assert(!install.disabled);
  install.onclick(); // Cancel
  assert.deepEqual(log.requests,[]);
  log.confirm=true;
  install.onclick();
  const xhr=log.xhr;
  xhr.upload.onprogress({lengthComputable:true,loaded:256,total:256});
  assert.match(status(),/Waiting for verification/);
  xhr.status=code;
  xhr.responseText=body;
  xhr.onloadend();
  assert(install.disabled && file.disabled);
  install.onclick();
  assert.deepEqual(log.requests,["POST /firmware"]);
  if(code===401){
    assert.deepEqual(log.redirects,["/"]);
    assert(get("firmware").hidden && get("diagnostics").hidden && get("prefs").hidden);
    return;
  }
  assert.deepEqual(log.redirects,[]);
  assert.match(status(),expected);
  if(code!==200 || body!=="Staged"){
    assert.match(status(),/Do not resend/);
    assert.match(status(),/fallback may be lost/);
  }
}

function retired(p,issued=false){
  const {get,save,file,install,status}=p;
  assert(save.disabled && install.disabled && file.disabled && file.value==="");
  assert(get("trial").hidden && get("stats").hidden && !get("firmware").hidden);
  assert.match(get("release").textContent,/reload required/);
  for(const id of ["connection","result"]){
    const text=get(id).textContent;
    assert.match(text,/reload/i);
    assert.doesNotMatch(text,/live|wait|retry/i);
    if(issued) assert.match(text,/upload status under Firmware/);
  }
  if(!issued) assert.match(status(),/Reload Studio/);
}

async function start(first,info=firmware,data=diagnostics){
  const p=await page({manual:true});
  for(const name of first==="firmware"?["firmware","diagnostics"]:["diagnostics","firmware"]){
    if(name!==first) assert(p.file.disabled && p.install.disabled && !p.file.onchange && !p.install.onclick);
    await p.reply("/"+name,name==="firmware"?info:data);
  }
  return p;
}

async function reviews(){
  for(const first of ["firmware","diagnostics"]){
    retired(await start(first,firmware,changed));
    retired(await start(first,{...firmware,release:2,trial:true}));
    for(const version of [2,3]) for(const pending of [false,true]){
      const p=await start(first);
      const click=p.install.onclick,change=p.file.onchange;
      const finish=await choose(p.file,version,pending);
      assert.equal(p.install.disabled,pending);
      await p.poll(changed);
      retired(p);
      await p.poll(diagnostics); // ABA
      if(pending) await finish(); // same File object, even after input reset
      p.log.confirm=true;
      await change();
      click();
      await p.submit();
      retired(p);
      assert.deepEqual(p.log.prompts,[]);
      assert.deepEqual(p.log.requests,["GET /settings","GET /firmware","GET /diagnostics",
        "GET /diagnostics","GET /diagnostics"]);
    }
  }
  for(const data of [{...diagnostics,release:2},{...diagnostics,slot:"B"},
                     {...diagnostics,uptime:21},{...diagnostics,slot:"?"}]){
    const p=await page();
    await choose(p.file);
    await p.poll({...diagnostics,uptime:22});
    assert(!p.install.disabled); // uptime may fall relative to latest, not first
    await p.poll(data);
    retired(p);
  }
  const late=await page({manual:true});
  await late.reply("/diagnostics",diagnostics);
  await late.poll(changed);
  await late.poll(diagnostics);
  await late.reply("/firmware",{...firmware,trial:true});
  retired(late);
  const delayed=await page({manual:true});
  await delayed.reply("/diagnostics",diagnostics);
  await delayed.poll({...diagnostics,slot:"B"});
  await delayed.reply("/firmware",firmware);
  retired(delayed);
  assert(!delayed.file.onchange && !delayed.install.onclick);
  const trial=await page({trial:true});
  await trial.poll(changed);
  retired(trial);

  const recovery=await page({manual:true});
  await recovery.reply("/firmware",firmware);
  await recovery.reply("/diagnostics",{},500);
  assert(recovery.file.disabled && recovery.install.disabled);
  await recovery.poll(diagnostics);
  const older=choose(recovery.file,3,true);
  await choose(recovery.file,2);
  await older();
  await recovery.poll(diagnostics);
  assert.match(recovery.status(),/^Release 2 /);
  recovery.log.confirm=true;
  recovery.install.onclick();
  assert.equal(recovery.log.prompts.length,1);
  assert.match(recovery.log.prompts[0],/Install release 2 /);
  assert.deepEqual(recovery.log.requests,["GET /settings","GET /firmware","GET /diagnostics",
    "GET /diagnostics","GET /diagnostics","POST /firmware"]);
}

async function overlappingSave(){
  for(const code of [200,400,500]){
    const p=await page();
    const earlier=p.submit();
    await p.poll(changed);
    await p.reply("/settings",{},code);
    await earlier;
    await p.submit();
    retired(p);
    assert.deepEqual(p.log.requests,["POST /settings","GET /diagnostics"]);
  }
  const p=await page({manual:true});
  const earlier=p.submit();
  await p.reply("/firmware",{...firmware,trial:true});
  await p.reply("/settings",{});
  await earlier;
  assert(p.save.disabled && !p.get("trial").hidden);
  assert.match(p.get("result").textContent,/Saved to device/);
}

async function issuedUpload(){
  for(const late of [false,true]) for(const [code,body,receipt] of [
    [200,"Staged",/^Staged only/],[400,"Update rejected.",/^Not staged/],
    [0,"",/^Update outcome unknown\. Do not resend/],[409,"Conflict",/^Update outcome unknown\. Do not resend/]
  ]){
    const p=await page();
    await choose(p.file);
    p.tick(); // poll issued before installation paused polling
    p.log.confirm=true;
    p.install.onclick();
    const xhr=p.log.xhr;
    if(!late){
      await p.reply("/diagnostics",changed);
      assert.equal(p.status(),"Uploading…");
      retired(p,true);
    }
    xhr.status=code;
    xhr.responseText=body;
    xhr.onloadend();
    const text=p.status();
    assert.match(text,receipt);
    if(late) await p.reply("/diagnostics",changed);
    retired(p,true);
    assert.equal(p.status(),text);
    p.install.onclick();
    assert(!p.timers.size);
    assert.deepEqual(p.log.requests,["GET /diagnostics","POST /firmware"]);
  }
  for(const code of [200,500]){
    const p=await page();
    const earlier=p.submit();
    await choose(p.file);
    p.tick();
    p.log.confirm=true;
    p.install.onclick();
    await p.reply("/settings",{},code);
    await earlier;
    await p.reply("/diagnostics",diagnostics,code);
    assert(p.save.disabled && !p.timers.size);
    assert.doesNotMatch(p.get("result").textContent,/Saving…|retry/i);
    assert.match(p.get("connection").textContent,/paused/);
  }
}

async function controls(){
  for(const mode of ["ap","lan"]){
    const p=await page({mode,manual:true});
    if(mode==="lan"){
      await p.reply("/diagnostics",{...diagnostics,release:0,slot:"USB"});
      assert.equal(p.get("version").textContent,"LAN");
    }
    assert(p.get("firmware").hidden);
    const save=p.submit();
    await p.reply("/settings",{});
    await save;
    assert.equal(p.save.disabled,mode==="ap");
    assert.match(p.get("result").textContent,/Saved/);
  }
  const p=await page();
  await p.poll(changed);
  p.log.confirm=true;
  const invitation=p.get("invite").onclick();
  await p.reply("/session",{},409);
  await invitation;
  assert.match(p.get("inviteStatus").textContent,/Could not create/);
  await p.poll({},401);
  assert.deepEqual(p.log.redirects,["/"]);
  assert.deepEqual(p.log.requests,["GET /diagnostics","POST /session","GET /diagnostics"]);
  assert(p.get("prefs").hidden && p.get("firmware").hidden);
  const locked=await page({manual:true});
  await locked.reply("/diagnostics",{},401);
  await locked.reply("/firmware",firmware);
  assert(locked.get("firmware").hidden && !locked.file.onchange);
  const denied=await page({manual:true});
  await denied.reply("/firmware",{},401);
  await denied.reply("/diagnostics",diagnostics);
  assert.deepEqual(denied.log.redirects,["/"]);
  assert(denied.get("prefs").hidden && !denied.timers.size);
}

async function check(){
  const trial=await page({trial:true});
  assert.match(trial.status(),/Trial in progress/);
  assert(!trial.file.onchange && !trial.install.onclick);
  await upload(400,"Update rejected.",/^Not staged\. Upload rejected or interrupted/);
  await upload(200,"Staged",/^Staged only.*Boot, trial completion and screen operation are not confirmed.*release, slot and trial/);
  await upload(401,"Update rejected.");
  for(const [code,body] of [[0,""],[400,""],[400,"Update rejected.\n"],[400,"Staged"],
    [409,"Conflict"],[500,"Update rejected."],[200,"Update rejected."],[200,"Staged\n"]])
    await upload(code,body,/^Update outcome unknown.*release, slot and trial/);
  console.log("PASS: embedded Studio fallback warnings, Cancel, exact receipts, uncertainty, lock and trial");
  await reviews();
  await overlappingSave();
  await issuedUpload();
  await controls();
  console.log("PASS: OTA observations, queued headers and actions, Save, late diagnostics, receipts, LAN/AP and lock");
}
check().catch(error=>{console.error(error);process.exitCode=1;});
