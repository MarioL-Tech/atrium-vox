"use strict";
const assert=require("node:assert/strict");
const fs=require("node:fs");
const vm=require("node:vm");
const code=fs.readFileSync("web/pair.js","utf8");
const html=fs.readFileSync("web/pair.html","utf8");
const beforeSetup=html.split('<button id="pair">')[0];
assert.ok(beforeSetup.length<html.length && !/<details|hidden/.test(beforeSetup));
assert.match(beforeSetup,/Keep the affected R6 display assembly off[\s\S]*Connect by USB/i);
assert.match(beforeSetup,/USB changes do not cancel a wireless update[\s\S]*Urgent access revocation is a separate safety decision/);
assert.match(beforeSetup,/Before Wi-Fi setup:[\s\S]*revoke LAN access for every paired browser before the setup network is ready/);
assert.match(html,/USB Studio only outside an update and never on the affected assembly/);
const scope=/Check Wi-Fi is read-only\. It does not confirm LAN access, firmware version or trial status/;
assert.match(beforeSetup,scope);
async function run(result,mode="pair") {
  const elements={pair:{},check:{},edit:{},key:{},steps:{},status:{}};
  for(const id of ["enable","disable","invite","access","hide","fingerprint","token","keyLabel"]) elements[id]={};
  const portal=mode==="pair" || mode==="edit";
  const ready=portal && result!=="ERROR" && result!=="EMPTY";
  const testing=mode==="pair" && (result==="SAVED" || result==="FAILED");
  const uncertain=["ERROR","EOF","DISCONNECT"].includes(result);
  const lanOffline=result==="OFFLINE" && mode!=="check";
  const chunks=ready ? ["boot noise\nVOX:RE","ADY\r\n"] : [];
  if(testing) chunks.push("VOX:TESTING\n");
  chunks.push("VOX:"+result+"\n");
  let closed=false,writes=0,reads=0;
  const timers=[];
  const reader={
    async read(){
      if(ready && reads===2) {
        assert.equal(elements.steps.hidden,false);
        assert.equal(elements.key.textContent.length,32);
      }
      if(mode==="check" || (testing && chunks.length===1)) assert.equal(elements.key.textContent,"");
      ++reads;
      assert.ok(chunks.length);
      if(chunks.length===1 && result==="EOF") {chunks.pop();return {done:true};}
      if(chunks.length===1 && result==="DISCONNECT") {chunks.pop();throw new Error("disconnected");}
      return {value:Buffer.from(chunks.shift()),done:false};
    },releaseLock(){}
  };
  const writer={
    async write(data){
      ++writes;
      const request=new TextDecoder().decode(data);
      assert.match(request,/^VOX[12?+P-]:[a-f0-9]{32}\n$/);
      assert.equal(request[3],{edit:"2",check:"?",pair:"1",enable:"+",disable:"-",invite:"P"}[mode]);
      if(uncertain || lanOffline) return;
      if(mode==="invite"){
        chunks.length=0;
        chunks.push("VOX:PAIR:"+request.slice(15,-1)+":"+"A".repeat(55),"A".repeat(9)+":192.0.2.42\n");
      }
      if(mode==="enable" || mode==="disable") {
        chunks.length=0;
        if(mode==="enable") chunks.push("VOX:SECURE:"+"A".repeat(26),"B".repeat(38)+"\n");
        else chunks.push("VOX:DISABLED:"+request.slice(5));
      }
      if(mode==="check") {
        chunks.length=0;
        chunks.push("VOX:STATUS:"+"b".repeat(32)+":EMPTY:1:0\nVOX:STA",
          "TUS:"+request.slice(5,-1)+":"+result+":183456:140000\n");
      }
    },
    releaseLock(){}
  };
  const port={async open(){},async close(){closed=true;},
    readable:{getReader:()=>reader},writable:{getWriter:()=>writer}};
  vm.runInNewContext(code,{window:{addEventListener(){}},document:{getElementById:id=>elements[id]},
    navigator:{serial:{requestPort:async()=>port}},crypto:{getRandomValues:b=>b.fill(17)},
    TextDecoder,TextEncoder,setTimeout:(_fn,ms)=>timers.push(ms),clearTimeout(){}});
  await elements[mode].onclick();
  assert.equal(writes,1);
  assert.equal(chunks.length,0);
  assert.deepEqual(timers,[mode==="check"?6000:40000,...(ready?[320000]:[]),
    ...(testing?[40000]:[]),...(["SECURE","PAIR"].includes(result)?[120000]:[])]);
  assert.ok(closed && !elements.pair.disabled && elements.steps.hidden && !elements.key.textContent);
  const message=elements.status.textContent;
  assert.doesNotMatch(message,/try pairing again|start again|previous settings retained|retry/i);
  if(mode==="check") assert.match(message,scope);
  if(lanOffline){
    assert.match(message,/LAN action unavailable\. Wi-Fi may still be connected/);
    assert.match(message,scope);
    assert.doesNotMatch(message,/offline|revoked|disabled/i);
    assert.ok(elements.access.hidden && !elements.token.textContent && !elements.fingerprint.textContent);
    return;
  }
  if(uncertain){
    assert.ok(elements.access.hidden && !elements.token.textContent && !elements.fingerprint.textContent);
    if(result==="ERROR") assert.match(message,/Device error/);
    if(result==="EOF") assert.match(message,/No final reply/);
    if(mode==="check") return assert.match(message,/Wi-Fi status unknown/);
    assert.match(message,/Outcome unknown/);
    assert.match(message,/Closing the USB port does not cancel a sent request\. Do not resend/);
    assert.match(message,/USB changes do not cancel a wireless update/);
    if(mode==="disable"){
      assert.match(message,/Neither revocation nor continued LAN access is confirmed/);
      assert.doesNotMatch(message,/LAN disabled|Access revoked|LAN enabled/);
    }
    if(mode==="pair") assert.match(message,/may already have been revoked/);
    return;
  }
  if(mode==="enable" || mode==="invite") {
    if(mode==="enable") assert.match(message,/Local HTTPS enabled\. Verify the fingerprint/);
    assert.equal(elements.token.textContent.length,mode==="enable" ? 0 : 10);
    assert.equal(elements.fingerprint.textContent.length,95);
    if(mode==="invite") assert(!elements.status.textContent.includes(elements.token.textContent));
    if(mode==="invite") assert(elements.status.textContent.includes("https://192.0.2.42/"));
    elements.hide.onclick();
    assert(elements.access.hidden && elements.token.textContent==="");
    return;
  }
  if(mode==="disable") return assert.equal(message,"LAN disabled. Access revoked.");
  if(mode==="pair"){
    assert.match(message,/revokes LAN access for paired browsers/);
    if(result!=="SAVED") assert.match(message,/previous Wi-Fi profile was kept/);
  }
  if(mode==="edit") assert.doesNotMatch(message,/revokes LAN access/);
  assert.match(message,{SAVED:/Joined and saved/,FAILED:/Could not join/,EMPTY:/No saved Wi-Fi profile/,
    EXPIRED:mode==="edit"?/USB Studio expired/:/Wi-Fi setup expired/,
    ONLINE:/IPv4 assigned/,OFFLINE:/not connected yet/,UPDATED:/Studio settings saved/}[result]);
  if(mode==="check") assert.match(elements.status.textContent,/183456 B/);
}
Promise.all([run("SAVED"),run("FAILED"),run("EXPIRED"),run("EXPIRED","edit"),run("UPDATED","edit"),
  run("ONLINE","check"),run("OFFLINE","check"),run("EMPTY","check"),run("EOF","check"),
  run("SECURE","enable"),run("DISABLED","disable"),run("PAIR","invite"),
  run("OFFLINE","invite"),run("OFFLINE","enable"),
  ...["pair","edit","enable","disable","invite"].flatMap(mode=>
    ["ERROR","EOF","DISCONNECT"].map(result=>run(result,mode)))])
  .then(()=>console.log("PASS: simulated USB confirmations, LAN loss, unknown outcomes and Wi-Fi-only status"));
