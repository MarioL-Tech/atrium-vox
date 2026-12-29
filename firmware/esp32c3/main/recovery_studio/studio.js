"use strict";
const $=id=>document.getElementById(id);
const form=$("prefs"), fields=form.elements;
const lan=location.protocol==="https:";
let pollTimer, paired=false, updating=false;
let ota=null, settingsReview=null;
const headers=()=>lan ? {"X-Vox-Client":"Studio"} : {};
const credentials=()=>paired ? "same-origin" : "omit";
let invitationTimer, generation=0;
function conceal(){
  ++generation;
  clearInterval(invitationTimer);
  $("pass").hidden=true;
  $("invite").hidden=false;
  $("invite").disabled=false;
  for(const id of ["proof","address","cert","inviteStatus"]) $(id).textContent="";
}
async function inviteBrowser(){
  if(updating || form.hidden || !paired || !confirm("Give another browser full Studio access?")) return;
  conceal();
  const request=generation, end=Date.now()+120000;
  $("invite").disabled=true;
  try {
    const response=await session("invite");
    if(response.status===401) return lock();
    if(!response.ok) throw Error();
    const data=await response.json();
    if(request!==generation || document.hidden || form.hidden) return;
    if(!/^[a-f0-9]{10}$/.test(data.code) || !/^[A-F0-9]{64}$/.test(data.pin) ||
       !/^[0-9.]{7,15}$/.test(data.ip)) throw Error();
    $("address").textContent="https://"+data.ip+"/";
    $("cert").textContent=data.pin.match(/../g).join(":");
    $("proof").textContent=data.code.toUpperCase();
    $("pass").hidden=false;
    $("invite").hidden=true;
    const tick=()=>{
      const left=Math.ceil((end-Date.now())/1000);
      if(left<=0) return conceal();
      $("inviteStatus").textContent="Valid once · up to "+left+" seconds";
    };
    invitationTimer=setInterval(tick,1000);
    tick();
  } catch {
    if(request!==generation) return;
    conceal();
    $("inviteStatus").textContent="Could not create a code. Check Wi-Fi and try again.";
  }
}
function clearView(){
  settingsReview=null;
  conceal();
  $("sharing").hidden=true;
  clearTimeout(pollTimer);
  $("code").value="";
  form.hidden=$("firmware").hidden=$("diagnostics").hidden=$("lock").hidden=true;
}
function lock(){
  clearView();
  location.replace("/");
}
async function session(value){
  return fetch("/session",{method:"POST",headers:{...headers(),"X-Vox-Pair":value},
    credentials:"same-origin",redirect:"error",cache:"no-store"});
}
// Conflicts and observed failures outlive visibility changes. A hide alone
// invalidates package approval, not the file picker or the settings review.
const checkUpload="Check the upload status under Firmware before reloading Studio.";
const packageGap="Diagnostics were interrupted. Reload Studio to review firmware before choosing a package.";
let visibilityEpoch=0,paused=false,polling=false;
function suspendPackage(){
  ota.ready=false;
  ota.candidate=null;
  $("install").disabled=true;
  $("reviewPackage").hidden=$("reviewPackage").disabled=true;
}
function discardPackage(){
  suspendPackage();
  $("package").value="";
  $("package").disabled=true;
}
function retireFirmware(reason="Device status changed."){
  settingsReview=null;
  ota.retired=true;
  discardPackage();
  form.querySelector("button").disabled=true;
  $("trial").hidden=$("stats").hidden=true;
  $("firmware").hidden=false;
  $("release").textContent="Firmware · reload required";
  const message=reason+" "+(updating?checkUpload:"Reload Studio to review firmware and settings.");
  $("connection").textContent=$("result").textContent=message;
  // An issued upload has its own progress and receipt, even on a lost reply.
  if(!updating) $("updateStatus").textContent=message;
}
function reconcileFirmware(){
  const {info,last}=ota;
  if(!info || !last || ota.retired) return;
  if(info.release!==last.release) return retireFirmware();
  if(ota.infoEpoch!==visibilityEpoch || ota.sampleEpoch!==visibilityEpoch || !visible()) return;
  if(!info.trial && !ota.ready && !ota.packageBlocked){
    ota.ready=true;
    offerPackage(info,visibilityEpoch);
  }
}
function observeDevice(data,requested){
  if(ota.retired) return;
  const last=ota.last;
  if(!Number.isInteger(data?.release) || data.release<1 || data.release>999999999 ||
     !["A","B"].includes(data.slot) || !Number.isSafeInteger(data.uptime) || data.uptime<0 ||
     (last && (data.release!==last.release || data.slot!==last.slot || data.uptime<last.uptime)))
    return retireFirmware();
  ota.last=data;
  ota.sampleEpoch=requested;
  reconcileFirmware();
}
function showDiagnostics(data,requested){
  if(ota) observeDevice(data,requested);
  if(updating || ota?.retired || requested!==visibilityEpoch || !visible()) return;
  const s=data.uptime;
  $("version").textContent=data.release ? data.release+" · slot "+data.slot : "LAN";
  $("uptime").textContent=Math.floor(s/3600)+"h "+Math.floor(s/60%60)+"m "+s%60+"s";
  $("signal").textContent=data.rssi ? data.rssi+" dBm" : "Unavailable";
  for(const field of ["free","minimum","largest"])
    $(field).textContent=(data[field]/1024).toFixed(1)+" KiB";
  $("connection").textContent="Live · refreshed every 5 seconds";
  $("stats").style.opacity="1";
}
function diagnosticsUnavailable(){
  if(form.hidden || updating || ota?.retired) return;
  $("connection").textContent="No fresh data · retrying";
  $("stats").style.opacity=".45";
  // Keep the last sample for detecting conflicts, not for granting a
  // package review, even if the first firmware report is still pending.
  if(ota?.last && !ota.info?.trial){
    ota.packageBlocked=true;
    discardPackage();
    $("firmware").hidden=false;
    $("updateStatus").textContent=packageGap;
  }
}
function visible(){
  // A guard may observe the hidden document before its event is handled.
  if(document.hidden && !paused) visibilityChanged();
  return !document.hidden && !paused;
}
async function diagnostics(){
  if(form.hidden || updating || polling || !visible()) return;
  const requested=visibilityEpoch;
  polling=true;
  try {
    const response=await fetch("/diagnostics",{headers:headers(),credentials:credentials(),
      cache:"no-store",redirect:"error",signal:AbortSignal.timeout(6000)});
    if(response.status===401) return lock();
    if(!response.ok) throw Error();
    const data=await response.json();
    if(!form.hidden) showDiagnostics(data,requested);
  } catch {
    diagnosticsUnavailable();
  } finally {
    polling=false;
    if(!form.hidden && !updating && visible()){
      if(requested!==visibilityEpoch) diagnostics();
      else pollTimer=setTimeout(()=>{if(requested===visibilityEpoch) diagnostics();},5000);
    }
  }
}
function visibilityChanged(){
  if(document.hidden) conceal();
  if(form.hidden || updating || paused===document.hidden) return;
  paused=document.hidden;
  if(paused){
    ++visibilityEpoch;
    clearTimeout(pollTimer);
    if(!ota?.retired){
      $("connection").textContent="Diagnostics paused";
      $("stats").style.opacity=".45";
    }
    if(ota && !ota.retired && !ota.packageBlocked && !ota.info?.trial){
      suspendPackage();
      $("updateStatus").textContent="Package review paused.";
    }
  } else {
    if(!ota?.retired) $("connection").textContent="Refreshing diagnostics…";
    if(ota) firmware();
    diagnostics();
  }
}
if(lan) {
  $("invite").onclick=inviteBrowser;
  $("hide").onclick=conceal;
  $("sharing").ontoggle=()=>{if(!$("sharing").open) conceal();};
  document.addEventListener("visibilitychange",visibilityChanged);
  $("network").textContent="Local Wi-Fi · HTTPS";
  $("lock").onclick=async()=>{
    if(!paired) return lock();
    clearView();
    $("loading").hidden=false;
    $("loading").textContent="Removing browser…";
    try {
      if(!(await session("forget")).ok) throw Error();
      lock();
    } catch {
      $("loading").textContent="Could not confirm removal. Retry, or disable LAN via USB on the device.";
      $("lock").hidden=false;
    }
  };
  window.addEventListener("pagehide",clearView);
  window.addEventListener("pageshow",e=>{if(e.persisted) lock();});
}
const access=["Off","Expressions","Apps","Full"];
const options={
  profile:["Playful","Calm","Professional","Mischievous"],
  theme:["Lagoon","Iris","Honey"],pack:["Classic","Quiet","Orbit"],
  view:["Eyes","Digital","Analog","Breathing","Nightstand","Planetarium","Monitor","Visualizer","Dreams","Pixel art"],
  eco:["Off","On"],actuarius:access,inbox:access,planner:access
};
for(const [key,values] of Object.entries(options))
  values.forEach((value,i)=>fields[key].add(new Option(value,String(i))));
function preview(){
  $("face").style.color=["#56edda","#9987ff","#ffc067"][fields.theme.value];
  $("face").style.opacity=fields.brightness.value/100;
  $("light").value=fields.brightness.value+"%";
  $("level").value=fields.volume.value+"%";
}
// Compare the complete ASCII body before text decoding can strip a BOM
// or turn a different encoding into the same receipt.
function exactReceipt(buffer,expected){
  if(!buffer) return false;
  const bytes=new Uint8Array(buffer);
  return bytes.length===expected.length && bytes.every((b,i)=>b===expected.charCodeAt(i));
}
function checkName(){
  const value=fields.name.value;
  const error=value.length>24 ? "Name too long. Shorten it to 24 characters or fewer." :
    /[^a-zA-Z0-9 _-]/.test(value) ? "Name contains a character not listed above." :
    /^ *$/.test(value) ? "Enter a name." : "";
  fields.name.setAttribute("aria-invalid",String(!!error));
  if($("nameError").textContent!==error) $("nameError").textContent=error;
  return !error;
}
const settingsBody=()=>new URLSearchParams(new FormData(form)).toString();
function showSettingsReview(validName=checkName()){
  if(!settingsReview || form.hidden || ota?.retired) return;
  const same=validName && settingsReview.body===settingsBody();
  if(!settingsReview.saved){
    $("result").textContent=same ? "Saving…" : "Saving earlier choices. Later edits not included.";
    return;
  }
  const receipt=same ? (lan ? "Saved to device." : "Saved.") : "Earlier choices saved. Later edits not saved.";
  $("result").textContent=receipt+(lan ? "" : " Reconnecting to Wi-Fi.");
}
form.oninput=form.onchange=()=>{
  preview();
  showSettingsReview();
};
function canSave(){
  return !form.hidden && !updating && !ota?.retired && !ota?.info?.trial;
}
form.onsubmit=async event=>{
  event.preventDefault();
  const button=form.querySelector("button");
  if(button.disabled || !canSave()) return;
  if(!checkName()){
    showSettingsReview(false);
    fields.name.focus();
    return;
  }
  settingsReview=null;
  button.disabled=true;
  $("result").textContent="Saving…";
  const review={body:null,saved:false};
  settingsReview=review;
  const current=()=>settingsReview===review && !form.hidden && !ota?.retired;
  const unconfirmed=()=>{
    if(!current()) return;
    settingsReview=null;
    $("result").textContent="Settings save unconfirmed. Do not resend. "+(updating ? checkUpload :
      "Current settings in memory do not prove what was stored.");
  };
  try {
    review.body=settingsBody();
    const response=await fetch("/settings",{method:"POST",
      headers:{...headers(),"Content-Type":"application/x-www-form-urlencoded"},
      redirect:"error",credentials:credentials(),body:review.body});
    if(lan && response.status===401) return lock();
    if(!current()) return;
    // The conflict alone invalidates this review, even before the first
    // firmware report. It does not identify a trial or an upload outcome.
    if(ota && response.status===409) return retireFirmware("Settings conflict.");
    // Match the pre-write rejection by status and body, not status alone.
    // A storage error can follow a write even if the RAM copy is unchanged.
    const rejected=response.status===400;
    if(!rejected && response.status!==200) return unconfirmed();
    const expected=rejected ? "Invalid settings. Return to setup and check lengths and characters." :
      lan ? "Saved." : "Saved. The device will reconnect to Wi-Fi.";
    const receipt=await response.arrayBuffer();
    if(!current()) return;
    if(!exactReceipt(receipt,expected)) return unconfirmed();
    if(rejected){
      settingsReview=null;
      $("result").textContent="Submitted settings rejected. "+(updating ? checkUpload :
        ota?.info?.trial ? "Save unavailable during trial." :
        "Review all current choices, including later edits, before saving again.");
      if(canSave()) button.disabled=false;
      return;
    }
    review.saved=true;
    showSettingsReview();
    if(lan && canSave()) button.disabled=false;
  } catch {
    unconfirmed();
  }
};
async function load(){
  const response=await fetch("/settings",{cache:"no-store",headers:headers(),
    redirect:"error",credentials:credentials()});
  if(!response.ok) throw Error();
  const data=await response.json();
  for(const [key,value] of Object.entries(data)) fields[key].value=value;
  for(let i=1;i<options.view.length;i++) {
    const label=document.createElement("label");
    const box=document.createElement("input");
    box.type="checkbox";
    box.checked=!!(data.enabled&(1<<i));
    const sync=()=>{
      fields.view.options[i].disabled=!box.checked;
      if(!box.checked && fields.view.selectedIndex===i) fields.view.selectedIndex=0;
      fields.enabled.value=box.checked ? Number(fields.enabled.value)|(1<<i) :
        Number(fields.enabled.value)&~(1<<i);
    };
    // Both events bubble to the receipt check. Sync the submitted fields first.
    box.oninput=box.onchange=sync;
    sync();
    label.append(options.view[i],box);
    $("apps").append(label);
  }
  preview();
  $("loading").hidden=true;
  if(lan) {
    $("login").hidden=true;
    $("lock").hidden=false;
    $("sharing").hidden=false;
    $("result").textContent="Changes apply after saving.";
    if(response.headers.get("X-Vox-OTA")==="1" && !ota){
      ota={};
      $("package").disabled=true;
    }
  }
  form.hidden=false;
  if(lan) {
    $("diagnostics").hidden=false;
    if(document.hidden) return visibilityChanged();
    if(ota) firmware();
    diagnostics();
  }
}
async function firmware(){
  if(form.hidden || updating || !visible() ||
     ota.retired || ota.packageBlocked || ota.info?.trial) return;
  const requested=visibilityEpoch;
  if(requested) $("updateStatus").textContent="Checking firmware and diagnostics…";
  if(ota.reading) return;
  ota.reading=true;
  try {
    const response=await fetch("/firmware",{cache:"no-store",headers:headers(),
      redirect:"error",credentials:credentials(),signal:AbortSignal.timeout(6000)});
    if(response.status===401) return lock();
    if(!response.ok) throw Error();
    const info=await response.json();
    if(form.hidden || ota.retired) return;
    if(!Number.isInteger(info?.release) || info.release<1 || info.release>999999999 ||
       typeof info.trial!=="boolean" || !Number.isSafeInteger(info.max) || info.max<240 ||
       (ota.info && info.release!==ota.info.release)) return retireFirmware();
    ota.info=info;
    ota.infoEpoch=requested;
    $("release").textContent="Firmware · release "+info.release;
    $("firmware").hidden=false;
    $("trial").hidden=!info.trial;
    if(info.trial){
      discardPackage();
      form.querySelector("button").disabled=true;
      $("updateStatus").textContent="Trial in progress. Reload in 20 seconds to check status.";
    } else if(!ota.packageBlocked && requested===visibilityEpoch)
      $("updateStatus").textContent="Waiting for device status…";
    reconcileFirmware();
  } catch {
    if(form.hidden || ota.retired || ota.packageBlocked) return;
    ota.packageBlocked=true;
    discardPackage();
    $("firmware").hidden=false;
    $("updateStatus").textContent="Firmware information unavailable. Reload to retry.";
  } finally {
    ota.reading=false;
    // At most one request per endpoint. An older response can still veto
    // the review, but cannot supply either half of the new visible pair.
    if(requested!==visibilityEpoch) firmware();
  }
}
function offerPackage(info,requested){
  const status=$("updateStatus"),file=$("package"),install=$("install"),bar=$("progress");
  const review=$("reviewPackage");
  const active=()=>paired && !form.hidden && !updating && visible() && requested===visibilityEpoch &&
    ota.ready && !ota.retired && !ota.packageBlocked;
  file.disabled=false;
  let selection=0;
  const read=async()=>{
    if(!active() || (requested && review.disabled)) return;
    const attempt=++selection;
    install.disabled=true;
    ota.candidate=null;
    const item=file.files[0];
    if(!item || !/\.vox$/i.test(item.name) || item.size<240 || item.size>info.max){
      status.textContent="Choose a signed .vox package that fits this board.";
      return;
    }
    review.disabled=true;
    status.textContent="Reading package header…";
    let header;
    try {
      header=new DataView(await item.slice(0,16).arrayBuffer());
    } catch {
      header=null;
    }
    if(!active() || attempt!==selection || item!==file.files[0]) return;
    if(requested) review.disabled=false;
    if(header?.byteLength!==16){
      status.textContent="Could not read the package header. Nothing uploaded.";
      return;
    }
    const version=header.getUint32(12,true);
    if(new TextDecoder().decode(header.buffer.slice(0,8))!=="VOXOTA01" ||
       header.getUint32(8,true)!==item.size-128 || version<=info.release || version>999999999){
      status.textContent="Invalid package or not a newer release.";
      return;
    }
    ota.candidate={item,version};
    status.textContent="Release "+version+" · "+item.size+" bytes. The device will verify the signature.";
    install.disabled=false;
  };
  if(requested){
    // A file chooser may itself hide Studio. Keep the File as input only.
    const changed=()=>{
      if(!active()) return;
      ++selection;
      ota.candidate=null;
      install.disabled=true;
      review.disabled=!file.files[0];
      status.textContent=review.disabled ? "Choose a package, then select Review package." :
        "Check the selected file, then select Review package.";
    };
    review.hidden=false;
    review.onclick=read;
    file.onchange=changed;
    changed();
  } else {
    status.textContent="";
    file.onchange=read;
  }
  install.onclick=()=>{
    const candidate=ota.candidate;
    if(!active() || !candidate || install.disabled || candidate.item!==file.files[0] ||
       !confirm("Uploading may erase the previous fallback firmware even if the update fails.\n\n"+
         "Install release "+candidate.version+" and restart Vox?") ||
       !active() || candidate!==ota.candidate || candidate.item!==file.files[0]) return;
    ota.candidate=null;
    review.disabled=install.disabled=file.disabled=form.querySelector("button").disabled=true;
    updating=true;
    conceal();
    $("sharing").hidden=true;
    clearTimeout(pollTimer);
    $("connection").textContent="Updates paused during installation";
    const xhr=new XMLHttpRequest();
    xhr.open("POST","/firmware");
    xhr.responseType="arraybuffer";
    xhr.timeout=130000;
    for(const [name,value] of Object.entries(headers())) xhr.setRequestHeader(name,value);
    xhr.setRequestHeader("Content-Type","application/octet-stream");
    bar.hidden=false;
    status.textContent="Uploading…";
    xhr.upload.onprogress=e=>{
      if(e.lengthComputable) bar.value=Math.floor(100*e.loaded/e.total);
      if(bar.value===100) status.textContent="Upload sent. Waiting for verification…";
    };
    xhr.onloadend=()=>{
      if(xhr.status===401) return lock();
      status.textContent=xhr.status===200 && exactReceipt(xhr.response,"Staged") ?
        "Staged only. Boot, trial completion and screen operation are not confirmed. "+
        "After restart, reload and check the release, slot and trial status." :
        xhr.status===400 && exactReceipt(xhr.response,"Update rejected.") ?
        "Not staged. Upload rejected or interrupted. The previous fallback may be lost. "+
        "Do not resend. Check recovery options first." :
        "Update outcome unknown. Do not resend. The previous fallback may be lost. "+
        "Reload and check the running release, slot and trial status.";
    };
    xhr.send(candidate.item);
  };
}
async function usbCode(){
  const port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
  await port.open({baudRate:115200});
  let reader,timer;
  try {
    const value=Array.from(crypto.getRandomValues(new Uint8Array(16)),
      b=>b.toString(16).padStart(2,"0")).join("");
    const writer=port.writable.getWriter();
    try { await writer.write(new TextEncoder().encode("VOXP:"+value+"\n")); }
    finally { writer.releaseLock(); }
    reader=port.readable.getReader();
    timer=setTimeout(()=>reader.cancel().catch(()=>{}),8000);
    let text="";
    for(;;) {
      const chunk=await reader.read();
      if(chunk.done) throw Error();
      text=(text+new TextDecoder().decode(chunk.value)).slice(-384);
      if(text.includes("VOX:PAIR:"+value.slice(10)+":")) return value.slice(0,10);
      if(/VOX:(ERROR|OFFLINE|UNSUPPORTED)/.test(text)) throw Error();
    }
  } finally {
    clearTimeout(timer);
    if(reader) reader.releaseLock();
    await port.close().catch(()=>{});
  }
}
async function pair(direct){
  $("usb").disabled=$("redeem").disabled=true;
  $("loading").textContent="Pairing…";
  try {
    const value=direct ? await usbCode() : $("code").value.trim().toLowerCase();
    $("code").value="";
    if(!/^[a-f0-9]{10}$/.test(value) || !(await session(value)).ok) throw Error();
    paired=true;
    await load();
  } catch {
    paired=false;
    $("loading").textContent="Pairing failed. Check USB, cookies and the two-minute code, then try again.";
  } finally {
    $("usb").disabled=$("redeem").disabled=false;
  }
}
// URL.hostname is browser-normalized. Firmware checks the exact station IP.
const privateIp=/^(?:10\.\d+|192\.168|172\.(?:1[6-9]|2\d|3[01]))\.\d+\.\d+$/.test(location.hostname);
if(lan && !location.port && (location.hostname==="vox.local" || privateIp)) {
  $("usb").hidden=!navigator.serial;
  $("usb").onclick=()=>pair(true);
  $("redeem").onclick=()=>pair(false);
  paired=true;
  load().catch(()=>{
    paired=false;
    $("login").hidden=false;
    $("loading").textContent="Studio locked";
  });
} else if(!lan) {
  load().catch(()=>{$("loading").textContent="Could not read settings. Check the setup network.";});
} else $("loading").textContent="Use https://vox.local/";
