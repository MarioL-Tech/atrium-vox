"use strict";
// Pure offline fixtures. All state belongs to this page, not to real devices.
const VoxLab = (() => {
  const defaults = (name, room) => ({
    name, room, profile:0, theme:0, pack:0, view:0, brightness:100,
    eco:false, quiet:false, briefing:false, seasonal:true, birthday:"",
    wake:"", bed:"", alarm:"",
    actuarius:3, inbox:1, planner:1, volume:100, enabled:1023, pixels:"00183c7e7e3c1800"
  });

  function exportText(p) {
    const values = {vox:2};
    for (const key of Object.keys(defaults("", ""))) {
      const v = p[key];
      values[key] = key==="birthday" ? Number(v.replace("-","")) :
                    typeof v==="boolean" ? Number(v) : v;
    }
    return Object.entries(values).map(([k,v])=>k+"="+v+"\n").join("");
  }

  class Link {
    online=true; reachable=true; tries=0; deadline=0;
    drop(now) {
      this.online=false;
      this.tries=0;
      this.deadline=now+1000;
    }
    tick(now) {
      if (this.online || now<this.deadline) return;
      this.tries++;
      this.online=this.reachable;
      this.deadline=this.online ? 0 : now+1000*Math.min(30,2**this.tries);
    }
  }

  class Update {
    active="A"; previous="A"; state="Stable"; deadline=0;
    trial(now, valid) {
      if (this.deadline) return;
      if (!valid) { this.state="Rejected invalid fixture"; return; }
      this.previous=this.active;
      this.active=this.active==="A" ? "B" : "A";
      this.deadline=now+10000;
      this.state="Trial boot";
    }
    finish(now, healthy) {
      if (!this.deadline) return;
      if (healthy && now<this.deadline) this.state="Confirmed";
      else { this.active=this.previous; this.state="Rolled back"; }
      this.deadline=0;
    }
    tick(now) { if (this.deadline && now>=this.deadline) this.finish(now,false); }
  }

  class Home {
    link=new Link();
    update=new Update();
    units=[defaults("Vox","Studio"),defaults("Luna","Bedroom"),defaults("Sol","Kitchen")];
    messages=["","",""];
    tv={app:"Jellyfin",volume:25,playing:false};
    busy=false; phoneUntil=0; reminder=false; arrived=false;
    thread={id:"PC-17",turns:1,client:"PC"};
    act(action, index, now) {
      if (!this.link.online) return "Offline · action discarded";
      switch (action) {
        case "busy": this.busy=!this.busy; break;
        case "ring": this.phoneUntil=now+10000; break;
        case "stop": this.phoneUntil=0; break;
        case "arm": this.reminder=true; this.arrived=false; break;
        case "home":
          if (!this.reminder) return "No reminder armed";
          this.arrived=true; this.reminder=false; break;
        case "continue":
          this.thread.client=this.units[index].name;
          this.thread.turns++; break;
        case "play": this.tv.playing=!this.tv.playing; break;
        case "louder": this.tv.volume=Math.min(100,this.tv.volume+5); break;
        case "softer": this.tv.volume=Math.max(0,this.tv.volume-5); break;
        case "app":
          this.tv.app=this.tv.app==="Jellyfin" ? "Spotify" : "Jellyfin";
          this.tv.playing=false; break;
        case "send":
          this.messages[(index+1)%this.units.length]="From "+this.units[index].name+": Dinner is ready";
          break;
        case "clear": this.messages[index]=""; break;
        default: return "Unknown action";
      }
      return "Simulated · "+action;
    }
  }

  // Generated stereo fixture, not microphone data. Delay is measured from
  // the peak sample, not the instantaneous phase of a periodic waveform.
  function diagnostics(fault) {
    const left=new Int16Array(320), right=new Int16Array(320);
    left[80]=12000;
    right[83]=fault ? 32767 : 11400;
    const peak=a=>Math.max(...a.map(v=>Math.abs(v)));
    const l=peak(left), r=peak(right);
    return {left:l,right:r,lag:right.indexOf(r)-left.indexOf(l),
            clipping:l>=32767 || r>=32767, gain:20*Math.log10(r/l)};
  }
  function validBirthday(s) {
    if (!/^\d\d-\d\d$/.test(s)) return false;
    const [month,day]=s.split("-").map(Number);
    return day>0 && day<=[0,31,29,31,30,31,30,31,31,30,31,30,31][month];
  }
  return {Home, exportText, diagnostics, validBirthday};
})();
if (typeof module!=="undefined") module.exports=VoxLab;
