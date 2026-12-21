"use strict";
const home = new VoxLab.Home();
const $ = id => document.getElementById(id);
const form = $("settings");
const scenes = $("scene");
let index=0, step=0;
const unit=()=>home.units[index];
const say = text => { $("status").textContent=text; };
let group="";
for (const section of form.querySelectorAll("section")) {
  const nav=document.querySelector("nav");
  if (group!==section.dataset.group) {
    group=section.dataset.group;
    const label=document.createElement("small");
    label.textContent=group;
    nav.append(label);
  }
  const button=document.createElement("button");
  button.textContent=section.dataset.page;
  button.onclick=()=>{
    for (const other of form.querySelectorAll("section")) other.hidden=other!==section;
    for (const item of nav.querySelectorAll("button")) item.classList.toggle("active",item===button);
    $("crumb").textContent=section.dataset.group;
    $("heading").textContent=section.dataset.page;
    $("intro").textContent=section.dataset.group==="Workspace" ?
      "Configure a local profile. No device or service is connected." :
      "Synthetic data only. No live integrations or device access.";
    say("");
  };
  nav.append(button);
}
document.querySelector("nav button").click();
form.onsubmit=e=>e.preventDefault();
const fields=Array.from(form.querySelectorAll("[name]"));
for (const name of ["actuarius","inbox","planner"])
  for (const mode of ["Off","Expressions","Apps","Full"])
    form.elements[name].add(new Option(mode));
const views=form.elements.view;
for (let i=1;i<views.options.length;i++) {
  const label=document.createElement("label");
  const input=document.createElement("input");
  input.type="checkbox";
  input.onchange=()=>{
    const p=unit();
    p.enabled=input.checked ? p.enabled|(1<<i) : p.enabled&~(1<<i);
    if (!(p.enabled&(1<<p.view))) p.view=0;
    load();
  };
  label.append(views.options[i].text,input);
  $("apps").append(label);
}
for (let i=0;i<64;i++) {
  const pixel=document.createElement("button");
  pixel.type="button";
  pixel.setAttribute("aria-label","Pixel "+(i+1));
  pixel.onclick=()=>{
    const p=unit();
    p.pixels=(BigInt("0x"+p.pixels)^(1n<<BigInt(63-i))).toString(16).padStart(16,"0");
    pixel.setAttribute("aria-pressed",pixel.getAttribute("aria-pressed")!=="true");
  };
  $("pixels").append(pixel);
}
function identity() {
  home.units.forEach((p,i)=>{ $("device").options[i].text=p.room+" / "+p.name; });
  $("unit").textContent=unit().name;
  $("level").value=unit().brightness+"%";
  $("send").textContent="Dinner is ready → "+home.units[(index+1)%3].room;
}
function load() {
  document.querySelectorAll("#apps input").forEach((input,i)=>{
    input.checked=!!(unit().enabled&(1<<(i+1)));
    views.options[i+1].disabled=!input.checked;
  });
  const bits=BigInt("0x"+unit().pixels).toString(2).padStart(64,"0");
  document.querySelectorAll("#pixels button").forEach((pixel,i)=>
    pixel.setAttribute("aria-pressed",bits[i]==="1"));
  for (const el of fields) {
    const v=unit()[el.name];
    if (el.type==="checkbox") el.checked=v;
    else if (el.tagName==="SELECT") el.selectedIndex=v;
    else el.value=v;
  }
  identity();
  say("");
}
home.units.forEach(()=> $("device").add(new Option()));
$("device").onchange=event=>{index=event.target.selectedIndex;load();};
for (const el of fields) el.oninput=()=>{
  unit()[el.name]=el.type==="checkbox" ? el.checked : el.tagName==="SELECT" ?
    el.selectedIndex : el.type==="range" ? el.valueAsNumber : el.value;
  if (el.name==="view") scenes.selectedIndex=0;
  identity();
};
load();
$("save").onclick=()=>{
  const invalid=fields.find(el=>!el.validity.valid ||
    (["name","room"].includes(el.name) && !el.value.trim()));
  if (invalid) {
    document.querySelectorAll("nav button")[Array.from(form.querySelectorAll("section"))
      .indexOf(invalid.closest("section"))].click();
    invalid.focus();
    return say("Check "+invalid.name+" before export.");
  }
  const b=unit().birthday;
  if (b && !VoxLab.validBirthday(b)) return say("Enter a real birthday as MM-DD.");
  const a=document.createElement("a");
  a.download="vox.txt";
  a.href=URL.createObjectURL(new Blob([VoxLab.exportText(unit())],{type:"text/plain"}));
  a.click();
  setTimeout(()=>URL.revokeObjectURL(a.href),1000);
  say("Profile exported. Use it with --profile vox.txt.");
};
for (const button of form.querySelectorAll("[data-act]")) {
  button.type="button";
  button.onclick=()=>say(home.act(button.dataset.act,index,performance.now()));
}
const link=home.link, update=home.update;
$("reachable").onchange=e=>{link.reachable=e.target.checked;};
$("drop").onclick=()=>link.drop(performance.now());
$("trial").onclick=()=>update.trial(performance.now(),true);
$("bad").onclick=()=>update.trial(performance.now(),false);
$("confirm").onclick=()=>update.finish(performance.now(),true);
$("fail").onclick=()=>update.finish(performance.now(),false);
$("fault").onchange=()=>{ step=0; $("calibration").textContent=""; $("calibrate").textContent="Start calibration"; };
$("calibrate").onclick=()=>{
  const r=VoxLab.diagnostics($("fault").checked);
  $("calibration").textContent=[
    "1 / 3 · Left peak "+r.left+" of 32767.",
    "2 / 3 · Right peak "+r.right+". Delay: "+r.lag+" samples.",
    r.clipping ? "3 / 3 · Clipping detected. Lower input gain and repeat." :
      "3 / 3 · Relative level "+r.gain.toFixed(2)+" dB. Compensate right by "+(-r.gain).toFixed(2)+" dB in this fixture only."
  ][step];
  step=(step+1)%3;
  $("calibrate").textContent=step ? "Next channel check" : "Repeat calibration";
};
$("diagnose").onclick=()=>{
  const r=VoxLab.diagnostics(false);
  $("checks").textContent="Display: 240 × 240 preview · BCLK: "+(16000*2*32/1e6)+
    " MHz calculated · L/R: "+r.lag+" samples apart · Clipping test: "+
    (VoxLab.diagnostics(true).clipping ? "detected" : "failed")+" · Hardware: not measured.";
};
function refresh() {
  const now=performance.now(), left=deadline=>Math.max(0,Math.ceil((deadline-now)/1000));
  link.tick(now); update.tick(now);
  $("thread").textContent=(home.busy?"Busy":"Available")+" · "+home.thread.id+" · "+
    home.thread.turns+" turns · Last: "+home.thread.client;
  $("phone").textContent=left(home.phoneUntil) ? "Ringing · "+left(home.phoneUntil)+"s" : "Silent";
  $("tv").textContent=home.tv.app+" · "+(home.tv.playing?"Playing":"Paused")+" · Volume "+home.tv.volume;
  $("inbox").textContent=home.messages[index] || "No room announcements";
  $("reminder").textContent=home.arrived?"Welcome home! Water the plants." :
    home.reminder?"Waiting for simulated arrival":"Not scheduled";
  $("link").textContent=(link.online?"Connected":"Retry in "+left(link.deadline)+"s")+" · Attempts: "+link.tries;
  $("update").textContent="Slot "+update.active+" · "+update.state+(update.deadline?" · "+left(update.deadline)+"s":"");
  $("confirm").disabled=$("fail").disabled=!update.deadline;
  $("trial").disabled=$("bad").disabled=!!update.deadline;
  $("companion").textContent="Actuarius · "+(home.busy?"Busy":scenes.value);
}
refresh();
setInterval(refresh,250);
