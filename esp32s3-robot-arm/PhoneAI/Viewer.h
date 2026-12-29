const char PAGE[] PROGMEM=R"PHONE(<!doctype html>
<html lang="ko"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>로봇팔 · 카메라 AI</title>
<style>
*{box-sizing:border-box}body{margin:auto;max-width:540px;padding:22px 16px;background:#101923;color:#edf6ff;font:15px system-ui,sans-serif}
small{color:#72ead0;letter-spacing:2px;font-weight:750}h1{margin:4px 0 16px;font-size:26px}
article{padding:14px;border-radius:20px;background:#1c2938;border:1px solid #304254}
canvas{width:100%;display:block;border-radius:12px;background:#080f19}
header,footer,section{display:flex;align-items:center;justify-content:space-between;gap:10px}
section{padding:16px 0}strong{font-size:26px}output{font-size:22px;font-variant-numeric:tabular-nums}
div{display:grid;align-items:center;grid-template-columns:42px 1fr 65px;margin:11px 0;gap:6px}
progress{width:100%;height:12px;accent-color:var(--c)}b{text-align:right;font-variant-numeric:tabular-nums}
p,footer{color:#bdcddd;font-size:13px;line-height:1.55}button{border:0;color:#102730;background:#74ead1;border-radius:10px;padding:13px;font:700 14px system-ui}button:disabled{opacity:.4}
</style>
<small>ESP32-S3 / PHONE AI</small><h1>카메라 분류</h1>
<article>
<canvas width="320" height="240" id="view"></canvas>
<section><strong id="label">준비 중</strong><output id="score"></output></section>
<div style="--c:#71b4ff">파랑<progress max="1" value="0"></progress><b>—</b></div>
<div style="--c:#ff8388">빨강<progress max="1" value="0"></progress><b>—</b></div>
<div style="--c:#75eacf">빈거<progress max="1" value="0"></progress><b>—</b></div>
<p role="status" id="note">보드에서 TensorFlow.js 불러오는 중…</p>
<footer><span id="stats">로컬 AI · 모터 제어 꺼짐</span><button id="toggle" disabled>일시 정지</button></footer>
</article>
<p>점선 안에 물체를 놓으세요. 영상은 휴대폰에서 처리하며 분류 결과만 보드로 돌려보냅니다.</p>
<script src="/tf.min.js"></script>
<script>
const $=id=>document.getElementById(id),note=t=>$('note').textContent=t;
const names=['파랑','빨강','빈거'],colors=['#71b4ff','#ff8388','#75eacf'];
const bars=document.querySelectorAll('progress'),values=document.querySelectorAll('b');
const view=$('view'),crop=document.createElement('canvas');
crop.width=crop.height=224;
let model,paused=false;
async function read(path,type,body){
 const ctrl=new AbortController(),timer=setTimeout(()=>ctrl.abort(),path==='/weights.bin'?60000:5000);
 try{
  const res=await fetch(path,{method:body?'POST':'GET',body,cache:'no-store',signal:ctrl.signal});
  if(!res.ok)throw Error(await res.text()||path);
  return await res[type]();
 }finally{clearTimeout(timer)}
}
function predict(){
 return tf.tidy(()=>{
  const x=tf.browser.fromPixels(crop,3).toFloat().div(127).sub(1).expandDims();
  return Array.from(model.predict(x).dataSync());
 });
}
function show(scores){
 const best=scores.indexOf(Math.max(...scores));
 if(best<0||scores.length!==3||!scores.every(Number.isFinite))throw Error('모델 출력 오류');
 $('label').textContent=names[best];$('label').style.color=colors[best];
 scores.forEach((p,i)=>{bars[i].value=p;values[i].textContent=(p*100).toFixed(1)+'%'});
 $('score').textContent=values[best].textContent;
 return best;
}
function paint(img){
 const w=img.naturalWidth,h=img.naturalHeight,d=Math.min(w,h),x=(w-d)/2,y=(h-d)/2;
 crop.getContext('2d').drawImage(img,x,y,d,d,0,0,224,224);
 if(view.width!==w||view.height!==h){view.width=w;view.height=h}
 const ctx=view.getContext('2d');ctx.drawImage(img,0,0);
 ctx.strokeStyle='white';ctx.lineWidth=Math.max(1,d/160);ctx.setLineDash([d/30,d/60]);ctx.strokeRect(x+1,y+1,d-2,d-2);
 $('stats').textContent=w+' × '+h+' · '+tf.getBackend();
}
async function loop(){
 try{
  if(paused||document.hidden)return;
  const url=URL.createObjectURL(await read('/jpg','blob'));
  try{
   const img=new Image();img.src=url;await img.decode();
   if(paused||document.hidden)return;
   paint(img);
  }finally{URL.revokeObjectURL(url)}
  const scores=predict(),best=show(scores);
  note('휴대폰에서 분류 중');
  try{
   await read('/prediction','text',new URLSearchParams({class:best+1,score:Math.round(1000*scores[best])}));
  }catch(e){if(!paused)note('분류 완료 · 보드 전송 실패')}
 }catch(e){
  if(!paused){
   $('label').textContent='연결 대기';$('score').textContent='';
   bars.forEach((b,i)=>{b.value=0;values[i].textContent='—'});
   view.getContext('2d').clearRect(0,0,view.width,view.height);
   note(e.message+' · 다시 시도 중');
  }
 }finally{setTimeout(loop,300)}
}
async function start(){
 try{
  if(!window.tf)throw Error('TensorFlow.js 로드 실패');
  note('분류 모델 불러오는 중…');
  const j=await read('/model.json','json');
  const data=await read('/weights.bin','arrayBuffer');
  async function load(){
   await tf.ready();
   model=await tf.loadLayersModel(tf.io.fromMemory({modelTopology:j.modelTopology,weightSpecs:j.weightsManifest[0].weights,weightData:data}));
   predict();
  }
  note('휴대폰 AI 준비 중…');
  try{await load()}catch(e){
   if(model)model.dispose();
   if(tf.getBackend()==='cpu')throw e;
   await tf.setBackend('cpu');await load();
  }
  $('toggle').disabled=false;
  $('toggle').onclick=()=>{paused=!paused;$('toggle').textContent=paused?'다시 시작':'일시 정지';note(paused?'일시 정지 · 마지막 결과':'영상 수신 중…')};
  note('USB 카메라 영상 대기');loop();
 }catch(e){note(e.message+' · 보드 Wi-Fi 확인 후 다시 시도하세요.');$('toggle').disabled=false;$('toggle').textContent='새로고침';$('toggle').onclick=()=>location.reload()}
}
start();
</script></html>)PHONE";
