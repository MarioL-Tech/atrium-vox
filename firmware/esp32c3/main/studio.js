"use strict";
const $=id=>document.getElementById(id);
const form=$("prefs"), fields=form.elements;
const lan=location.protocol==="https:";
let owner="";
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
  window.addEventListener("pagehide",()=>{owner="";$("owner").value="";form.hidden=true;});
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
    setTimeout(lock,10*60*1000);
  }
  form.hidden=false;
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
