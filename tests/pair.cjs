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
async function run(result,mode="pair",trace={}) {
  const elements={pair:{},check:{},edit:{},key:{},steps:{},status:{}};
  const messages=[];
  Object.defineProperty(elements.status,"textContent",{
    set(text){messages.push(text);},get(){return messages.at(-1);}
  });
  for(const id of ["enable","disable","invite","access","hide","fingerprint","token","keyLabel"]) elements[id]={};
  const portal=mode==="pair" || mode==="edit";
  const ready=trace.phase!==undefined ? trace.phase>=1 : portal && result!=="ERROR" && result!=="EMPTY";
  const testing=trace.phase!==undefined ? trace.phase===2 : mode==="pair" && (result==="SAVED" || result==="FAILED");
  const timedOut=result==="TIMEOUT" || result==="LATE";
  const uncertain=timedOut || ["ERROR","EOF","DISCONNECT","MISMATCH"].includes(result);
  const lanOffline=result==="OFFLINE" && mode!=="check";
  const chunks=ready ? ["boot noise\nVOX:RE","ADY\r\n"] : [];
  if(testing) chunks.push("VOX:TESTING\n");
  chunks.push((trace.lines || [result]).map(state=>"VOX:"+state+"\n").join(""));
  if(trace.coalesced) chunks.splice(0,chunks.length,chunks.join(""));
  let closed=false,writes=0,reads=0,cancels=0;
  const timers=[];
  const active=new Set();
  const reader={
    async cancel(){++cancels;},
    async read(){
      if(ready && reads===2) {
        assert.equal(elements.steps.hidden,false);
        assert.equal(elements.key.textContent.length,32);
      }
      if(mode==="check" || (testing && chunks.length===1)) assert.equal(elements.key.textContent,"");
      ++reads;
      assert.ok(chunks.length);
      if(chunks.length===1 && timedOut){
        assert.equal(active.size,1);
        const [expire]=active;
        expire();
        if(result==="TIMEOUT"){chunks.pop();return {done:true};}
        // Even a synthetic read completing with data after cancellation
        // must not turn a timed-out attempt into a success.
      }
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
      if(portal) assert.equal(request.slice(5,-1),(trace.seed??17).toString(16).repeat(16));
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
    navigator:{serial:{requestPort:async()=>port}},crypto:{getRandomValues:b=>b.fill(trace.seed??17)},
    TextDecoder,TextEncoder,setTimeout(fn,ms){timers.push(ms);active.add(fn);return fn;},
    clearTimeout(fn){active.delete(fn);}});
  await elements[mode].onclick();
  assert.equal(writes,1);
  assert.equal(cancels,timedOut?1:0);
  if(portal) assert.equal(active.size,0);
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
    if(portal) assert.doesNotMatch(messages.join("\n"),/Studio settings saved|Joined and saved/);
    if(timedOut) assert.match(message,/USB wait timed out/);
    if(result==="MISMATCH") assert.match(message,/Unexpected USB reply/);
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
    if(mode==="edit") assert.match(message,/Studio changes are unconfirmed/);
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
  if(result==="SAVED" || result==="UPDATED"){
    assert.match(message,/^USB reports: .*earlier request.*cannot confirm this save\. Do not resend/);
    assert.equal(messages.filter(m=>/Studio settings saved|Joined and saved/.test(m)).length,1);
  }
  assert.match(message,{SAVED:/Joined and saved/,FAILED:/Could not join/,EMPTY:/No saved Wi-Fi profile/,
    EXPIRED:mode==="edit"?/USB Studio expired/:/Wi-Fi setup expired/,
    ONLINE:/IPv4 assigned/,OFFLINE:/not connected yet/,UPDATED:/Studio settings saved/}[result]);
  if(mode==="check") assert.match(elements.status.textContent,/183456 B/);
  return message;
}

async function portalReplies(){
  // Identical untagged replies with different synthetic request keys.
  // A well-ordered delayed sequence is indistinguishable from a fresh one.
  for(const [mode,result] of [["edit","UPDATED"],["pair","SAVED"]]){
    const first=await run(result,mode);
    assert.equal(await run(result,mode,{seed:34}),first);
    assert.equal(await run(result,mode,{coalesced:true}),first);
  }
  // phase 0: before READY, 1: after READY, 2: after READY and TESTING.
  // Append a plausible success in the same chunk after each bad line.
  for(const [mode,phase,invalid] of [
    ["edit",0,["UPDATED","SAVED","TESTING","EXPIRED","FAILED"]],
    ["edit",1,["READY","TESTING","SAVED","FAILED","EMPTY"]],
    ["pair",0,["UPDATED","SAVED","TESTING","EXPIRED","FAILED","EMPTY"]],
    ["pair",1,["READY","UPDATED","SAVED","FAILED","EMPTY"]],
    ["pair",2,["READY","TESTING","UPDATED","EXPIRED","EMPTY"]]
  ]){
    const sequence=mode==="edit"?["READY","UPDATED"]:["READY","TESTING","SAVED"];
    const rest=sequence.slice(phase);
    for(const state of invalid)
      await run("MISMATCH",mode,{phase,lines:[state,...rest]});
    await run("TIMEOUT",mode,{phase});
    await run("LATE",mode,{phase,lines:rest});
    if(phase) await run("ERROR",mode,{phase});
  }
}
Promise.all([portalReplies(),run("FAILED"),run("EXPIRED"),run("EXPIRED","edit"),run("EMPTY","edit"),
  run("ONLINE","check"),run("OFFLINE","check"),run("EMPTY","check"),run("EOF","check"),
  run("SECURE","enable"),run("DISABLED","disable"),run("PAIR","invite"),
  run("OFFLINE","invite"),run("OFFLINE","enable"),
  ...["pair","edit","enable","disable","invite"].flatMap(mode=>
    ["ERROR","EOF","DISCONNECT"].map(result=>run(result,mode)))])
  .then(()=>console.log("PASS: simulated USB mode/order, untagged reports, timeouts, LAN loss and Wi-Fi-only status"));
