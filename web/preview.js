"use strict";
// Lightweight browser approximation. The reference renderer is firmware/display.
const ctx=document.querySelector("canvas").getContext("2d");
ctx.scale(2,2);
function oval(x,y,w,h,color) {
  ctx.fillStyle=color;
  ctx.beginPath();
  ctx.ellipse(x,y,w,h,0,0,2*Math.PI);
  ctx.fill();
}
function textAt(str,y,size,color) {
  ctx.font="600 "+size+"px system-ui";
  ctx.textAlign="center";
  ctx.fillStyle=color;
  ctx.fillText(str,120,y);
}
let paused=matchMedia("(prefers-reduced-motion: reduce)").matches, elapsed=0, last=0;
$("pause").textContent=paused?"Play animation":"Pause animation";
$("pause").onclick=()=>{
  paused=!paused;
  $("pause").textContent=paused?"Play animation":"Pause animation";
};
scenes.onchange=()=>{elapsed=0;refresh();};
function draw(ms) {
  requestAnimationFrame(draw);
  if (ms-last<32) return;
  if (!paused) elapsed+=Math.min(100,ms-last);
  last=ms;
  const p=unit(), t=elapsed/1000, scene=scenes.value;
  const listen=scene==="Listening", think=scene==="Thinking";
  const view=scene==="Home"?p.view:scene==="Nightstand"?4:0;
  const hue=listen?"#26e9e1":["#26e9e1","#9987ff","#ffc067"][p.theme];
  ctx.clearRect(0,0,240,240);
  ctx.globalAlpha=listen ? 1 : (p.eco && t>=30 && scene==="Home" ? .2 : p.brightness/100);
  oval(120,120,119,119,"#060c17");
  if (view!==4) {
    ctx.strokeStyle=hue;
    ctx.lineWidth=listen ? 5+Math.sin(4*t) : 1.8;
    ctx.beginPath();
    ctx.arc(120,120,116,-Math.PI/2,Math.PI*(2*(scene==="Startup"?Math.min(1,t):1)-.5));
    ctx.stroke();
  }
  const time=new Date();
  const clock=time.toTimeString().slice(0,5);
  if (view===5) {
    for(let i=0;i<42;i++) {
      const a=i*2.4+t*.04,r=40+i%20*3;
      oval(120+r*Math.cos(a),116+r*Math.sin(a),1,1,"white");
    }
    oval(103,117,51,51,"#1d52a0");
    for(let i=0;i<3;i++) {
      const a=t*.38+i*2.1;
      if(Math.cos(a)>0) oval(103+33*Math.sin(a),103+i*15,12,23,hue);
    }
    oval(173,70,20,20,"#2a354f");
    const phase=((time.getTime()/1000-947182440)/2551443%1+1)%1;
    ctx.fillStyle="white";
    for(let y=-20;y<=20;y++) {
      const x=Math.sqrt(400-y*y),edge=x*Math.cos(phase*2*Math.PI);
      ctx.fillRect(173+(phase<.5?edge:-x),70+y,x-edge,1);
    }
    textAt("PLANETARIUM",200,12,hue);
  } else if (view===6) {
    textAt("SERVER DEMO",57,13,hue);
    ["CPU","RAM","DISK"].forEach((label,i)=>{
      textAt(label,87+35*i,12,"white");
      ctx.fillStyle="#23314e";ctx.fillRect(50,94+35*i,140,7);
      ctx.fillStyle=hue;ctx.fillRect(50,94+35*i,i===2?101:76+44*Math.sin(.7*t+i*2),7);
    });
    textAt("SIMULATED",203,12,hue);
  } else if (view===7) {
    for(let i=0;i<17;i++) {
      const h=6+(53-Math.abs(i-8)*4)*Math.abs(Math.sin(.67*i+5*t));
      ctx.fillStyle=i<7?"#9987ff":hue;
      ctx.fillRect(29+i*11,113-h,7,2*h);
    }
    textAt("DEMO BEATS",199,12,hue);
  } else if (view===8) {
    for(let i=0;i<5;i++) {
      const a=(t*.25+i*.2)%1,x=126+36*Math.sin(a*3),y=118-77*a;
      oval(x,y,3+10*a,3+10*a,"#92c5ff");
      oval(x,y,1+10*a,1+10*a,"#060c17");
    }
    for(const s of [-1,1]) oval(120+s*36,135+3*Math.sin(t*2),19,4,hue);
    textAt("DREAMING",199,12,hue);
  } else if (view===9) {
    ctx.fillStyle=hue;
    const bits=BigInt("0x"+p.pixels).toString(2).padStart(64,"0");
    for(let i=0;i<64;i++) if(bits[i]==="1")
      ctx.fillRect(61+15*(i%8),54+15*Math.floor(i/8)+5*Math.sin(t*3),13,13);
    textAt("PIXELS",199,12,hue);
  } else if (view===1 || view===4) {
    textAt(clock,128,26,view===4?"#593722":hue);
  } else if (view===2) {
    function mark(angle,r,size) { oval(120+r*Math.sin(angle),120-r*Math.cos(angle),size,size,hue); }
    for (let i=0;i<60;i++) mark(i*Math.PI/30,93,i%5?1:3);
    for (let r=0;r<70;r++) mark(time.getMinutes()*Math.PI/30,r,1.8);
    for (let r=0;r<44;r++) mark((time.getHours()+time.getMinutes()/60)*Math.PI/6,r,3);
  } else if (view===3) {
    const radius=16+48*(1-Math.cos(Math.PI*(t%10<4?t%10/4:(10-t%10)/6)))/2;
    oval(120,110,radius,radius,hue);
    oval(120,110,radius-4,radius-4,"#060c17");
    textAt(t%10<4?"INHALE":"EXHALE",195,12,hue);
  } else {
    if (listen) oval(120,31,6,6,"#ff8297");
    const strength=p.pack===1 || p.profile===1?.35:1;
    const orbit=p.pack===2 || think;
    const x=orbit?10*Math.cos(3*t):p.profile===3?15:6*Math.sin(t*1.6);
    const y=orbit?9*Math.sin(3*t):scene==="Excited"?8*Math.sin(10*t):2*Math.sin(3*t);
    let height=listen?41:p.profile===3?15:33;
    if (!listen && p.profile!==2) height*=1-.92*Math.max(0,1-Math.abs(t%4-3.5)*7);
    if (scene==="Startup") height*=Math.min(1,Math.max(0,(t-1)*1.6));
    if (height>0) for (const side of [-1,1])
      oval(120+side*39+x*strength,110+y*strength,17,height,hue);
    if (think) oval(120+14*Math.sin(6*t),110-25*Math.abs(Math.cos(6*t)),3,3,"white");
    if (scene==="Excited") for (let side of [-1,1]) textAt("✦",76+side*5*Math.sin(4*t),19,"white");
    if (scene==="Fireworks") for (let i=0;i<12;i++)
      oval(120+t%1*22*Math.cos(i*.524),46+t%1*22*Math.sin(i*.524),2,2,i%2?hue:"#ffbe70");
    if (scene==="Snow" || scene==="Birthday") for (let i=0;i<12;i++)
      oval(59+i*11,40+(t*22+i*13)%31,2,2,scene==="Snow"?"white":i%2?"#ff8297":"#ffbe70");
    if (scene!=="Startup") textAt(listen?"LISTENING":think?"PROCESSING":home.busy?"BOT BUSY":"IDLE",199,12,hue);
  }
  ctx.globalAlpha=1;
}
requestAnimationFrame(draw);
