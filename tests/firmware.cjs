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
assert.match(panel,/<button id="reviewPackage" hidden disabled type="button">Review package<\/button>/);
assert.match(html,/<section id="diagnostics" hidden>\s*<p id="trial" [^>]*hidden>.*trial in progress.*Reloading does not confirm/i);

// A hidden attribute alone can lose to the ID selector's grid layout.
assert.match(html,/<dl id="stats">/);
assert.match(html,/#stats\[hidden\]\s*\{\s*display:\s*none\s*;?\s*\}/);
const firmware={release:1,trial:false,max:4096};
const diagnostics={release:1,slot:"A",uptime:20,free:1,minimum:1,largest:1};
const changed={...diagnostics,release:2,slot:"B",uptime:1};
const savedReply=mode=>mode==="ap"?"Saved. The device will reconnect to Wi-Fi.":"Saved.";
const prefs=html.split('<form hidden id="prefs"')[1].split("</form>")[0];
const nameField=prefs.match(/<input\b[^>]*\bname="name"[^>]*>/)[0];
assert.doesNotMatch(nameField,/\bmaxlength\b/i);
assert.match(nameField,/\brequired\b/);
assert(nameField.includes('pattern="[a-zA-Z0-9 _\\-]+"'));
assert.match(nameField,/aria-describedby="nameHelp nameError"/);
assert.match(prefs,/id="nameHelp">Use 1–24 characters: A–Z, a–z, 0–9, spaces, hyphens or underscores/);
assert.match(prefs,/id="nameError" role="status"/);
const names=Array.from(prefs.matchAll(/<(?:select|input)\b[^>]*\bname="([^"]+)"/g),m=>m[1]);
const initial={name:"Orbit Room",brightness:60,profile:0,theme:0,pack:0,view:2,volume:75,
  eco:0,actuarius:1,inbox:1,planner:1,enabled:1023};
assert.deepEqual(names,Object.keys(initial));
const settle=()=>new Promise(setImmediate);
async function page({mode="ota",manual=false,trial=false,hidden=false}={}) {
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
  const review=get("reviewPackage");
  review.hidden=review.disabled=true;
  file.files=[];
  install.disabled=true;
  get("prefs").querySelector=()=>save;
  get("prefs").elements=new Proxy({},{get:(_,id)=>get(id)});
  Object.assign(get("name"),{
    focuses:0,focus(){++this.focuses;},
    setAttribute(key,value){assert.equal(key,"aria-invalid");this.invalid=value;}
  });
  Object.defineProperty(get("view"),"selectedIndex",{
    get(){return Number(this.value);},set(index){this.value=String(index);}
  });
  const boxes=[];
  const log={confirm:false,requests:[],redirects:[],prompts:[],bodies:[]};
  const pending=new Map(),timers=new Set();
  async function reply(path,data,code=200){
    const request=pending.get(path);
    assert(request,path);
    pending.delete(path);
    if(code===0) request.reject(Error("Connection lost"));
    else if(path==="/settings"){
      // Real Fetch status and body consumption, but no network or device.
      log.settingsResponse=new Response(data,{status:code});
      request.resolve(log.settingsResponse);
    }
    else {
      const read=async()=>data;
      request.resolve({ok:code>=200 && code<300,status:code,json:read,text:read});
    }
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
  let visibility;
  const scope={
    document:{hidden,getElementById:get,createElement(tag){
      const element={append(){}};
      if(tag==="input") boxes.push(element);
      return element;
    },addEventListener(name,fn){assert.equal(name,"visibilitychange");visibility=fn;}},
    window:{addEventListener(){}},navigator:{},Option:class{
      constructor(text,value){this.text=text;this.value=value;}
    },TextDecoder,
    location:{protocol:mode==="ap"?"http:":"https:",hostname:"vox.local",replace:url=>log.redirects.push(url)},
    confirm(message){
      log.prompts.push(message);
      if(!message.startsWith("Give another browser")) assert.match(message,warning);
      log.duringConfirm?.(scope);
      return log.confirm;
    },
    // Snapshot the named controls of this specific form in markup order.
    // The app checkboxes are unnamed; only the hidden mask is serialized.
    FormData:class{
      constructor(form){
        assert.equal(form,get("prefs"));
        this.items=names.filter(k=>!get(k).disabled).map(k=>[k,String(get(k).value)]);
      }
      [Symbol.iterator](){return this.items[Symbol.iterator]();}
    },URLSearchParams,
    clearInterval(){},clearTimeout(fn){timers.delete(fn);},
    setTimeout(fn,ms){assert.equal(ms,5000);assert(!timers.size);timers.add(fn);return fn;},
    AbortSignal:{timeout:ms=>ms},
    async fetch(path,options){
      log.requests.push((options.method || "GET")+" "+path);
      if(path==="/firmware" || path==="/diagnostics"){
        assert(!scope.document.hidden);
        assert.equal(options.signal,6000);
        assert.equal(options.cache,"no-store");
      }
      if(path==="/settings" && !options.method) return {
        ok:true,headers:{get:()=>mode==="ota"?"1":null},json:async()=>({...initial})};
      if(path==="/settings" && options.method==="POST") log.bodies.push(options.body);
      assert(!pending.has(path));
      return new Promise((resolve,reject)=>pending.set(path,{resolve,reject}));
    },
    XMLHttpRequest:class {
      upload={};
      open(method,path){this.request=method+" "+path;}
      setRequestHeader(){}
      send(item){
        assert.equal(item,file.files[0]);
        assert.equal(this.responseType,"arraybuffer");
        assert.equal(this.timeout,130000);
        log.requests.push(this.request);
        log.xhr=this;
      }
      get responseText(){assert.fail("Binary replies must not use responseText");}
      get response(){assert.notEqual(this.status,401);return this.buffer;}
      finish(code,body){
        this.status=code;
        this.buffer=body===null ? null : Uint8Array.from(Buffer.from(body)).buffer;
        this.onloadend();
      }
    }
  };
  studio.runInNewContext(scope);
  await settle();
  assert.deepEqual(log.requests,["GET /settings",...(!hidden && mode==="ota"?["GET /firmware"]:[]),
    ...(hidden || mode==="ap"?[]:["GET /diagnostics"])]);
  function hide(value,notify=true){
    scope.document.hidden=value;
    if(!notify) return;
    visibility();
    if(value) assert.equal(timers.size,0);
  }
  const p={get,log,file,install,save,reply,submit,tick,poll,timers,boxes,hide,review,
    status:()=>get("updateStatus").textContent};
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

function setFile(file,version,item={name:"sample.vox",size:256}){
  // Only the 16-byte browser preview, never a firmware image or signature.
  assert(!file.disabled);
  const header=new ArrayBuffer(16);
  new Uint8Array(header).set(Buffer.from("VOXOTA01"));
  new DataView(header).setUint32(8,128,true);
  new DataView(header).setUint32(12,version,true);
  let resolve,reject;
  const buffer=new Promise((done,fail)=>{resolve=done;reject=fail;});
  file.value=item.name;
  const slices=[];
  item.slice=(start,end)=>{
    slices.push([start,end]);
    return {arrayBuffer:()=>buffer};
  };
  file.files=[item];
  const finish=(result=16)=>{
    if(result==="reject") reject(Error("Fictional read failure"));
    else resolve(header.slice(0,result));
  };
  return {slices,finish};
}

function choose(file,version=2,delay=false,item){
  const input=setFile(file,version,item);
  const reading=file.onchange();
  const finish=async(result=16)=>{
    input.finish(result);
    await reading;
    assert.deepEqual(input.slices,[[0,16]]);
  };
  return delay ? finish : finish();
}

async function packageReads(){
  const pending="Reading package header…";
  const failed="Could not read the package header. Nothing uploaded.";
  for(const outcome of [16,"reject",0,15]){
    const {file,install,status,log}=await page();
    await choose(file);
    assert.match(status(),/^Release 2 /);
    const finish=choose(file,3,true);
    assert.equal(status(),pending);
    assert(install.disabled);
    install.onclick();
    await finish(outcome);
    if(outcome!==16){
      assert.equal(status(),failed);
      assert(install.disabled && !file.disabled);
      install.onclick();
      await choose(file,1);
      assert.match(status(),/^Invalid package/);
      assert(install.disabled);
      await choose(file,3);
    }
    assert.match(status(),/^Release 3 .*device will verify the signature/);
    assert(!install.disabled);
    install.onclick(); // Cancel
    assert.equal(log.prompts.length,1);
    assert.match(log.prompts[0],/Install release 3 /);
    assert.deepEqual(log.requests,[]);
  }
  const broken=await page();
  await choose(broken.file);
  broken.file.files=[{name:"sample.vox",size:256,slice(){throw Error("Unavailable");}}];
  await broken.file.onchange();
  assert.equal(broken.status(),failed);
  assert(broken.install.disabled);

  const changing=await page();
  const first=choose(changing.file,2,true);
  const next=choose(changing.file,3,true);
  await first("reject");
  assert.equal(changing.status(),pending);
  assert(changing.install.disabled);
  await next();
  assert.match(changing.status(),/^Release 3 /);

  // A new change supersedes the earlier read even for the same object.
  for(const outcome of [16,"reject",15]){
    const {file,install,status,log}=await page();
    const old=choose(file,2,true);
    const again=choose(file,2,true,file.files[0]);
    if(outcome===16) await again("reject");
    else await again();
    const before=status();
    await old(outcome);
    assert.equal(status(),before);
    assert.equal(install.disabled,outcome===16);
    assert.deepEqual(log.requests,[]);
  }
  // The current item can also change before another change event runs.
  const replaced=await page();
  const finish=choose(replaced.file,2,true);
  replaced.file.files=[{...replaced.file.files[0]}];
  await finish();
  assert(replaced.install.disabled);
  assert.doesNotMatch(replaced.status(),/Release 2/);

  for(const stop of ["lock","retire"]){
    const p=await page();
    const late=choose(p.file,2,true);
    if(stop==="lock") await p.poll({},401);
    else await p.poll(changed);
    const before=p.status();
    await late("reject");
    assert.equal(p.status(),before);
    p.install.onclick();
    assert.deepEqual(p.log.prompts,[]);
    if(stop==="lock") assert(p.get("firmware").hidden);
    else retired(p);
  }

  const p=await page();
  const stale=choose(p.file,2,true);
  await choose(p.file,3);
  p.log.confirm=true;
  let latest;
  p.log.duringConfirm=()=>{latest=choose(p.file,4,true);};
  p.install.onclick(); // replacing the item during confirmation vetoes release 3
  assert.deepEqual(p.log.requests,[]);
  assert.equal(p.status(),pending);
  await latest();
  p.log.duringConfirm=null;
  p.install.onclick();
  assert.match(p.log.prompts[1],/Install release 4 /);
  await stale("reject");
  assert.equal(p.status(),"Uploading…");
  assert.deepEqual(p.log.requests,["POST /firmware"]);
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
  xhr.finish(code,body);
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

async function binaryReceipts(){
  const unknown=/^Update outcome unknown.*release, slot and trial/;
  for(const [code,text] of [[200,"Staged"],[400,"Update rejected."]]){
    // Model how decoding can erase distinctions. No browser or network.
    for(const [label,body] of [
      ["utf-8",Buffer.from("\uFEFF"+text)],
      ["utf-16le",Buffer.from("\uFEFF"+text,"utf16le")],
      ["utf-16le",Buffer.from(text,"utf16le")]
    ]){
      assert.equal(new TextDecoder(label).decode(body),text);
      assert(!body.equals(Buffer.from(text)));
      await upload(code,body,unknown);
    }
    for(const body of [null,text.slice(0,-1),text.toLowerCase(),text+"\0"])
      await upload(code,body,unknown);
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

function packageBlocked(p){
  assert(p.install.disabled && p.file.disabled && p.file.value==="");
  assert(!p.get("firmware").hidden);
  assert.match(p.status(),/Diagnostics were interrupted\. Reload Studio to review firmware/);
  assert.doesNotMatch(p.status(),/changed|trial|staged|Release \d/);
}

async function diagnosticsGaps(){
  // No usable sample yet: failures do not spend the first review.
  const initial=await page({manual:true});
  await initial.reply("/diagnostics",{},500);
  await initial.reply("/firmware",firmware);
  await initial.poll({},0);
  assert(initial.file.disabled && initial.install.disabled);
  await initial.poll(diagnostics);
  await choose(initial.file);
  assert(!initial.install.disabled);

  const previews=["none","selected","pending","late","late-error"];
  for(const failure of [500,0,"json"]) for(const preview of previews){
    const p=await page();
    const click=p.install.onclick,change=p.file.onchange;
    const finish=preview==="none"?null:await choose(p.file,2,preview!=="selected");
    const result=p.get("result").textContent;
    if(failure==="json") await p.poll({then(_,reject){reject(new SyntaxError("Invalid JSON"));}});
    else await p.poll({},failure);
    assert.match(p.get("connection").textContent,/No fresh data/);
    packageBlocked(p);
    p.log.confirm=true;
    click();
    if(preview==="pending") await finish();
    packageBlocked(p);
    await p.poll({...diagnostics,uptime:25});
    assert.match(p.get("connection").textContent,/^Live/);
    if(preview==="late") await finish();
    if(preview==="late-error") await finish("reject");
    packageBlocked(p);
    click(); // same item in this double even after the visible choice cleared
    // Simulate a queued change even though the picker is now disabled.
    let reads=0;
    p.file.files=[{name:"other.vox",size:256,slice(){++reads;throw Error();}}];
    await change();
    click();
    assert.equal(reads,0);
    packageBlocked(p);
    assert(!p.save.disabled && p.get("result").textContent===result);
    assert.deepEqual(p.log.prompts,[]);
    assert.deepEqual(p.log.requests,["GET /diagnostics","GET /diagnostics"]);
  }

  // The diagnostics sample can go stale before the first firmware reply.
  for(const late of ["match","recovered","trial","error","conflict","lock"]){
    const p=await page({manual:true});
    await p.reply("/diagnostics",diagnostics);
    await p.poll({},500);
    packageBlocked(p);
    if(late==="recovered") await p.poll(diagnostics);
    const info={...firmware,trial:late==="trial",release:late==="conflict"?2:1};
    await p.reply("/firmware",info,late==="lock"?401:late==="error"?500:200);
    if(late==="lock"){
      assert.deepEqual(p.log.redirects,["/"]);
      assert(p.get("firmware").hidden);
    } else if(late==="conflict") retired(p);
    else if(late==="trial"){
      await p.poll({},500);
      assert(p.save.disabled && !p.get("trial").hidden);
      assert.match(p.status(),/^Trial in progress/);
    } else {
      await p.poll(diagnostics);
      packageBlocked(p);
      assert(!p.save.disabled);
    }
    assert(!p.file.onchange && !p.install.onclick);
  }

  // Inject the failure handler synchronously in the fake prompt. This
  // checks the second guard, not browser event delivery during confirm().
  const prompt=await page();
  await choose(prompt.file);
  prompt.log.confirm=true;
  prompt.log.duringConfirm=scope=>scope.diagnosticsUnavailable();
  prompt.install.onclick();
  packageBlocked(prompt);
  assert.equal(prompt.log.prompts.length,1);
  assert.deepEqual(prompt.log.requests,[]);

  const save=await page();
  await choose(save.file);
  const finish=await holdSave(save);
  await save.poll({},500);
  assert.equal(save.get("result").textContent,"Saving…");
  await finish("complete");
  assert.equal(save.get("result").textContent,"Saved to device.");
  assert(!save.save.disabled);
  packageBlocked(save);
  const next=save.submit();
  await save.reply("/settings",transition,409);
  await next;
  conflict(save);
  assert.deepEqual(save.log.requests,["POST /settings","GET /diagnostics","POST /settings"]);

  for(const stop of ["lock","slot","uptime"]){
    const p=await page();
    await choose(p.file);
    await p.poll({},500);
    if(stop==="lock"){
      await p.poll({},401);
      assert.deepEqual(p.log.redirects,["/"]);
      assert(p.get("firmware").hidden && !p.timers.size);
    } else {
      await p.poll(stop==="slot"?{...diagnostics,slot:"B"}:{...diagnostics,uptime:1});
      retired(p);
    }
    p.install.onclick();
    assert.deepEqual(p.log.prompts,[]);
  }
}

// Fire the actual visibility listener, not pagehide. This double cannot
// establish native chooser, modal, timer or visibility event ordering.
async function visibilityGaps(){
  const pair=["GET /firmware","GET /diagnostics"];
  const waiting=p=>{
    assert(p.install.disabled && p.review.disabled);
    assert.doesNotMatch(p.status(),/^Release \d/);
    const prompts=p.log.prompts.length;
    p.review.onclick?.();
    p.install.onclick?.();
    assert.equal(p.log.prompts.length,prompts);
  };
  const fresh=async(p,first="firmware")=>{
    const report=name=>p.reply("/"+name,name==="firmware"?firmware:diagnostics);
    await report(first);
    waiting(p);
    await report(first==="firmware"?"diagnostics":"firmware");
    assert(!p.review.hidden && p.install.disabled);
    assert.match(p.status(),/Review package/);
    assert.equal(p.timers.size,1);
  };

  // With or without a pending header, returning cannot restore Install.
  for(const first of ["firmware","diagnostics"]) for(const pending of [false,true]){
    const p=await page();
    const file=setFile(p.file,2);
    const original=p.file.onchange(),click=p.install.onclick,change=p.file.onchange;
    if(!pending){
      file.finish();
      await original;
      assert(!p.install.disabled);
    }
    const selected=p.file.files[0],timer=[...p.timers][0];
    p.hide(true);
    waiting(p);
    assert.match(p.get("connection").textContent,/paused/);
    assert.equal(p.get("stats").style.opacity,".45");
    assert(!p.save.disabled);
    if(pending) timer(); // queued before hide, delivered while hidden
    assert(!p.timers.size);
    assert.deepEqual(p.log.requests,[]);
    p.hide(false);
    p.hide(false);
    waiting(p);
    assert.doesNotMatch(p.get("connection").textContent,/Live/);
    await fresh(p,first);
    if(!pending) timer(); // or only after the new visible pair
    assert.equal(p.file.files[0],selected);
    assert.equal(p.file.value,"sample.vox");
    assert.deepEqual(p.log.requests,pair);
    if(pending){file.finish();await original;}
    await change();
    click();
    p.install.onclick();
    assert(!p.review.disabled && p.install.disabled);
    assert.deepEqual(file.slices,[[0,16]]);
    assert(!p.log.prompts.length);
    await p.review.onclick();
    assert.deepEqual(file.slices,[[0,16],[0,16]]);
    assert(!p.install.disabled && !p.log.prompts.length);
    click(); // old handler with the same item and a new preview
    assert(!p.log.prompts.length);
    p.install.onclick(); // Cancel
    assert.equal(p.log.prompts.length,1);
    assert.deepEqual(p.log.requests,pair);
    p.log.confirm=true;
    p.install.onclick();
    assert.equal(p.log.prompts.length,2);
    assert.deepEqual(p.log.requests,[...pair,"POST /firmware"]);
  }

  // A chooser might return its change on either side of visibility or
  // the fresh reports. No automatic read; no need to reopen the chooser.
  for(const when of ["hidden","checking","ready"]){
    const p=await page();
    const select=()=>{
      const f=setFile(p.file,3);
      p.file.onchange();
      return f;
    };
    p.hide(true);
    let f;
    if(when==="hidden") f=select();
    p.hide(false);
    if(when==="checking") f=select();
    await fresh(p);
    if(when==="ready"){
      assert(p.review.disabled);
      f=select();
    }
    assert(!p.review.disabled && !f.slices.length);
    const old=p.review.onclick();
    assert(p.review.disabled);
    p.review.onclick();
    assert.deepEqual(f.slices,[[0,16]]);
    const replacement=setFile(p.file,4);
    p.file.onchange();
    f.finish();
    await old;
    assert(p.install.disabled && !replacement.slices.length);
    replacement.finish();
    await p.review.onclick();
    assert.match(p.status(),/^Release 4 /);
    p.log.confirm=true;
    p.log.duringConfirm=()=>{setFile(p.file,5);}; // before change event
    p.install.onclick();
    assert.equal(p.log.prompts.length,1);
    assert.deepEqual(p.log.requests,pair);
    p.file.onchange();
    assert(p.install.disabled);
  }

  // An old pair can straddle repeated hides. No parallel copies, and
  // neither old half can be paired with the other fresh half.
  for(const first of ["firmware","diagnostics"]){
    const p=await page();
    await choose(p.file);
    p.hide(true); p.hide(false);
    for(let i=0;i<5;i++){p.hide(true);p.hide(false);}
    assert.deepEqual(p.log.requests,pair);
    const other=first==="firmware"?"diagnostics":"firmware";
    const report=name=>p.reply("/"+name,name==="firmware"?firmware:diagnostics);
    await report(other); // stale
    await report(other); // fresh
    waiting(p);
    await report(first); // stale
    waiting(p);
    await report(first);
    assert.equal(p.log.requests.length,4);
    assert(!p.review.disabled && p.install.disabled && p.timers.size===1);
  }
  const initial=await page({manual:true,hidden:true});
  assert(!initial.timers.size);
  initial.hide(false);
  await fresh(initial);
  assert.deepEqual(initial.log.requests,["GET /settings",...pair]);

  // The actual hidden flag can veto either side of the prompt even
  // before the fake visibility listener runs.
  for(const inside of [false,true]){
    const p=await page();
    await choose(p.file);
    p.log.confirm=true;
    if(inside) p.log.duringConfirm=()=>p.hide(true,false);
    else p.hide(true,false);
    p.install.onclick();
    assert.equal(p.log.prompts.length,Number(inside));
    waiting(p);
    assert.deepEqual(p.log.requests,[]);
    p.hide(false);
    await fresh(p);
    assert.deepEqual(p.log.requests,pair);
  }

  // The regular poll was already in flight. Its answer cannot be the
  // post-return diagnostic, even if the new firmware report arrived first.
  const pending=await page();
  await choose(pending.file);
  pending.tick();
  pending.hide(true);pending.hide(false);
  await pending.reply("/firmware",{...firmware,max:240});
  await pending.reply("/diagnostics",diagnostics);
  waiting(pending);
  assert.doesNotMatch(pending.get("connection").textContent,/Live/);
  await pending.reply("/diagnostics",diagnostics);
  assert.deepEqual(pending.log.requests,["GET /diagnostics",...pair]);
  await pending.review.onclick();
  assert.match(pending.status(),/fits this board/); // use the new size limit
  assert(pending.install.disabled);

  const during=await page();
  await choose(during.file);
  during.log.confirm=true;
  during.log.duringConfirm=()=>{during.hide(true);during.hide(false);};
  during.install.onclick();
  waiting(during);
  assert.deepEqual(during.log.requests,pair);
  await fresh(during);
  const oldReview=during.review.onclick;
  const delayed=setFile(during.file,3);
  during.file.onchange();
  const read=oldReview();
  during.hide(true);during.hide(false);
  await fresh(during);
  delayed.finish();
  await read;
  await oldReview();
  assert.deepEqual(delayed.slices,[[0,16]]);
  assert(during.install.disabled);
  assert.deepEqual(during.log.requests,[...pair,...pair]);

  // Negative evidence is not discarded just because it is older.
  for(const veto of ["diagnostics","firmware","trial","release","slot","lock"]){
    const p=await page();
    await choose(p.file);
    p.hide(true);p.hide(false);p.hide(true);
    await p.reply("/firmware",{...firmware,release:veto==="release"?2:1,trial:veto==="trial"},
      veto==="firmware"?500:200);
    await p.reply("/diagnostics",veto==="slot"?changed:diagnostics,
      veto==="diagnostics"?500:veto==="lock"?401:200);
    assert.deepEqual(p.log.requests,pair);
    assert(!p.timers.size);
    p.hide(false);
    if(veto==="lock"){
      assert.deepEqual(p.log.redirects,["/"]);
      assert(p.get("prefs").hidden);
    } else {
      await p.reply("/diagnostics",diagnostics);
      if(veto==="trial"){
        assert.match(p.status(),/Trial in progress/);
        assert(p.save.disabled && !p.get("trial").hidden);
      } else if(veto==="slot" || veto==="release") retired(p);
      else {
        if(veto==="diagnostics") packageBlocked(p);
        else assert.match(p.status(),/Firmware information unavailable/);
        assert(!p.save.disabled);
      }
    }
    waiting(p);
    assert(!p.log.requests.includes("POST /firmware"));
  }

  for(const outcome of ["lost","complete"]){
    const p=await page();
    const finish=await holdSave(p);
    p.hide(true);
    edit(p,"brightness",30);
    await finish(outcome);
    p.hide(false);
    await fresh(p);
    if(outcome==="lost") unconfirmedSave(p);
    else {
      assert(!p.save.disabled);
      assert.match(p.get("result").textContent,/Later edits not saved/);
    }
    assert.deepEqual(p.log.requests,["POST /settings",...pair]);
  }

  for(const [code,body,receipt] of [[200,"Staged",/^Staged only/],[400,"Update rejected.",/^Not staged/],
      [0,null,/^Update outcome unknown/]]){
    const p=await page();
    await choose(p.file);
    p.log.confirm=true;
    p.install.onclick();
    p.hide(true);
    assert.equal(p.status(),"Uploading…");
    assert.match(p.get("connection").textContent,/paused during installation/);
    p.log.xhr.upload.onprogress({lengthComputable:true,loaded:256,total:256});
    p.hide(false);
    assert.match(p.status(),/Waiting for verification/);
    p.hide(true);
    p.log.xhr.finish(code,body);
    p.hide(false);
    assert.match(p.status(),receipt);
    assert.match(p.get("connection").textContent,/paused during installation/);
    assert(p.save.disabled && p.install.disabled && !p.timers.size);
    assert.deepEqual(p.log.requests,["POST /firmware"]);
  }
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

function edit(p,key,value,event="input"){
  const field=p.get(key);
  assert(!field.disabled);
  field.value=String(value);
  p.get("prefs")["on"+event]?.({target:field});
}

// Feed whole strings to the field. The fake DOM does not implement native
// editing, constraint validation or paste, so check the markup separately.
async function studioName(){
  const prefix="Orbit Observatory Room 1";
  assert.equal(prefix.length,24);
  const tail="&brightness=60&profile=0&theme=0&pack=0&view=2&volume=75"+
    "&eco=0&actuarius=1&inbox=1&planner=1&enabled=1023";
  const encoded=value=>"name="+value.replaceAll(" ","+")+tail;
  const tooLong=/Name too long.*24/;
  for(const mode of ["ota","lan","ap"]){
    const open=async()=>{
      const p=await page({mode,manual:mode!=="ota"});
      if(mode==="lan") await p.reply("/diagnostics",{...diagnostics,release:0,slot:"USB"});
      p.log.requests.length=0;
      return p;
    };
    for(const [suffix,correction] of [["0",prefix],["1","  Orbit_11-A  "]]){
      const p=await open();
      const name=p.get("name"),error=p.get("nameError");
      const intended=prefix+suffix;
      edit(p,"name",intended);
      assert.match(error.textContent,tooLong);
      for(const [input,why] of [[intended,tooLong],["",/Enter a name/],["   ",/Enter a name/],
          ["Orbit!",/character/],["Orbít",/character/],[intended,tooLong]]){
        edit(p,"name",input,"change");
        const rejected=p.submit();
        assert.deepEqual(p.log.requests,[]);
        await rejected;
        assert.equal(name.value,input);
        assert.equal(name.invalid,"true");
        assert.match(error.textContent,why);
        assert(!p.save.disabled);
      }
      assert.equal(name.focuses,6);
      edit(p,"name",correction);
      assert.equal(name.value,correction);
      assert.equal(name.invalid,"false");
      assert.equal(error.textContent,"");
      assert.deepEqual(p.log.requests,[]);
      const save=p.submit();
      assert.deepEqual(p.log.bodies,[encoded(correction)]);
      await p.reply("/settings",savedReply(mode));
      await save;
      assert.equal(p.get("result").textContent,mode==="ap"?"Saved. Reconnecting to Wi-Fi.":"Saved to device.");
      assert.equal(p.save.disabled,mode==="ap");
      assert.deepEqual(p.log.requests,["POST /settings"]);
    }

    const p=await open();
    edit(p,"name",prefix);
    const finish=await holdSave(p,mode);
    edit(p,"name",prefix+"1");
    assert.match(p.get("nameError").textContent,tooLong);
    assert.match(p.get("result").textContent,/Later edits not included/);
    await p.submit();
    await finish("complete");
    const receipt=p.get("result").textContent;
    assert.match(receipt,/Earlier choices saved\. Later edits not saved/);
    assert.equal(receipt.includes("Reconnecting"),mode==="ap");
    const invalid=p.submit();
    assert.deepEqual(p.log.bodies,[encoded(prefix)]);
    await invalid;
    assert.equal(p.get("name").value,prefix+"1");
    assert.equal(p.get("result").textContent,receipt);
    edit(p,"name",prefix);
    assert.equal(p.get("nameError").textContent,"");
    assert.equal(p.get("result").textContent,mode==="ap"?"Saved. Reconnecting to Wi-Fi.":"Saved to device.");
    assert.equal(p.save.disabled,mode==="ap");
    assert.deepEqual(p.log.requests,["POST /settings"]);
  }

  const direct=await page();
  direct.get("name").value=prefix+"0"; // no preceding input event
  const refused=direct.submit();
  assert.deepEqual(direct.log.requests,[]);
  await refused;
  assert.match(direct.get("nameError").textContent,tooLong);

  for(const trial of [true,false]){
    const p=await page({trial});
    if(!trial) await p.poll(changed);
    const prior=p.get("result").textContent,status=p.status();
    for(const value of [prefix+"1","Room 11"]){
      edit(p,"name",value);
      await p.submit();
      assert(p.save.disabled);
      assert.equal(p.get("result").textContent,prior);
      assert.equal(p.status(),status);
      assert.deepEqual(p.log.bodies,[]);
    }
  }
}

async function settingsReceipts(){
  const sent="name=Orbit+Room&brightness=80&profile=0&theme=0&pack=0&view=2&volume=75"+
    "&eco=0&actuarius=3&inbox=1&planner=1&enabled=1023";
  const unsaved=/Earlier choices saved\. Later edits not saved\./;
  for(const mode of ["ota","lan","ap"]) for(const when of ["same","pending","restored","after"]){
    const p=await page({mode,manual:mode!=="ota"});
    if(mode==="lan") await p.reply("/diagnostics",{...diagnostics,release:0,slot:"USB"});
    const {get,save,log}=p;
    const message=()=>get("result").textContent;
    const status=p.status();
    log.requests.length=0;
    edit(p,"brightness",80);
    edit(p,"actuarius",3);
    assert.equal(get("actuarius").options[get("actuarius").value].text,"Full");
    assert.equal(get("light").value,"80%");
    const pending=p.submit();
    assert(save.disabled);
    assert.deepEqual(log.bodies,[sent]);
    assert.equal(message(),"Saving…");
    const later=()=>{
      edit(p,"actuarius",0);
      assert.equal(get("actuarius").options[get("actuarius").value].text,"Off");
      assert.match(message(),when==="pending" ? /Later edits not included/ : unsaved);
      edit(p,"brightness",30);
      assert.equal(get("light").value,"30%");
    };
    if(when==="pending") later();
    if(when==="restored"){
      edit(p,"brightness",30);
      assert.match(message(),/Later edits not included/);
      edit(p,"brightness",80);
      assert.equal(message(),"Saving…");
    }
    await p.reply("/settings",savedReply(mode));
    await pending;
    const saved=mode==="ap"?"Saved. Reconnecting to Wi-Fi.":"Saved to device.";
    if(when!=="pending") assert.equal(message(),saved);
    if(when==="after") later();
    if(when==="pending" || when==="after"){
      assert.match(message(),unsaved);
      assert.equal(message().includes("Reconnecting to Wi-Fi."),mode==="ap");
      assert.equal(get("actuarius").value,"0");
      assert.equal(get("brightness").value,"30");
      edit(p,"brightness",80);
      assert.match(message(),unsaved);
      edit(p,"actuarius",3,"change");
      assert.equal(message(),saved); // exact submitted values again
    }
    assert.equal(save.disabled,mode==="ap");
    assert.equal(p.status(),status);
    assert.deepEqual(log.requests,["POST /settings"]);
    assert.deepEqual(log.bodies,[sent]);
  }

  // Model target handlers before bubbling to the form, input before change.
  const p=await page();
  const result=()=>p.get("result").textContent;
  const toggle=(index,on,expected)=>{
    const target=p.boxes[index-1];
    target.checked=on;
    for(const event of ["oninput","onchange"]){
      target[event]?.({target});
      p.get("prefs")[event]?.({target});
      assert.match(result(),expected);
    }
  };
  edit(p,"brightness",80);
  edit(p,"actuarius",3);
  const first=p.submit();
  toggle(1,false,/Later edits not included/); // mask only, home unchanged
  await p.reply("/settings","Saved.");
  await first;
  assert.match(result(),unsaved);
  assert.equal(p.get("enabled").value,1021);
  toggle(1,true,/^Saved to device\.$/);
  toggle(2,false,unsaved); // disabling the current home also selects Eyes
  assert.equal(p.get("view").selectedIndex,0);
  assert.equal(p.get("enabled").value,1019);
  toggle(2,true,unsaved); // mask restored but home is still Eyes
  toggle(2,false,unsaved);
  const second=p.submit(); // only a new deliberate Save submits those edits
  assert.deepEqual(p.log.bodies,[sent,sent.replace("view=2","view=0").replace("1023","1019")]);
  await p.reply("/settings","Saved.");
  await second;
  assert.equal(result(),"Saved to device.");
  assert.deepEqual(p.log.requests,["POST /settings","POST /settings"]);

  // Compare again at response time, not just when an input event arrives.
  const late=p.submit();
  p.get("name").value="Different";
  await p.reply("/settings","Saved.");
  await late;
  assert.match(result(),unsaved);
  edit(p,"name"," ");
  await p.submit();
  assert.equal(p.get("nameError").textContent,"Enter a name.");
  assert.match(result(),unsaved);
  edit(p,"name","Orbit Room");
  assert.equal(result(),"Saved to device.");
  assert.equal(p.log.bodies.length,3);
}

const invalidSettings="Invalid settings. Return to setup and check lengths and characters.";
const storageError="Storage error. Check the device before retrying.";
function unconfirmedSave(p){
  assert(p.save.disabled);
  const message=p.get("result").textContent;
  assert.match(message,/^Settings save unconfirmed\. Do not resend\./);
  assert.match(message,/settings in memory do not prove what was stored/i);
  assert.doesNotMatch(message,/USB|reload|failed|retry|reconnecting|saved|rejected/i);
}

// Deliver even the last expected byte without ending the response.
async function holdSave(p,mode="ota",code=200){
  const save=p.submit();
  let stream;
  await p.reply("/settings",new ReadableStream({start(c){stream=c;}}),code);
  assert(p.log.settingsResponse.bodyUsed && p.save.disabled);
  const bytes=new TextEncoder().encode(code===400?invalidSettings:savedReply(mode));
  stream.enqueue(bytes.slice(0,3));
  stream.enqueue(bytes.slice(3));
  await settle();
  assert.equal(p.get("result").textContent,"Saving…");
  return async outcome=>{
    if(outcome==="lost") stream.error(Error("Interrupted reply"));
    else {
      if(outcome==="extra") stream.enqueue(Uint8Array.of(10));
      stream.close();
    }
    await save;
  };
}

async function completeReceipts(){
  for(const mode of ["ota","lan","ap"]){
    const open=async()=>{
      const p=await page({mode,manual:mode!=="ota"});
      if(mode==="lan") await p.reply("/diagnostics",{...diagnostics,release:0,slot:"USB"});
      if(mode==="ota") await choose(p.file);
      p.log.requests.length=0;
      return p;
    };
    const uncertain=async p=>{
      edit(p,"brightness",30);
      unconfirmedSave(p);
      if(mode==="ota") assert(!p.install.disabled && !p.file.disabled);
      await p.submit();
      assert.deepEqual(p.log.requests,["POST /settings"]);
    };
    const expected=savedReply(mode);
    for(const [code,body] of [[400,""],[400,"Invalid settings."],[400,invalidSettings.slice(0,-1)],
        [400,"\uFEFF"+invalidSettings],[400,invalidSettings.replace("setup","Setup")],
        [400,expected],[400,storageError],[200,invalidSettings],[500,storageError],
        [500,invalidSettings],[422,invalidSettings],[503,new ReadableStream()]]){
      const p=await open();
      const save=p.submit();
      await p.reply("/settings",body,code);
      assert.equal(p.log.settingsResponse.bodyUsed,code===200 || code===400);
      await save;
      await uncertain(p);
    }
    for(const outcome of ["lost","extra","complete"]){
      const p=await open();
      const finish=await holdSave(p,mode,400);
      edit(p,"actuarius",0);
      assert.match(p.get("result").textContent,/Later edits not included/);
      await p.submit();
      assert.equal(p.log.bodies.length,1);
      await finish(outcome);
      if(outcome!=="complete"){
        await uncertain(p);
        continue;
      }
      assert(!p.save.disabled);
      assert.equal(p.get("actuarius").value,"0");
      const message=p.get("result").textContent;
      assert.match(message,/^Submitted settings rejected\. Review all current choices/);
      assert.doesNotMatch(message,/reconnect|USB|retry|saved/i);
      edit(p,"brightness",30);
      assert.equal(p.get("result").textContent,message);
      assert.deepEqual(p.log.requests,["POST /settings"]);
      const corrected=p.submit();
      const first=new URLSearchParams(initial).toString();
      assert.deepEqual(p.log.bodies,[first,first.replace("actuarius=1","actuarius=0")
        .replace("brightness=60","brightness=30")]);
      await p.reply("/settings",expected);
      await corrected;
      assert.equal(p.get("result").textContent,mode==="ap"?"Saved. Reconnecting to Wi-Fi.":"Saved to device.");
      assert.equal(p.save.disabled,mode==="ap");
      assert.deepEqual(p.log.requests,["POST /settings","POST /settings"]);
    }
    for(const [code,body] of [[201,expected],[204,null],[206,expected],[299,expected],
        [200,""],[200,"{}"],[200,expected.slice(0,-1)],[200,"\uFEFF"+expected],
        [200,expected.replace("S","s")],[200,savedReply(mode==="ap"?"lan":"ap")]]){
      const p=await open();
      const save=p.submit();
      await p.reply("/settings",body,code);
      await save;
      assert(p.log.settingsResponse.ok);
      await uncertain(p);
    }
    for(const outcome of ["complete","lost","extra"]){
      const p=await open();
      const finish=await holdSave(p,mode);
      edit(p,"actuarius",0);
      assert.match(p.get("result").textContent,/Later edits not included/);
      await finish(outcome);
      if(outcome!=="complete") await uncertain(p);
      else {
        const message=p.get("result").textContent;
        assert.match(message,/Earlier choices saved\. Later edits not saved\./);
        assert.equal(message.includes("Reconnecting"),mode==="ap");
        assert.equal(p.save.disabled,mode==="ap");
        assert.deepEqual(p.log.requests,["POST /settings"]);
      }
    }
  }

  for(const [mode,code] of [["ota",401],["lan",401],["ap",401],["ota",409]]){
    const p=await page({mode,manual:mode!=="ota"});
    const save=p.submit();
    await p.reply("/settings",new ReadableStream(),code); // never closes
    assert(!p.log.settingsResponse.bodyUsed);
    if(code===409) conflict(p);
    else if(mode==="ap") unconfirmedSave(p);
    else assert.deepEqual(p.log.redirects,["/"]);
    await save;
  }

  const states=["lock","retire","trial","upload"];
  for(const state of states) for(const code of [200,400]) for(const outcome of ["complete","lost"]){
    const p=await page({manual:state==="trial"});
    const finish=await holdSave(p,"ota",code);
    if(state==="lock") await p.poll({},401);
    if(state==="retire") await p.poll(changed);
    if(state==="trial") await p.reply("/firmware",{...firmware,trial:true});
    if(state==="upload"){
      await choose(p.file);
      p.log.confirm=true;
      p.install.onclick();
      p.log.xhr.finish(0,null); // separate unknown upload receipt
      assert.match(p.status(),/^Update outcome unknown/);
    }
    const before=p.status(),message=p.get("result").textContent;
    await finish(outcome);
    assert.equal(p.status(),before);
    assert(p.save.disabled);
    if(state==="lock" || state==="retire"){
      assert.equal(p.get("result").textContent,message);
      if(state==="lock") assert(p.get("prefs").hidden);
      else retired(p);
    } else {
      if(state==="trial") assert.match(before,/Trial in progress/);
      const result=p.get("result").textContent;
      if(outcome==="complete" && code===200) assert.equal(result,"Saved to device.");
      else if(outcome==="complete"){
        assert.match(result,/^Submitted settings rejected\./);
        assert.match(result,state==="upload"?/upload status under Firmware/:/trial/);
        assert.doesNotMatch(result,/Review all current choices|retry/i);
      } else if(state==="upload") assert.match(result,/unconfirmed.*Do not resend.*upload status under Firmware/);
      else unconfirmedSave(p);
    }
    await p.submit();
    assert.equal(p.log.bodies.length,1);
  }
}

async function overlappingSave(){
  for(const code of [200,400,409,500]){
    const p=await page();
    const earlier=p.submit();
    await p.poll(changed);
    await p.reply("/settings",code===200?"Saved.":"Error",code);
    await earlier;
    edit(p,"actuarius",0);
    await p.submit();
    retired(p);
    assert.deepEqual(p.log.requests,["POST /settings","GET /diagnostics"]);
  }
  const p=await page({manual:true});
  const earlier=p.submit();
  await p.reply("/firmware",{...firmware,trial:true});
  await p.reply("/settings","Saved.");
  await earlier;
  assert(p.save.disabled && !p.get("trial").hidden);
  assert.match(p.get("result").textContent,/Saved to device/);
  edit(p,"brightness",30);
  await p.submit();
  assert.match(p.get("result").textContent,/Later edits not saved/);
  assert.match(p.status(),/Trial in progress/);
  assert(p.save.disabled && p.log.bodies.length===1);
}

const transition="Firmware transition in progress.";
function conflict(p,issued=false){
  retired(p,issued);
  assert(!p.log.settingsResponse.bodyUsed);
  for(const id of ["connection","result"]){
    const text=p.get(id).textContent;
    assert.match(text,/settings conflict/i);
    assert.doesNotMatch(text,/USB|storage|trial|staged|device status changed/i);
  }
  if(!issued) assert.equal(p.status(),p.get("result").textContent);
}

async function saveConflict(){
  const pendingReports=await page({manual:true});
  const early=pendingReports.submit();
  await pendingReports.reply("/settings","Conflict",409);
  conflict(pendingReports);
  await early;
  await pendingReports.reply("/firmware",{},500);
  await pendingReports.reply("/diagnostics",diagnostics);
  conflict(pendingReports);
  for(const first of ["firmware","diagnostics"]) for(const trial of [false,true]){
    const p=await page({manual:true});
    const save=p.submit();
    const report=()=>p.reply("/firmware",{...firmware,trial});
    const stats=()=>p.reply("/diagnostics",diagnostics);
    await (first==="firmware"?report():stats());
    await p.reply("/settings",transition,409);
    conflict(p);
    await save;
    await (first==="firmware"?stats():report());
    await p.poll(diagnostics);
    await p.submit();
    conflict(p);
    assert(!p.file.onchange && !p.install.onclick);
    assert.deepEqual(p.log.requests,["GET /settings","GET /firmware","GET /diagnostics",
      "POST /settings","GET /diagnostics"]);
  }
  for(const pending of [false,true]){
    const p=await page();
    const click=p.install.onclick,change=p.file.onchange;
    const finish=await choose(p.file,2,pending);
    const save=p.submit();
    if(!pending) click(); // Cancel while Save is outstanding
    await p.reply("/settings",pending?"":transition,409);
    await save;
    conflict(p);
    if(pending) await finish();
    await p.poll(diagnostics);
    p.log.confirm=true;
    click(); // delayed attempt to confirm the same selection
    await change();
    await p.submit();
    conflict(p);
    assert.equal(p.log.prompts.length,pending?0:1);
    assert.deepEqual(p.log.requests,["POST /settings","GET /diagnostics"]);
  }
  const lost=await page();
  await choose(lost.file);
  const save=lost.submit();
  await lost.reply("/settings",null,0);
  await save;
  edit(lost,"brightness",30);
  unconfirmedSave(lost);
  assert(lost.save.disabled && !lost.install.disabled && !lost.file.disabled);
  await lost.poll({},500);
  packageBlocked(lost);
  assert(lost.save.disabled);
  unconfirmedSave(lost);
}

async function saveDuringUpload(){
  const saveBody={200:"Saved.",400:invalidSettings,409:transition,500:storageError};
  for(const saveCode of [200,400,409,500,0]) for(const when of ["sending","verifying","finished"])
    for(const [code,body,receipt] of [
      [200,"Staged",/^Staged only/],[400,"Update rejected.",/^Not staged/],
      [200,"\uFEFFStaged",/^Update outcome unknown\. Do not resend/],
      [0,"",/^Update outcome unknown\. Do not resend/],[409,transition,/^Update outcome unknown\. Do not resend/]
    ]){
      const p=await page();
      await choose(p.file);
      const save=p.submit();
      p.log.confirm=true;
      p.install.onclick(); // no exclusion before a conflict is observed
      const xhr=p.log.xhr;
      const progress=()=>xhr.upload.onprogress({lengthComputable:true,loaded:256,total:256});
      const finish=()=>xhr.finish(code,body);
      if(when!=="sending") progress();
      if(when==="finished") finish();
      const before=p.status();
      edit(p,"brightness",30);
      await p.reply("/settings",saveBody[saveCode],saveCode);
      await save;
      edit(p,"actuarius",0);
      assert.equal(p.status(),before);
      if(saveCode===409) conflict(p,true);
      else if(saveCode===200) assert.match(p.get("result").textContent,/Later edits not saved/);
      else if(saveCode===400) assert.match(p.get("result").textContent,/rejected.*upload status under Firmware/);
      else assert.match(p.get("result").textContent,/unconfirmed.*Do not resend.*upload status under Firmware/);
      if(when==="sending") progress();
      if(when!=="finished"){
        assert.match(p.status(),/Waiting for verification/);
        finish();
      }
      assert.match(p.status(),receipt);
      assert(p.save.disabled && p.file.disabled && p.install.disabled);
      p.install.onclick();
      await p.submit();
      assert.deepEqual(p.log.requests,["POST /settings","POST /firmware"]);
    }
}

async function issuedUpload(){
  for(const failed of [false,true]) for(const late of [false,true]) for(const [code,body,receipt] of [
    [200,"Staged",/^Staged only/],[400,"Update rejected.",/^Not staged/],
    [0,"",/^Update outcome unknown\. Do not resend/],[409,"Conflict",/^Update outcome unknown\. Do not resend/]
  ]){
    const p=await page();
    await choose(p.file);
    p.tick(); // poll issued before installation paused polling
    p.log.confirm=true;
    p.install.onclick();
    const xhr=p.log.xhr;
    const report=async()=>{
      await p.reply("/diagnostics",changed,failed?500:200);
      if(!failed) return retired(p,true);
      assert.match(p.get("connection").textContent,/paused/);
      assert(!p.timers.size && p.install.disabled && p.file.disabled && p.save.disabled);
    };
    if(!late){
      await report();
      assert.equal(p.status(),"Uploading…");
    }
    xhr.finish(code,body);
    const text=p.status();
    assert.match(text,receipt);
    if(late) await report();
    if(!failed) retired(p,true);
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
    await p.reply("/settings",code===200?"Saved.":"Error",code);
    await earlier;
    await p.reply("/diagnostics",diagnostics,code);
    assert(p.save.disabled && !p.timers.size);
    assert.doesNotMatch(p.get("result").textContent,/Saving…|retry/i);
    assert.match(p.get("connection").textContent,/paused/);
  }
}

async function controls(){
  for(const mode of ["ap","lan"]){
    const other=await page({mode,manual:true});
    const rejected=other.submit();
    await other.reply("/settings",transition,409);
    await rejected;
    edit(other,"brightness",30);
    assert(other.get("firmware").hidden);
    unconfirmedSave(other);
    const p=await page({mode,manual:true});
    if(mode==="lan"){
      await p.reply("/diagnostics",{...diagnostics,release:0,slot:"USB"});
      assert.equal(p.get("version").textContent,"LAN");
    }
    assert(p.get("firmware").hidden);
    const save=p.submit();
    await p.reply("/settings",savedReply(mode));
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
  for(const issued of [false,true]){
    const q=await page();
    await choose(q.file);
    const save=q.submit();
    if(issued){q.log.confirm=true;q.install.onclick();}
    else await q.poll(changed); // even retirement must not mask 401
    await q.reply("/settings","Pair this browser.",401);
    assert(!q.log.settingsResponse.bodyUsed);
    await save;
    const hidden=q.get("result").textContent;
    edit(q,"brightness",30);
    assert.equal(q.get("result").textContent,hidden);
    assert.deepEqual(q.log.redirects,["/"]);
    assert(q.get("prefs").hidden && q.get("firmware").hidden);
  }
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
  await packageReads();
  console.log("PASS: replacement package previews, failed and stale header reads, prompt replacement");
  await upload(400,"Update rejected.",/^Not staged\. Upload rejected or interrupted/);
  await upload(200,"Staged",/^Staged only.*Boot, trial completion and screen operation are not confirmed.*release, slot and trial/);
  await upload(401,"Update rejected.");
  await binaryReceipts();
  for(const [code,body] of [[0,""],[201,"Staged"],[206,"Staged"],[400,""],[400,"Update rejected.\n"],[400,"Staged"],
    [409,"Conflict"],[500,"Update rejected."],[200,"Update rejected."],[200,"Staged\n"]])
    await upload(code,body,/^Update outcome unknown.*release, slot and trial/);
  console.log("PASS: embedded Studio fallback warnings, Cancel, exact receipts, uncertainty, lock and trial");
  await reviews();
  await diagnosticsGaps();
  console.log("PASS: observed diagnostics gaps block package review only, including late reports and previews");
  await visibilityGaps();
  console.log("PASS: visibility gaps, fresh visible reports and explicit package review, stale vetoes and receipts");
  await studioName();
  console.log("PASS: Studio Name markup and inert field validation, manual correction and late receipts");
  await settingsReceipts();
  console.log("PASS: serialized settings receipts, later edits, app mask and home selection");
  await completeReceipts();
  console.log("PASS: exact Save and rejection replies, deliberate correction, uncertainty and late states");
  await overlappingSave();
  await saveConflict();
  await saveDuringUpload();
  console.log("PASS: OTA Save conflicts, delayed reports and selections, loss and issued upload receipts");
  await issuedUpload();
  await controls();
  console.log("PASS: OTA observations, queued headers and actions, Save, late diagnostics, receipts, LAN/AP and lock");
}
check().catch(error=>{console.error(error);process.exitCode=1;});
