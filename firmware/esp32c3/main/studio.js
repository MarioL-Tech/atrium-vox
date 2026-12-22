"use strict";
const $=id=>document.getElementById(id);
const form=$("prefs"), fields=form.elements;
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
      headers:{"Content-Type":"application/x-www-form-urlencoded"},
      body:new URLSearchParams(new FormData(form)).toString()});
    if(response.ok) {
      $("result").textContent="Saved. Reconnecting to Wi-Fi.";
      return;
    }
    $("result").textContent=response.status===400 ? "Check settings and retry." : "Storage error. Check USB.";
    button.disabled=false;
  } catch {
    $("result").textContent="Connection closed. Check USB to confirm whether settings were saved.";
  }
};
async function load(){
  const response=await fetch("/settings",{cache:"no-store"});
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
  form.hidden=false;
}
load().catch(()=>{$("loading").textContent="Could not read settings. Check the setup network.";});
