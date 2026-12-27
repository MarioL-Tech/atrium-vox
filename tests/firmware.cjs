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

async function page(trial=false) {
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
  const log={confirm:false,requests:[],redirects:[]};
  const data={
    "/settings":{enabled:1},
    "/firmware":{release:1,trial,max:4096},
    "/diagnostics":{release:1,slot:"A",uptime:2,free:1,minimum:1,largest:1}
  };
  studio.runInNewContext({
    document:{getElementById:get,createElement:()=>({append(){}}),addEventListener(){}},
    window:{addEventListener(){}},navigator:{},Option:class{},TextDecoder,
    location:{protocol:"https:",hostname:"vox.local",replace:url=>log.redirects.push(url)},
    confirm(message){assert.match(message,warning);return log.confirm;},
    clearInterval(){},clearTimeout(){},setTimeout(){},AbortSignal:{timeout(){}},
    async fetch(path,options){
      log.requests.push((options.method || "GET")+" "+path);
      return {ok:true,headers:{get:()=>"1"},json:async()=>data[path]};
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
  await new Promise(setImmediate);
  assert.deepEqual(log.requests,["GET /settings","GET /firmware","GET /diagnostics"]);
  assert(!get("firmware").hidden && !get("diagnostics").hidden);
  assert.equal(get("trial").hidden,!trial);
  assert.equal(file.disabled,trial);
  assert.equal(save.disabled,trial);
  assert(install.disabled);
  log.requests.length=0;
  return {get,log,file,install,status:()=>get("updateStatus").textContent};
}

async function upload(code,body,expected) {
  const {get,log,file,install,status}=await page();
  // Only the 16-byte browser preview, never a firmware image or signature.
  const header=new ArrayBuffer(16);
  new Uint8Array(header).set(Buffer.from("VOXOTA01"));
  new DataView(header).setUint32(8,128,true);
  new DataView(header).setUint32(12,2,true);
  file.files=[{name:"sample.vox",size:256,slice:()=>({arrayBuffer:async()=>header})}];
  await file.onchange();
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

async function check(){
  const trial=await page(true);
  assert.match(trial.status(),/Trial in progress/);
  assert(!trial.file.onchange && !trial.install.onclick);
  await upload(400,"Update rejected.",/^Not staged\. Upload rejected or interrupted/);
  await upload(200,"Staged",/^Staged only.*Boot, trial completion and screen operation are not confirmed.*release, slot and trial/);
  await upload(401,"Update rejected.");
  for(const [code,body] of [[0,""],[400,""],[400,"Update rejected.\n"],[400,"Staged"],
    [409,"Conflict"],[500,"Update rejected."],[200,"Update rejected."],[200,"Staged\n"]])
    await upload(code,body,/^Update outcome unknown.*release, slot and trial/);
  console.log("PASS: embedded Studio fallback warnings, Cancel, exact receipts, uncertainty, lock and trial");
}
check().catch(error=>{console.error(error);process.exitCode=1;});
