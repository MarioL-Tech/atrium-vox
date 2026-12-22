"use strict";
const byId=id=>document.getElementById(id);
const show=msg=>{byId("status").textContent=msg;};
const hide=()=>{
  byId("key").textContent="";
  byId("steps").hidden=true;
};
const messages={
  EMPTY:"No saved Wi-Fi profile. Use Set up Wi-Fi first.",
  UPDATED:"Studio settings saved. Allow a few seconds for Wi-Fi to reconnect, then check Wi-Fi.",
  READY:"Setup network ready.",
  TESTING:"Testing Wi-Fi…",
  SAVED:"Joined and saved. You can close this tab.",
  FAILED:"Setup failed. Previous settings retained. Try pairing again.",
  EXPIRED:"Setup expired. Start again.",
  ERROR:"Device error. Check storage and firmware before retrying."
};
const buttons=["pair","check","edit"];
for (const mode of buttons) byId(mode).onclick=async()=>{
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
    const prefix=mode==="check" ? "VOX?" : mode==="edit" ? "VOX2" : "VOX1";
    try { await writer.write(new TextEncoder().encode(prefix+":"+key+"\n")); }
    finally { writer.releaseLock(); }
    show(mode==="check" ? "Checking Wi-Fi over USB…" : "Waiting for the setup network…");
    const decoder=new TextDecoder();
    let buffer="";
    const limit=ms=>{
      clearTimeout(timeout);
      timeout=setTimeout(()=>reader.cancel().catch(()=>{}),ms);
    };
    limit(mode==="check" ? 6000 : 40000);
    for (;;) {
      const {value,done}=await reader.read();
      if (done) return show("No response. Check USB and firmware version. A timeout does not mean Wi-Fi is down.");
      buffer+=decoder.decode(value,{stream:true});
      const lines=buffer.split("\n");
      buffer=lines.pop().slice(-80);
      for (const line of lines) {
        if (mode==="check") {
          const result=/^VOX:STATUS:([0-9a-f]{32}):(EMPTY|ONLINE|OFFLINE):(\d{1,7}):(\d{1,7})\r?$/.exec(line);
          if (!result || result[1]!==key) continue;
          const label=result[2]==="ONLINE" ? "Connected · IPv4 assigned" :
            result[2]==="EMPTY" ? messages.EMPTY : "Saved profile · not connected yet. Retry in 30 seconds.";
          return show(label+"\nFree heap: "+result[3]+" B · Minimum: "+result[4]+" B");
        }
        const match=/^VOX:(READY|TESTING|SAVED|FAILED|EXPIRED|ERROR|UPDATED|EMPTY)\r?$/.exec(line);
        if (!match) continue;
        const state=match[1];
        show(messages[state]);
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
    show("Could not complete pairing. Check your USB connection and close other serial monitors.");
  } finally {
    clearTimeout(timeout);
    hide();
    if (reader) reader.releaseLock();
    if (port) await port.close().catch(()=>{});
    for (const id of buttons) byId(id).disabled=false;
  }
};
