"use strict";
const byId=id=>document.getElementById(id);
const show=msg=>{byId("status").textContent=msg;};
const hide=()=>{
  byId("key").textContent="";
  byId("steps").hidden=true;
};
const checkScope="Check Wi-Fi is read-only. It does not confirm LAN access, firmware version or trial status.";
const setupLoss="Wi-Fi setup revokes LAN access for paired browsers. It is not restored automatically.";
// These portal lines have no request ID. Order can rule out a reply,
// but cannot distinguish a delayed report from an earlier request.
const portalOrder={
  edit:{start:["READY","EMPTY"],READY:["UPDATED","EXPIRED"]},
  pair:{start:["READY"],READY:["TESTING","EXPIRED"],TESTING:["SAVED","FAILED"]}
};
const delayed="This report could be from an earlier request. It cannot confirm this save. Do not resend.";
const messages={
  EMPTY:"No saved Wi-Fi profile.",
  UPDATED:"USB reports: Studio settings saved. "+delayed,
  READY:"Setup network ready.",
  TESTING:"Testing Wi-Fi…",
  SAVED:"USB reports: Joined and saved. "+delayed+" "+setupLoss,
  FAILED:"Could not join. Any previous Wi-Fi profile was kept. "+setupLoss,
  EXPIRED:"Wi-Fi setup expired. Any previous Wi-Fi profile was kept. "+setupLoss
};
function unconfirmed(mode){
  if(mode==="check") return "Wi-Fi status unknown. No reply does not mean Wi-Fi is down. "+checkScope;
  const detail=mode==="pair" ? "LAN access for paired browsers may already have been revoked." :
    mode==="disable" ? "Neither revocation nor continued LAN access is confirmed." :
    mode==="enable" || mode==="invite" ? "LAN access is unconfirmed." : "Studio changes are unconfirmed.";
  return "Outcome unknown. "+detail+" Closing the USB port does not cancel a sent request. Do not resend. USB changes do not cancel a wireless update.";
}
const buttons=["pair","check","edit","enable","disable","invite"];
let conceal;
function forget(){
  clearTimeout(conceal);
  byId("access").hidden=true;
  byId("token").textContent="";
  byId("fingerprint").textContent="";
}
byId("hide").onclick=forget;
window.addEventListener("pagehide",()=>{forget();hide();});
for (const mode of buttons) byId(mode).onclick=async()=>{
  forget();
  if (!navigator.serial) return show("Web Serial is unavailable in this browser.");
  for (const id of buttons) byId(id).disabled=true;
  hide();
  let port, reader, timeout;
  try {
    port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
    await port.open({baudRate:115200});
    reader=port.readable.getReader();
    const key=Array.from(crypto.getRandomValues(new Uint8Array(16)),
      byte=>byte.toString(16).padStart(2,"0")).join("");
    const writer=port.writable.getWriter();
    const prefix={check:"VOX?",edit:"VOX2",pair:"VOX1",enable:"VOX+",disable:"VOX-",invite:"VOXP"}[mode];
    try { await writer.write(new TextEncoder().encode(prefix+":"+key+"\n")); }
    finally { writer.releaseLock(); }
    const lan=mode==="enable" || mode==="disable" || mode==="invite";
    show(lan ? "Waiting for USB confirmation…" : mode==="check" ?
      "Checking Wi-Fi over USB…" : "Waiting for the setup network…");
    const decoder=new TextDecoder();
    let buffer="";
    let phase="start", portalTimedOut=false;
    const limit=ms=>{
      clearTimeout(timeout);
      timeout=setTimeout(()=>{
        if(portalOrder[mode]) portalTimedOut=true;
        reader.cancel().catch(()=>{});
      },ms);
    };
    limit(mode==="check" ? 6000 : 40000);
    for (;;) {
      const {value,done}=await reader.read();
      if (portalTimedOut) return show("USB wait timed out. "+unconfirmed(mode));
      if (done) return show("No final reply. "+unconfirmed(mode));
      buffer+=decoder.decode(value,{stream:true});
      const lines=buffer.split("\n");
      buffer=lines.pop().slice(-128);
      for (const line of lines) {
        if(lan) {
          const value=line.trim();
          if(value==="VOX:OFFLINE") return show("LAN action unavailable. Wi-Fi may still be connected. "+checkScope);
          if(value==="VOX:UNSUPPORTED") return show("LAN firmware required.");
          if(value==="VOX:ERROR") return show("Device error. "+unconfirmed(mode));
          if(mode==="disable" && value==="VOX:DISABLED:"+key) return show("LAN disabled. Access revoked.");
          const secure=/^VOX:SECURE:([A-F0-9]{64})$/.exec(value);
          const invite=/^VOX:PAIR:([a-f0-9]{22}):([A-F0-9]{64})(?::([0-9.]{7,15}))?$/.exec(value);
          const pairing=mode==="invite" && invite && invite[1]===key.slice(10);
          if((mode==="enable" && secure) || pairing) {
            byId("fingerprint").textContent=(pairing ? invite[2] : secure[1]).match(/../g).join(":");
            byId("keyLabel").textContent=pairing ? "One-time pairing code · valid for two minutes" :
              "Select Pair a browser after verifying the certificate.";
            byId("token").textContent=pairing ? key.slice(0,10) : "";
            byId("access").hidden=false;
            conceal=setTimeout(forget,120000);
            if(pairing && invite[3]) return show("Current address: https://"+invite[3]+
              "/ — use only with a matching certificate. Otherwise use vox.local or the desktop launcher.");
            return show(pairing ? "Enter the code on the verified Studio page." :
              "Local HTTPS enabled. Verify the fingerprint before pairing.");
          }
          continue;
        }
        if (mode==="check") {
          const result=/^VOX:STATUS:([0-9a-f]{32}):(EMPTY|ONLINE|OFFLINE):(\d{1,7}):(\d{1,7})\r?$/.exec(line);
          if (!result || result[1]!==key) continue;
          const label=result[2]==="ONLINE" ? "Connected · IPv4 assigned" :
            result[2]==="EMPTY" ? messages.EMPTY : "Saved profile · not connected yet.";
          return show(label+"\nFree heap: "+result[3]+" B · Minimum: "+result[4]+" B\n"+checkScope);
        }
        const match=/^VOX:(READY|TESTING|SAVED|FAILED|EXPIRED|ERROR|UPDATED|EMPTY)\r?$/.exec(line);
        if (!match) continue;
        const state=match[1];
        if(state!=="ERROR" && !portalOrder[mode][phase].includes(state))
          return show("Unexpected USB reply. "+unconfirmed(mode));
        phase=state;
        show(state==="ERROR" ? "Device error. "+unconfirmed(mode) :
          state==="EXPIRED" && mode==="edit" ? "USB Studio expired. No save confirmed." : messages[state]);
        if (state==="READY") {
          byId("key").textContent=key;
          byId("steps").hidden=false;
          limit(320000);
        } else {
          hide();
          if (state!=="TESTING") return;
          limit(40000);
        }
      }
    }
  } catch {
    show("Could not complete USB communication. "+unconfirmed(mode));
  } finally {
    clearTimeout(timeout);
    hide();
    if (reader) reader.releaseLock();
    if (port) await port.close().catch(()=>{});
    for (const id of buttons) byId(id).disabled=false;
  }
};
