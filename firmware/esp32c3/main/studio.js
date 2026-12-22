"use strict";
const $=id=>document.getElementById(id);
const form=$("prefs"), fields=form.elements;
const lan=location.protocol==="https:";
let owner="";
let lockTimer;
const headers=()=>lan ? {Authorization:"Bearer "+owner} : {};
function lock(){
  owner="";
  $("owner").value="";
  form.hidden=true;
  location.replace("/");
}
if(lan) {
  $("network").textContent="Local Wi-Fi · HTTPS";
  $("lock").onclick=lock;
  window.addEventListener("pagehide",()=>{owner="";$("owner").value="";form.hidden=true;$("firmware").hidden=true;});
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
form.oninput=preview;
form.onsubmit=async event=>{
  event.preventDefault();
  const button=form.querySelector("button");
  if(button.disabled) return;
  if(!fields.name.value.trim()) { $("result").textContent="Enter a name."; return; }
  button.disabled=true;
  $("result").textContent="Saving…";
  try {
    const response=await fetch("/settings",{method:"POST",
      headers:{...headers(),"Content-Type":"application/x-www-form-urlencoded"},
      redirect:"error",credentials:"omit",
      body:new URLSearchParams(new FormData(form)).toString()});
    if(response.ok) {
      $("result").textContent=lan ? "Saved to device." : "Saved. Reconnecting to Wi-Fi.";
      if(lan) button.disabled=false;
      return;
    }
    if(lan && response.status===401) return lock();
    $("result").textContent=response.status===400 ? "Check settings and retry." : "Storage error. Check USB.";
    button.disabled=false;
  } catch {
    $("result").textContent=lan ? "Connection lost. Reload to check your settings." :
      "Connection closed. Check USB to confirm whether settings were saved.";
  }
};
async function load(){
  const response=await fetch("/settings",{cache:"no-store",headers:headers(),
    redirect:"error",credentials:"omit"});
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
    box.onchange=sync;
    sync();
    label.append(options.view[i],box);
    $("apps").append(label);
  }
  preview();
  $("loading").hidden=true;
  if(lan) {
    $("login").hidden=true;
    $("lock").hidden=false;
    $("result").textContent="Changes apply after saving.";
    lockTimer=setTimeout(lock,10*60*1000);
    if(response.headers.get("X-Vox-OTA")==="1") firmware().catch(()=>{
      $("firmware").hidden=false;
      $("updateStatus").textContent="Firmware information unavailable. Reload to retry.";
    });
  }
  form.hidden=false;
}
async function firmware(){
  const response=await fetch("/firmware",{cache:"no-store",headers:headers(),
    redirect:"error",credentials:"omit"});
  if(!response.ok) throw Error();
  const info=await response.json();
  const status=$("updateStatus"),file=$("package"),install=$("install"),bar=$("progress");
  $("release").textContent="Firmware · release "+info.release;
  $("firmware").hidden=false;
  if(info.trial){
    file.disabled=form.querySelector("button").disabled=true;
    status.textContent="Checking the new release. Reload in 20 seconds to confirm.";
    return;
  }
  let candidate=null;
  file.onchange=async()=>{
    install.disabled=true;
    candidate=null;
    const item=file.files[0];
    if(!item || !/\.vox$/i.test(item.name) || item.size<240 || item.size>info.max){
      status.textContent="Choose a signed .vox package that fits this board.";
      return;
    }
    const buffer=await item.slice(0,16).arrayBuffer();
    if(item!==file.files[0]) return;
    const header=new DataView(buffer);
    const version=header.getUint32(12,true);
    if(new TextDecoder().decode(buffer.slice(0,8))!=="VOXOTA01" ||
       header.getUint32(8,true)!==item.size-128 || version<=info.release || version>999999999){
      status.textContent="Invalid package or not a newer release.";
      return;
    }
    candidate={item,version};
    status.textContent="Release "+version+" · "+item.size+" bytes. The device will verify the signature.";
    install.disabled=false;
  };
  install.onclick=()=>{
    if(!candidate || !owner || install.disabled ||
       !confirm("Install release "+candidate.version+" and restart Vox?")) return;
    install.disabled=file.disabled=form.querySelector("button").disabled=true;
    clearTimeout(lockTimer);
    lockTimer=setTimeout(lock,150000);
    const xhr=new XMLHttpRequest();
    xhr.open("POST","/firmware");
    xhr.timeout=130000;
    xhr.setRequestHeader("Authorization","Bearer "+owner);
    xhr.setRequestHeader("Content-Type","application/octet-stream");
    bar.hidden=false;
    status.textContent="Uploading…";
    xhr.upload.onprogress=e=>{
      if(e.lengthComputable) bar.value=Math.floor(100*e.loaded/e.total);
      if(bar.value===100) status.textContent="Upload sent. Waiting for verification…";
    };
    xhr.onloadend=()=>{
      if(xhr.status===401) return lock();
      status.textContent=xhr.status===200 && xhr.responseText==="Staged" ?
        "Verified and staged. Reload after restart and check the release number." :
        xhr.status===400 ? "Package rejected. Reload to retry." :
        "Update not confirmed. Reload and check the running release.";
    };
    xhr.send(candidate.item);
  };
}
if(lan && location.origin==="https://vox.local") {
  $("login").hidden=false;
  $("loading").textContent="Studio locked";
  $("unlock").onclick=async()=>{
    owner=$("owner").value.trim();
    $("owner").value="";
    $("unlock").disabled=true;
    try {
      if(!/^[a-f0-9]{32}$/.test(owner)) throw Error();
      await load();
    } catch {
      owner="";
      $("loading").textContent="Could not unlock. Check your key and connection.";
    } finally { $("unlock").disabled=false; }
  };
} else if(!lan) {
  load().catch(()=>{$("loading").textContent="Could not read settings. Check the setup network.";});
} else $("loading").textContent="Use https://vox.local/";
