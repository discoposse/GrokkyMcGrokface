#pragma once
// The page served at http://grokface.local/ . One button per face, plus a text box.
static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>GrokkyMcGrokFace</title>
<style>
body{font:16px -apple-system,system-ui,sans-serif;background:#0b0c0f;color:#c8c5be;margin:0;padding:24px;max-width:560px}
h1{font-size:20px;color:#ece9e2;margin:0 0 4px}
p{margin:4px 0 16px;color:#747880}
button{font:inherit;background:#17191e;color:#ece9e2;border:1px solid #24272d;border-radius:10px;padding:8px 12px;margin:0 6px 8px 0;cursor:pointer}
button:hover{border-color:#8fa8c4}
input{font:inherit;background:#17191e;color:#ece9e2;border:1px solid #24272d;border-radius:10px;padding:8px 10px;width:100%;box-sizing:border-box;margin-bottom:12px}
pre{background:#17191e;border-radius:10px;padding:10px;white-space:pre-wrap;color:#747880;min-height:1.2em}
</style></head><body>
<h1>GrokkyMcGrokFace</h1>
<p id="info">Tap a face to show it on the board.</p>
<input id="text" placeholder="Optional text under the face">
<input id="token" placeholder="Token (only if you set one)">
<div id="faces"></div>
<p>Motions</p>
<div id="motions"></div>
<pre id="out"></pre>
<script>
const F=["idle","thinking","working","waiting_on_you","done","error","sleeping","celebrate","confused","oooh","smug","stare","grin","nervous","blank","excited","smirk"];
const M=["whoosh","slide","shake","bounce","lean","nod"];
const $=id=>document.getElementById(id);
async function send(msg){
  const h={"Content-Type":"application/json"};const t=$("token").value.trim();if(t)h["X-Grokface-Token"]=t;
  try{const r=await fetch("/cmd",{method:"POST",headers:h,body:JSON.stringify(msg)});$("out").textContent=await r.text();}
  catch(e){$("out").textContent="Could not reach the board. "+e;}
}
function add(where,name,fn){const b=document.createElement("button");b.textContent=name;b.onclick=fn;$(where).appendChild(b);}
F.forEach(s=>add("faces",s,()=>{const m={state:s};const t=$("text").value.trim();if(t)m.text=t;send(m);}));
M.forEach(m=>add("motions",m,()=>send({motion:m})));
fetch("/status").then(r=>r.json()).then(s=>{$("info").textContent="Firmware "+s.v+" at "+s.wifi.host+" ("+s.wifi.ip+"). Tap a face to show it on the board.";}).catch(()=>{});
</script></body></html>
)HTML";
