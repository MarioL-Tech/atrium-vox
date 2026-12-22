"use strict";
const assert=require("node:assert/strict");
const fs=require("node:fs");
const vm=require("node:vm");
const code=fs.readFileSync("web/pair.js","utf8");
async function run(result,mode="pair") {
  const elements={pair:{},check:{},edit:{},key:{},steps:{},status:{}};
  for(const id of ["enable","disable","invite","access","hide","fingerprint","token","keyLabel"]) elements[id]={};
  const chunks=["boot noise\nVOX:RE","ADY\r\n"];
  if(mode==="pair") chunks.push("VOX:TESTING\n");
  chunks.push("VOX:"+result+"\n");
  let closed=false;
  const reader={
    async read(){
      if(mode==="pair" && chunks.length===2) {
        assert.equal(elements.steps.hidden,false);
        assert.equal(elements.key.textContent.length,32);
      }
      if(mode==="check" || (mode==="pair" && chunks.length===1)) assert.equal(elements.key.textContent,"");
      assert.ok(chunks.length);
      return {value:Buffer.from(chunks.shift()),done:false};
    },releaseLock(){}
  };
  const writer={
    async write(data){
      const request=new TextDecoder().decode(data);
      assert.match(request,/^VOX[12?+P-]:[a-f0-9]{32}\n$/);
      assert.equal(request[3],{edit:"2",check:"?",pair:"1",enable:"+",disable:"-",invite:"P"}[mode]);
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
    navigator:{serial:{requestPort:async()=>port}},crypto:require("node:crypto").webcrypto,
    TextDecoder,TextEncoder,setTimeout,clearTimeout});
  await elements[mode].onclick();
  assert.ok(closed && !elements.pair.disabled && elements.steps.hidden && !elements.key.textContent);
  if(mode==="enable" || mode==="invite") {
    assert.equal(elements.token.textContent.length,mode==="enable" ? 0 : 10);
    assert.equal(elements.fingerprint.textContent.length,95);
    if(mode==="invite") assert(!elements.status.textContent.includes(elements.token.textContent));
    if(mode==="invite") assert(elements.status.textContent.includes("https://192.0.2.42/"));
    elements.hide.onclick();
    assert(elements.access.hidden && elements.token.textContent==="");
    return;
  }
  if(mode==="disable") return assert.match(elements.status.textContent,/revoked/);
  assert.match(elements.status.textContent,{SAVED:/Joined and saved/,FAILED:/Previous settings retained/,
    ONLINE:/IPv4 assigned/,OFFLINE:/not connected yet/,UPDATED:/Studio settings saved/}[result]);
  if(mode==="check") assert.match(elements.status.textContent,/183456 B/);
}
Promise.all([run("SAVED"),run("FAILED"),run("ONLINE","check"),run("OFFLINE","check"),run("UPDATED","edit"),
  run("SECURE","enable"),run("DISABLED","disable"),run("PAIR","invite")])
  .then(()=>console.log("PASS: simulated USB pairing, status with stale response and Studio"));
