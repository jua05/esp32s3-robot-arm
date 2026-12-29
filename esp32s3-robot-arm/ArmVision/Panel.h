const char PANEL[] PROGMEM = R"ARM(<!doctype html>
<html lang="ko"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>로봇팔 조종</title>
<style>
*{box-sizing:border-box}body{margin:auto;max-width:510px;padding:18px 15px 36px;background:#101923;color:#f4f7fb;font:15px system-ui,sans-serif}
header,section,nav{display:flex;align-items:center;justify-content:space-between;gap:8px}
small,#link{color:#69e2c8;font-weight:700;letter-spacing:1px;font-size:12px}
h1{font-size:26px;margin:4px 0}p,span{color:#b6c6d7;font-size:13px;line-height:1.55}
article{padding:14px 16px;background:#1c2938;border:1px solid #304254;border-radius:18px;margin:10px 0}
strong{font-size:17px}output{font:bold 26px system-ui;color:#70efd2}
button{font:700 15px system-ui;border:0;border-radius:11px;color:white;background:#35495e;min-height:44px;padding:0 14px;touch-action:manipulation}
button:disabled{opacity:.42}button:active{filter:brightness(1.4)}
input{display:block;width:100%;margin:3px 0;height:38px;accent-color:#63e3ca}
nav button{flex:1}nav button:last-child{flex:2;background:#74ead1;color:#102730}
aside{position:sticky;top:0;z-index:1;background:#101923;padding:8px 0}
#hold{background:#fe795e;color:#301912;width:100%;font-size:17px}
#msg{font-size:13px;color:#ffd1a5;margin-top:6px}
.quick{display:flex;gap:6px;margin:0 0 9px}
.quick button{flex:1;padding:0 3px;font-size:14px;border:1px solid #446274;background:#203649;color:#b2f7ea}
.limits{display:flex;justify-content:space-between;color:#b6c6d7;font-size:12px;margin-bottom:8px}
input{margin-bottom:0}
#sort{display:grid;grid-template-columns:repeat(3,1fr);gap:9px}
#sort button{min-height:54px;font-size:17px}
#blue{background:#265dcc}#red{background:#bd3848}
#sort .active{outline:2px solid white;opacity:1}
main[inert]{opacity:.65}
#phase{color:#74ead1;font-weight:700}

#vision canvas{width:100%;display:block;max-height:42vh;object-fit:contain;border-radius:10px;background:#09111b}
#vision section{margin:10px 0}
#vision div{display:grid;grid-template-columns:40px 1fr 62px;gap:6px;align-items:center;margin:6px 0;font-size:14px}
#vision progress{width:100%;accent-color:var(--c);height:12px}#vision b{text-align:right}
#vision p,footer{font-size:12px;margin:6px 0;color:#bdcddd}
footer{display:flex;justify-content:space-between;align-items:center}
#toggle{font-size:13px;min-height:38px}
#auto{width:100%;background:#71ebcd;color:#112934;margin-top:8px}
#auto.on{background:#ffd492}
#state{color:#9beedc;font-size:14px}
#track{width:100%;accent-color:#74ead1;height:9px}
#phase{font-size:14px}#msg:empty{display:none}
.options{display:flex;gap:7px;margin:12px 0}
label{flex:1;font-size:13px;color:#b9cddd;min-width:0}
select{display:block;width:100%;margin-top:5px;padding:8px 2px;border-radius:8px;background:#11202e;color:white;border:1px solid #45617a;font:15px system-ui}
summary{font-weight:bold;padding:6px 0}
</style>
<header><div><small>ARM V8 / ON-DEVICE AI</small><h1>로봇팔 분류</h1></div><div id="link">연결 중</div></header>
<aside><button id="hold">Ⅱ　전체 멈춤 · 자동 해제</button><div id="msg" role="status"></div>
<section><span id="state">수동 모드</span><span id="phase" role="status">대기</span></section>
<progress id="track" value="0" max="1"></progress></aside>
<article id="vision">
<canvas width="320" height="240" id="view"></canvas>
<section><strong id="label">준비 중</strong><output id="score"></output></section>
<div style="--c:#71b4ff">파랑<progress max="1" value="0"></progress><b>—</b></div>
<div style="--c:#ff8388">빨강<progress max="1" value="0"></progress><b>—</b></div>
<div style="--c:#75eacf">빈거<progress max="1" value="0"></progress><b>—</b></div>
<p role="status" id="note">보드에서 TensorFlow.js 불러오는 중…</p>
<footer><span id="stats">로컬 AI · 영상 대기</span><button id="toggle" disabled>일시 정지</button></footer>

</article>
<article><section><strong>AI 자동 분류</strong><span id="armed">꺼짐</span></section>
<button id="auto" disabled>자동 분류 켜기</button>
<div class="options">
<label>최소 확률<select id="limit"><option value="70">70%</option><option value="75">75%</option><option value="80">80%</option><option value="85" selected>85%</option><option value="90">90%</option><option value="95">95%</option></select></label>
<label>확인 시간<select id="dwell"><option value="1000">1초</option><option value="1500">1.5초</option><option value="2000" selected>2초</option><option value="3000">3초</option><option value="5000">5초</option></select></label>
<label>분류 속도<select id="speed"><option value="27">기존</option><option value="22" selected>빠르게</option><option value="20">더 빠르게</option></select></label>
</div><p>점선 안에 물체를 놓고 손을 빼세요. 복귀 후에는 빈 화면을 1.2초 이상 확인합니다. 설정은 수동 대기 중에 변경하세요.</p></article>
<article><strong>수동 분류</strong>
<div id="sort"><button disabled>초기</button><button id="blue" disabled>파랑</button><button id="red" disabled>빨강</button></div></article>

<details open><summary>관절별 수동 조작</summary><main></main></details>
<p>첫 동작은 빠를 수 있습니다. 동작 중 화면을 켜 두세요. 전체 멈춤은 마지막 출력을 유지하며 전원을 끄지 않습니다.</p>
<script>
const $=s=>document.querySelector(s), rows=[];
let id,seq=0,busy=false,online=false,reading=false;
let mode=0,moving=false,auto=false,live=false;
const settings=['limit','dwell','speed'];
const aiNames=['','파랑','빨강','빈거'];
const field=k=>document.getElementById(k);
function syncAuto(s){
 auto=!!s.auto;
 field('armed').textContent=auto?'작동 중':'꺼짐';
 field('auto').textContent=auto?'자동 분류 끄기 · 멈춤':'자동 분류 켜기';
 field('auto').classList.toggle('on',auto);
 for(const k of settings)field(k).value=String(s[k]);
 const span=s.empty?1200:s.dwell;
 field('track').value=auto&&!mode?Math.min(1,s.elapsed/span):0;
 field('state').textContent=!auto?'수동 모드':mode?'자동 분류 중':s.candidate?
 aiNames[s.candidate]+' '+(s.elapsed/1000).toFixed(1)+' / '+span/1000+'초':
 s.empty?'빈 화면 확인 대기':'물체 대기';
}
field('auto').onclick=()=>{
 if(auto){send('/hold',{});return}
 if(!online||!live||moving||mode||busy)return;
 if(confirm('자동 분류를 켜면 조건을 만족한 물체를 바로 집습니다. 손과 장애물을 치웠나요?'))send('/auto',{id});
};
for(const k of settings)field(k).onchange=()=>send('/settings',{id,limit:field('limit').value,dwell:field('dwell').value,speed:field('speed').value});
document.addEventListener('visibilitychange',()=>{
 if(document.hidden){live=false;buttons();if(auto||mode||busy||moving)navigator.sendBeacon('/hold','')}
});

const actions=Array.from($('#sort').children);
const phases=['대기','복귀 · 들기','복귀 · 회전','초기 자세','물체로 내리기','집기','들어 올리기','회전','내리기','놓기'];
actions.forEach((btn,i)=>btn.onclick=()=>{
 if(!online||busy||auto||mode||moving)return;
 const first=rows.some(r=>r.start);
 if(first&&!confirm('대기 중인 축은 첫 명령으로 바로 움직입니다. 팔 주변을 비웠나요?'))return;
 send('/run',{id,mode:i+1,start:first?1:0});
});
const msg=t=>$('#msg').textContent=t;
['메인','숄더','그리퍼','하단'].forEach((name,i)=>{
 const el=document.createElement('article');
 el.innerHTML='<section><div><strong>'+name+'</strong>　<span></span></div><output>90°</output></section><input type="range" min="0" max="180" value="90" aria-label="'+name+' 각도"><nav><button>−1°</button><button>+1°</button><button disabled>시작</button></nav>';
 $('main').append(el);
 const slider=el.querySelector('input'),[minus,plus,apply]=el.querySelectorAll('button');
 const limits=document.createElement('div'),quick=document.createElement('div');
 limits.className='limits';quick.className='quick';
 slider.after(limits,quick);
 slider.disabled=minus.disabled=plus.disabled=true;
 el.querySelector('output').textContent='—';
 const show=()=>{
  el.querySelector('output').textContent=slider.value+'°';
  minus.disabled=+slider.value<=+slider.min;
  plus.disabled=+slider.value>=+slider.max;
 };
 slider.oninput=show;
 minus.onclick=()=>{slider.stepDown();show()};
 plus.onclick=()=>{slider.stepUp();show()};
 const r={slider,apply,show,limits,quick,label:el.querySelector('span'),start:true};
 rows.push(r);
 apply.onclick=()=>{
  if(!online||busy||auto||mode)return;
  if(r.start&&!confirm(name+' 축을 '+slider.value+'°로 시작할까요? 첫 동작은 빠를 수 있습니다.'))return;
  send('/move',{axis:i,angle:slider.value,id,start:r.start?1:0});
 };
});
function paint(s,reset){
 const changed=id!==s.id;
 mode=s.mode;syncAuto(s);
 moving=s.axes.some(([now,goal])=>now!==goal);
 $('main').inert=!!mode||auto;
 $('#phase').textContent=mode?actions[mode-1].textContent+' · '+phases[s.phase]:moving?'수동 이동 중':'대기';
 id=s.id;
 s.axes.forEach(([now,goal,min,max,pin,home],i)=>{
  const r=rows[i];
  r.start=now<0;
  r.label.textContent='GPIO '+pin+' · '+(now<0?'대기':now===goal?now+'°':now+'° → '+goal+'°');
  r.apply.textContent=r.start?'시작':'적용';
  if(changed||reset){
   r.slider.min=min;r.slider.max=max;r.slider.disabled=false;
   r.limits.innerHTML='<div>'+min+'°</div><div>'+max+'°</div>';
   const choices=i===2?[['닫기',min],['중앙',home],['열기',max]]:[[i===3?'중앙':'기준',home]];
   r.quick.replaceChildren();
   for(const [title,value] of choices){
    const b=document.createElement('button');
    b.textContent=title+' '+value+'°';
    b.onclick=()=>{r.slider.value=value;r.show()};
    r.quick.append(b);
   }
   r.slider.value=goal<0?home:goal;r.show();
  }
  if(mode){r.slider.value=goal;r.show()}
 });
 online=true;$('#link').textContent='연결됨';
}
function buttons(){
 field('auto').disabled=!auto&&(!live||!online||busy||moving||!!mode);
 field('toggle').disabled=auto||!live&&!field('toggle').dataset.ready;
 for(const k of settings)field(k).disabled=busy||!online||auto||!!mode||moving;

 rows.forEach(r=>r.apply.disabled=busy||!online||auto||!!mode);
 actions.forEach((b,i)=>{
  b.disabled=busy||!online||auto||!!mode||moving;
  b.classList.toggle('active',i+1===mode);
 });
}
async function request(path,data){
 const c=new AbortController(),timer=setTimeout(()=>c.abort(),2200);
 try{
  const opt={signal:c.signal,cache:'no-store'};
  if(data){opt.method='POST';opt.body=new URLSearchParams(data)}
  const res=await fetch(path,opt);
  if(!res.ok)throw Error(res.status);
  return await res.json();
 }finally{clearTimeout(timer)}
}
async function send(path,data){
 const token=++seq;
 busy=true;buttons();msg('명령 전송 중…');
 try{
  const s=await request(path,data);
  if(token!==seq)return;
  paint(s,path==='/hold');
  msg(path==='/hold'?'멈춤 · 마지막 출력 유지':'');
 }catch(e){
  if(token===seq){online=false;$('#link').textContent='확인 중';msg('명령 미확인 · 축 상태와 연결을 확인하세요.')}
 }finally{if(token===seq){busy=false;buttons()}}
}
$('#hold').onclick=()=>send('/hold',{});
async function poll(){
 if(busy||reading||document.hidden)return;
 reading=true;const token=seq;
 try{
  const s=await request('/state');
  if(token===seq)paint(s,false);
 }catch(e){if(token===seq){online=false;$('#link').textContent='연결 끊김'}}
 finally{reading=false;buttons()}
}
poll();setInterval(poll,600);
</script><script src="/tf.min.js"></script><script>
(()=>{

const $=id=>document.getElementById(id),note=t=>$('note').textContent=t;
const names=['파랑','빨강','빈거'],colors=['#71b4ff','#ff8388','#75eacf'];
const bars=document.querySelectorAll('#vision progress'),values=document.querySelectorAll('#vision b');
const view=$('view'),crop=document.createElement('canvas');
crop.width=crop.height=224;
let model,paused=false;
async function read(path,type,body){
 const ctrl=new AbortController(),timer=setTimeout(()=>ctrl.abort(),path==='/weights.bin'?60000:5000);
 try{
  const res=await fetch(path,{method:body?'POST':'GET',body,cache:'no-store',signal:ctrl.signal});
  if(!res.ok)throw Error(await res.text()||path);
  if(type==='blob')return {blob:await res.blob(),frame:res.headers.get('X-Frame')};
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
  const currentId=id;
  const {blob,frame}=await read('/jpg','blob');
  const url=URL.createObjectURL(blob);
  try{
   const img=new Image();img.src=url;await img.decode();
   if(paused||document.hidden)return;
   paint(img);
  }finally{URL.revokeObjectURL(url)}
  const scores=predict(),best=show(scores);
  note('휴대폰에서 분류 중');
  try{
   if(!busy&&currentId===id&&frame){
    const s=await read('/prediction','json',new URLSearchParams({id,frame,class:best+1,score:Math.floor(1000*scores[best])}));
    live=true;buttons();
   }
  }catch(e){live=false;buttons();if(!paused)note('결과 동기화 중…')}
 }catch(e){
  if(!paused){
   live=false;buttons();$('label').textContent='연결 대기';$('score').textContent='';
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
  $('toggle').dataset.ready='1';$('toggle').disabled=false;
  $('toggle').onclick=()=>{paused=!paused;live=false;buttons();$('toggle').textContent=paused?'다시 시작':'일시 정지';note(paused?'일시 정지 · 마지막 결과':'영상 수신 중…')};
  note('USB 카메라 영상 대기');loop();
 }catch(e){$('toggle').dataset.ready='1';note(e.message+' · 보드 Wi-Fi 확인 후 다시 시도하세요.');$('toggle').disabled=false;$('toggle').textContent='새로고침';$('toggle').onclick=()=>location.reload()}
}
start();
})();
</script></html>)ARM";
