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
</style>
<header><div><small>ESP32-S3 / ARM V7</small><h1>로봇팔 조종</h1></div><div id="link">연결 중</div></header>
<aside><button id="hold">Ⅱ　전체 멈춤 · 자세 유지</button><div id="msg" role="status"></div></aside>
<p>버튼이나 슬라이더로 각도를 고른 후 시작 또는 적용을 누르세요. 표시값은 모터에 보낸 명령과 선택한 각도입니다.</p>
<main></main>
<article><section><strong>분류</strong><span id="phase" role="status">대기</span></section>
<p>색상을 누르면 물체를 옮겨 놓고 초기 자세로 돌아옵니다. 복귀가 끝날 때까지 화면을 켜 두세요.</p>
<div id="sort"><button disabled>초기</button><button id="blue" disabled>파랑</button><button id="red" disabled>빨강</button></div></article>
<p>첫 적용 시 해당 축이 바로 움직일 수 있습니다. 팔을 받치고 주변을 비워 주세요. 멈춤은 전원을 끄지 않습니다.</p>
<script>
const $=s=>document.querySelector(s), rows=[];
let id,seq=0,busy=false,online=false,reading=false;
let mode=0,moving=false;
const actions=Array.from($('#sort').children);
const phases=['대기','복귀 · 들기','복귀 · 회전','초기 자세','물체로 내리기','집기','들어 올리기','회전','내리기','놓기'];
actions.forEach((btn,i)=>btn.onclick=()=>{
 if(!online||busy||mode||moving)return;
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
  if(!online||busy||mode)return;
  if(r.start&&!confirm(name+' 축을 '+slider.value+'°로 시작할까요? 첫 동작은 빠를 수 있습니다.'))return;
  send('/move',{axis:i,angle:slider.value,id,start:r.start?1:0});
 };
});
function paint(s,reset){
 const changed=id!==s.id;
 mode=s.mode;
 moving=s.axes.some(([now,goal])=>now!==goal);
 $('main').inert=!!mode;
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
 rows.forEach(r=>r.apply.disabled=busy||!online||!!mode);
 actions.forEach((b,i)=>{
  b.disabled=busy||!online||!!mode||moving;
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
  msg(path==='/hold'?'멈춤 명령 수신 · 마지막 출력 유지':'명령 수신 완료');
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
poll();setInterval(poll,700);
</script></html>)ARM";
