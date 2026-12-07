#pragma once
#include <Arduino.h>

const char kConfiguratorPage[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Keychain Camera</title><style>
:root{color-scheme:dark;font:16px system-ui;background:#17191b;color:#ededed}
body{margin:0;overflow:hidden}main{box-sizing:border-box;max-width:760px;height:100vh;height:100dvh;margin:auto;padding:16px;display:flex;flex-direction:column;gap:8px}header,nav,.row,.actions{display:flex;gap:12px;align-items:center;flex-wrap:wrap}
header{justify-content:space-between}h1{font-size:1.4rem;margin:0}h2{font-size:1.1rem}
button,select,input:not([type=range]){background:#272b2e;color:inherit;border:1px solid #51585d;padding:8px 12px;border-radius:6px;font:inherit}
button{cursor:pointer}a.download{text-decoration:none}button.primary{background:#b8e092;color:#182015;border-color:#b8e092;font-weight:650}
button:disabled{opacity:.5;cursor:wait}.panel{background:#202326;border:1px solid #353a3d;padding:16px;border-radius:9px}
#settings{display:flex;flex:1;flex-direction:column;min-height:0;gap:8px}
.previewPanel{flex:none;display:grid;gap:6px;justify-items:center}
.preview{width:auto;max-width:100%;height:min(38vh,310px);height:min(38dvh,310px);background:#101112;display:block;aspect-ratio:4/3;object-fit:contain}
.controlsPanel,#photos{flex:1;min-height:0;overflow:auto;overscroll-behavior:contain}
.previewPanel .actions{justify-content:center}
.filmShelf{display:grid;grid-template-columns:repeat(auto-fill,minmax(96px,1fr));gap:9px;margin-bottom:16px}
button.film{display:grid;grid-template-rows:58px auto;align-items:start;justify-items:center;gap:5px;padding:8px 4px;font-size:.75rem;line-height:1.2;text-align:center}
.film[aria-pressed=true]{border-color:#b8e092;background:#303a2d}
.canister{position:relative;display:block;width:38px;height:47px;margin-top:7px;border-radius:5px;background:linear-gradient(90deg,#0007,transparent 35% 72%,#0005),linear-gradient(#333 12%,var(--label) 12% 82%,#161819 82%);box-shadow:1px 3px 4px #0007}
.canister::before{content:'';position:absolute;width:17px;height:6px;top:-5px;left:10px;background:#353839;border-radius:3px 3px 0 0}
.canister::after{content:'';position:absolute;inset:17px 5px auto;height:4px;border-block:2px solid #ffffff85}
.film .spinner{position:absolute;align-self:start;justify-self:end}
summary{cursor:pointer;padding:10px 0}
div.slider{display:grid;grid-template-columns:85px 1fr 36px;align-items:center;gap:8px;margin:9px 0}
input[type=range]{accent-color:#b8e092;min-width:0;width:100%}output{text-align:right;font-variant-numeric:tabular-nums}
#curve{width:100%;max-height:170px;background:#141619;touch-action:pan-y;display:block}.hint,#status{color:#c3c9c4;font-size:.9rem}
#gallery{display:grid;gap:8px}.roll{background:#202326;border:1px solid #353a3d;border-radius:8px}
.rollHeader,.rollActions{display:flex;align-items:center;gap:6px}.rollHeader{padding:5px 8px}
.rollToggle{display:flex;align-items:center;gap:9px;flex:1;text-align:left;background:transparent;border:0}
.rollActions button{font-size:.8rem;padding:5px 8px}
.rollIcon{display:inline-block;width:15px;height:18px;box-sizing:border-box;border:2px solid #89958d;border-radius:4px;background:linear-gradient(transparent 32%,#89958d 32% 68%,transparent 68%);position:relative}
.rollIcon::before{content:'';position:absolute;width:5px;height:3px;top:-4px;left:3px;background:#89958d;border-radius:1px}
.rollPhotos{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;padding:0 8px 8px}
.rollPhotos img{display:block;width:100%;aspect-ratio:4/3;object-fit:contain;background:#111;border-radius:4px}
#timer{font-variant-numeric:tabular-nums;margin-left:auto}.slider{touch-action:pan-y}.slider input{touch-action:pan-y}@media(pointer:coarse){.slider input{pointer-events:none}}
#status{margin:0}#status:empty{display:none}
.spinner{display:inline-block;width:.8em;height:.8em;border:2px solid currentColor;border-right-color:transparent;border-radius:100%;animation:spin .65s linear infinite;margin-right:6px}
@keyframes spin{to{transform:rotate(360deg)}}[hidden]{display:none!important}
@media(max-width:480px){main{padding:8px}.panel{padding:10px}header,nav{gap:6px}h1{font-size:1.15rem}nav button{padding:6px 8px}}
</style></head><body><main>
<header><h1>Keychain Camera</h1><nav><button id="showSettings">Configure</button><button id="showPhotos">Photos</button></nav><time id="timer" aria-label="Wi-Fi time remaining">--:--</time></header>
<p id="status" role="status" aria-live="polite"></p>
<section id="settings">
<div class="previewPanel"><img id="syncedPhoto" class="preview" alt="Camera preview" hidden><canvas id="preview" class="preview" width="640" height="480" aria-label="Image preview"></canvas>
<div class="actions"><button class="primary" id="capture">Capture</button></div></div>
<div class="panel controlsPanel"><div id="films" class="filmShelf" role="group" aria-label="Film looks"></div>
<details><summary>Advanced options</summary><div class="row"><label for="preset">Preset</label><select id="preset"></select><button id="use">Use preset</button></div>
<div id="sliders"></div><h2>Tone curve</h2><canvas id="curve" width="400" height="170" aria-label="Tone curve. The three points can also be adjusted with the sliders below."></canvas>
<div id="points"></div><div class="actions"><button id="reset">Reset to Default</button></div>
<h2>Save preset</h2><div class="row"><input id="name" maxlength="20" placeholder="Preset name" aria-label="Preset name"><button id="save">Save as active</button></div>
<p class="hint">Default is read-only. Zeroed adjustments and a diagonal curve give the built-in Fast color look.</p></details></div></section>
<section id="photos" hidden><div class="row"><h2>Photos</h2><button id="refresh">Refresh</button></div><div id="gallery"></div><p id="empty" class="hint"></p></section>
</main><script>
const $=id=>document.getElementById(id);
const fields={warmth:['Warmth',-15,15],tint:['Tint',-15,15],red:['Red',-15,15],green:['Green',-15,15],blue:['Blue',-15,15],contrast:['Contrast',-10,10],sharpness:['Sharpness',-3,3],q1:['Shadows',0,50],q2:['Midtones',25,75],q3:['Highlights',50,100]};
const defaults={warmth:0,tint:0,red:0,green:0,blue:0,contrast:0,sharpness:0,q1:25,q2:50,q3:75,monochrome:0};
let state, base, token, sample, monochrome=0, busy=false, drag=0, scheduled=false, previewSerial=0;
function status(text){$('status').textContent=text;}
async function api(path,data){const method=data===undefined?'GET':'POST';const opts={method,cache:'no-store'};if(method==='POST'){opts.headers={'X-Camera-Token':token};opts.body=new URLSearchParams(data);}
 const r=await fetch(path,opts);if(!r.ok)throw Error(await r.text()||r.statusText);return r;}
async function work(button,task){if(busy)return;busy=true;document.querySelectorAll('button').forEach(b=>b.disabled=true);const spin=document.createElement('span');spin.className='spinner';spin.setAttribute('aria-hidden','true');button.prepend(spin);try{await task();}catch(e){status(e.message);}finally{spin.remove();busy=false;document.querySelectorAll('button').forEach(b=>b.disabled=false);}}
function settings(){return {...Object.fromEntries(Object.keys(fields).map(k=>[k,+$(k).value])),monochrome};}
function sameRecipe(a,b){return Object.keys(defaults).every(k=>a[k]===b[k]);}
function setControls(values){for(const k in fields)$(k).value=values[k];monochrome=values.monochrome;update();}
function controls(){
 for(const [k,[title,min,max]] of Object.entries(fields)){
  const row=document.createElement('div'),label=document.createElement('span'),input=document.createElement('input'),out=document.createElement('output');
  row.className='slider';label.textContent=title;
  Object.assign(input,{type:'range',min,max,id:k});input.setAttribute('aria-label',title);out.id=k+'Out';
  row.append(label,input,out);$(k[0]==='q'?'points':'sliders').append(row);
  const change=()=>{if(k[0]==='q')clampPoint(+k[1]);update();};
  input.addEventListener('input',change);
  let start;
  row.addEventListener('pointerdown',e=>{
   if(e.pointerType!=='touch')return;
   const bounds=input.getBoundingClientRect();
   if(e.clientX>=bounds.left&&e.clientX<=bounds.right)start={id:e.pointerId,x:e.clientX,y:e.clientY,bounds,drag:false};
  });
  row.addEventListener('pointermove',e=>{
   if(!start||e.pointerId!==start.id)return;
   const dx=Math.abs(e.clientX-start.x),dy=Math.abs(e.clientY-start.y);
   if(!start.drag){
    if(dy>8&&dy>=dx){start=null;return;}
    if(dx<10||dx<=dy*1.3)return;
    start.drag=true;
   }
   const ratio=Math.max(0,Math.min(1,(e.clientX-start.bounds.left)/start.bounds.width));
   input.value=Math.round(min+(max-min)*ratio);change();
  });
  for(const event of ['pointerup','pointercancel'])row.addEventListener(event,e=>{if(start&&e.pointerId===start.id)start=null;});
 }
}
function points(s){return [0,s.q1,s.q2,s.q3,100];}
function clampPoint(i){const p=points(settings());$('q'+i).value=Math.max(p[i-1],Math.min(p[i+1],p[i]));}
function curve(s){const c=$('curve'),x=c.getContext('2d'),w=c.width,h=c.height,p=points(s);x.clearRect(0,0,w,h);
 x.strokeStyle='#43484c';x.beginPath();for(let i=0;i<=4;i++){x.moveTo(i*w/4,0);x.lineTo(i*w/4,h);x.moveTo(0,i*h/4);x.lineTo(w,i*h/4);}x.stroke();
 x.strokeStyle='#b8e092';x.lineWidth=2;x.beginPath();p.forEach((y,i)=>{const px=i*w/4,py=h-y*h/100;i?x.lineTo(px,py):x.moveTo(px,py);});x.stroke();x.lineWidth=1;x.fillStyle='#b8e092';for(let i=1;i<4;i++){x.beginPath();x.arc(i*w/4,h-p[i]*h/100,5,0,Math.PI*2);x.fill();}}
function interpolate(p,x){const i=Math.min(3,Math.floor(x/25));return p[i]+(p[i+1]-p[i])*(x-i*25)/25;}
function inverse(p,y){for(let i=0;i<4;i++)if(y<=p[i+1])return i*25+(p[i+1]===p[i]?0:25*(y-p[i])/(p[i+1]-p[i]));return 100;}
function paint(){scheduled=false;if(!sample)return;const s=settings(),p=points(s),b=points(base),c=$('preview'),x=c.getContext('2d');
 const showOriginal=sameRecipe(s,base);
 $('syncedPhoto').hidden=!showOriginal;c.hidden=showOriginal;
 if(showOriginal)return;
 const next=new ImageData(new Uint8ClampedArray(sample.data),c.width,c.height),d=next.data,o=sample.data,w=c.width;
 const delta=k=>s[k]-base[k], gain=[1+(delta('red')+delta('warmth'))/100,1+(delta('green')-delta('tint'))/100,1+(delta('blue')-delta('warmth'))/100];
 const table=new Uint8ClampedArray(256);for(let i=0;i<256;i++){const y=Math.max(0,Math.min(100,50+(i/2.55-50)*(1+delta('contrast')/35)));table[i]=2.55*interpolate(p,inverse(b,y));}
 const lum=i=>(o[i]*.299+o[i+1]*.587+o[i+2]*.114), sharp=delta('sharpness')*.13;
 for(let i=0;i<d.length;i+=4){const off=(i/4)%w;let edge=0;if(sharp&&off>0&&off<w-1&&i>=w*4&&i<d.length-w*4)edge=(lum(i)-(lum(i-4)+lum(i+4)+lum(i-w*4)+lum(i+w*4))/4)*sharp;for(let j=0;j<3;j++)d[i+j]=table[o[i+j]]*gain[j]+edge;
  if(s.monochrome){const gray=.299*d[i]+.587*d[i+1]+.114*d[i+2];d[i]=d[i+1]=d[i+2]=gray;}}
 x.putImageData(next,0,0);}
function update(){const s=settings();for(const k in fields)$(k+'Out').value=s[k];curve(s);
 if(state){
  const selected=state.selected===0?state.presets[0]:state.films.find(film=>film.id===state.selected);
  for(const film of $('films').children)film.setAttribute('aria-pressed',!!selected&&+film.dataset.id===selected.id&&sameRecipe(s,selected.recipe));
 }
 if(!scheduled){scheduled=true;requestAnimationFrame(paint);}}
function dragCurve(e){if(!drag)return;const r=$('curve').getBoundingClientRect();$('q'+drag).value=Math.round(100*(1-(e.clientY-r.top)/r.height));clampPoint(drag);update();}
$('curve').onpointerdown=e=>{if(e.pointerType==='touch')return;const r=e.target.getBoundingClientRect();drag=Math.min(3,Math.max(1,Math.round(4*(e.clientX-r.left)/r.width)));e.target.setPointerCapture(e.pointerId);dragCurve(e);};
$('curve').onpointermove=dragCurve;$('curve').onlostpointercapture=()=>drag=0;
async function showImage(recipe){
 const im=new Image();
 await new Promise((resolve,reject)=>{im.onload=resolve;im.onerror=()=>reject(Error('The camera preview could not be loaded. Try syncing again.'));im.src='/api/preview?frame='+Date.now()+'-'+(++previewSerial);});
 im.id='syncedPhoto';im.className='preview';im.alt='Camera preview';$('syncedPhoto').replaceWith(im);
 const c=$('preview'),x=c.getContext('2d',{willReadFrequently:true});
 x.drawImage(im,0,0,c.width,c.height);sample=x.getImageData(0,0,c.width,c.height);
 base=recipe;
 $('syncedPhoto').hidden=false;c.hidden=true;update();
}
function renderFilms(){
 const films=[{...state.presets[0],color:'#6b7468'},...state.films];
 for(const film of films){
  const button=document.createElement('button'),icon=document.createElement('span');
  button.className='film';button.dataset.id=film.id;
  icon.className='canister';icon.style.setProperty('--label',film.color);icon.setAttribute('aria-hidden','true');
  button.append(icon,document.createTextNode(film.name));
  button.onclick=()=>work(button,()=>usePreset(film.id));
  $('films').append(button);
 }
}
async function loadState(){
 state=await (await api('/api/state')).json();token=state.token;
 const select=$('preset');select.replaceChildren(new Option('Choose a preset',''));
 for(const p of state.presets)select.add(new Option(p.name,p.id));
 select.value=state.presets.some(p=>p.id===state.selected)?state.selected:'';
 if(!$('films').hasChildNodes())renderFilms();
 setControls(state.current);
}
async function capturePreview(){const s=settings();status('');await api('/api/sync',s);await showImage(s);}
async function usePreset(id){status('');await api('/api/use',{id});await loadState();await showImage(state.current);}
function previewControls(recipe,button){
 setControls(recipe);
 // A monochrome JPEG cannot preview color adjustments until the sensor captures in color.
 if(base&&base.monochrome&&!recipe.monochrome)work(button,capturePreview);
}
$('capture').onclick=()=>work($('capture'),capturePreview);
$('preset').onchange=()=>{const p=state.presets.find(p=>String(p.id)===$('preset').value);if(p)previewControls(p.recipe,$('use'));};
$('reset').onclick=()=>previewControls(defaults,$('reset'));
$('use').onclick=()=>{if($('preset').value!=='')work($('use'),()=>usePreset($('preset').value));};
$('save').onclick=()=>work($('save'),async()=>{const name=$('name').value.trim();if(!name)throw Error('Enter a preset name.');if(state.presets.some(p=>p.id&&p.name.toLowerCase()===name.toLowerCase())&&!confirm('Overwrite this preset?'))return;
 const s=settings();await api('/api/save',{...s,name});await loadState();await showImage(state.current);$('name').value='';status('Preset saved and active.');});
function photoUrl(name){return '/api/photo?name='+encodeURIComponent(name);}
const crcTable=Uint32Array.from({length:256},(_,i)=>{for(let bit=0;bit<8;bit++)i=(i>>>1)^((i&1)?0xedb88320:0);return i;});
function crc32(bytes){let c=0xffffffff;for(const b of bytes)c=crcTable[(c^b)&255]^(c>>>8);return (c^0xffffffff)>>>0;}
function zipPhotos(files){
 const parts=[],directory=[],encoder=new TextEncoder();let offset=0,dirSize=0;
 for(const {name,bytes} of files){
  const label=encoder.encode(name),crc=crc32(bytes);
  const local=new DataView(new ArrayBuffer(30)),entry=new DataView(new ArrayBuffer(46));
  local.setUint32(0,0x04034b50,true);local.setUint16(4,20,true);local.setUint16(12,33,true);
  local.setUint32(14,crc,true);local.setUint32(18,bytes.length,true);local.setUint32(22,bytes.length,true);local.setUint16(26,label.length,true);
  entry.setUint32(0,0x02014b50,true);entry.setUint16(4,20,true);entry.setUint16(6,20,true);entry.setUint16(14,33,true);
  entry.setUint32(16,crc,true);entry.setUint32(20,bytes.length,true);entry.setUint32(24,bytes.length,true);entry.setUint16(28,label.length,true);entry.setUint32(42,offset,true);
  parts.push(local.buffer,label,bytes);directory.push(entry.buffer,label);
  offset+=30+label.length+bytes.length;dirSize+=46+label.length;
 }
 const end=new DataView(new ArrayBuffer(22));
 end.setUint32(0,0x06054b50,true);end.setUint16(8,files.length,true);end.setUint16(10,files.length,true);end.setUint32(12,dirSize,true);end.setUint32(16,offset,true);
 return new Blob([...parts,...directory,end.buffer],{type:'application/zip'});
}
async function developRoll(roll,names){
 const files=[];
 for(const name of names){
  status('Developing roll '+roll+' · '+(files.length+1)+' of '+names.length);
  const response=await api(photoUrl(name));
  files.push({name,bytes:new Uint8Array(await response.arrayBuffer())});
 }
 const url=URL.createObjectURL(zipPhotos(files)),link=document.createElement('a');
 link.href=url;link.download='Roll-'+roll+'.zip';document.body.append(link);link.click();link.remove();
 setTimeout(()=>URL.revokeObjectURL(url),60000);status('');
}
function rollGroup(number,names){
 const roll=document.createElement('section'),row=document.createElement('div'),toggle=document.createElement('button'),
 icon=document.createElement('span'),actions=document.createElement('div'),grid=document.createElement('div'),
 develop=document.createElement('button'),remove=document.createElement('button');
 roll.className='roll';row.className='rollHeader';toggle.className='rollToggle';icon.className='rollIcon';
 icon.setAttribute('aria-hidden','true');toggle.append(icon,document.createTextNode('Roll '+number));
 toggle.setAttribute('aria-expanded','false');toggle.setAttribute('aria-controls','roll-'+number);
 actions.className='rollActions';actions.hidden=true;grid.className='rollPhotos';grid.id='roll-'+number;grid.hidden=true;
 develop.textContent='Develop';remove.textContent='Delete';
 actions.append(develop,remove);row.append(toggle,actions);roll.append(row,grid);
 toggle.onclick=()=>{
  const open=grid.hidden;
  toggle.setAttribute('aria-expanded',open);grid.hidden=!open;actions.hidden=!open;
  if(open&&!grid.hasChildNodes())for(const name of names){const image=document.createElement('img');image.src=photoUrl(name);image.alt=name;image.loading='lazy';grid.append(image);}
 };
 develop.onclick=()=>work(develop,()=>developRoll(number,names));
 remove.onclick=()=>{if(confirm('Delete all photos in Roll '+number+'?'))work(remove,async()=>{
  await api('/api/roll/delete',{roll:number});await gallery();status('');
 });};
 return roll;
}
async function gallery(){
 const files=await (await api('/api/photos')).json(),rolls=new Map();
 for(const name of files.sort()){
  const number=Number(name.slice(4,10));
  if(!number)continue;
  const roll=Math.floor((number-1)/36)+1;
  if(!rolls.has(roll))rolls.set(roll,[]);
  rolls.get(roll).push(name);
 }
 $('gallery').replaceChildren(...Array.from(rolls.entries()).reverse().map(([number,names])=>rollGroup(number,names)));
 $('empty').textContent=rolls.size?'':state.sd?'No photos on the card.':'No microSD card mounted.';
}
$('showSettings').onclick=()=>{$('settings').hidden=false;$('photos').hidden=true;};
$('showPhotos').onclick=()=>work($('showPhotos'),async()=>{$('settings').hidden=true;$('photos').hidden=false;await gallery();});
$('refresh').onclick=()=>work($('refresh'),gallery);
let timerDeadline=null,timerPending=false;
function renderTimer(){
 if(timerDeadline===null)return;
 const seconds=Math.max(0,Math.ceil((timerDeadline-performance.now())/1000));
 $('timer').textContent=Math.floor(seconds/60)+':'+String(seconds%60).padStart(2,'0');
}
async function refreshTimer(){
 if(timerPending||busy)return;
 timerPending=true;
 try{const remaining=Number(await (await api('/api/timer')).text());
 if(Number.isFinite(remaining)){timerDeadline=performance.now()+remaining;renderTimer();}}
 catch{}finally{timerPending=false;}
}
setInterval(renderTimer,250);setInterval(refreshTimer,2000);
controls();setControls(defaults);work($('capture'),async()=>{await loadState();await capturePreview();}).then(refreshTimer);
</script></body></html>)PAGE";
