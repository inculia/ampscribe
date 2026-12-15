'use strict';
const el = id => document.getElementById(id);
const canvas = el('wave'), ctx = canvas.getContext('2d');
const choices = {stock:{part:0,amp:1,last:1},compare:{part:0,amp:3,last:3}};
let mode = 'stock', loop = true, playing = false, playhead = 0;
let audio, output, active = null, serial = 0, raf = 0;
const cache = new Map();
const selected = () => choices[mode];
const item = () => catalog[mode][selected().part];
const pressed = (node,value) => node.setAttribute('aria-pressed',String(value));
const reference = () => mode==='stock'?0:1;
const twoDigits = i => String(i).padStart(2,'0');

function now() {
  if (!active) return playhead;
  const value = Math.max(0,audio.currentTime-active.start)+active.offset;
  return loop ? value%active.length : Math.min(active.length,value);
}

function stopNode() {
  if (!active) return;
  const old = active, time = audio.currentTime;
  old.node.onended = null;
  old.gain.gain.cancelScheduledValues(time);
  old.gain.gain.setValueAtTime(old.gain.gain.value,time);
  old.gain.gain.linearRampToValueAtTime(0,time+.013);
  old.node.stop(time+.016);
  active = null;
}

async function buffer(clip) {
  if (cache.has(clip.file)) return cache.get(clip.file);
  const binary = atob(clip.audio), bytes = new Uint8Array(binary.length);
  for (let j=0;j<bytes.length;j++) bytes[j]=binary.charCodeAt(j);
  const decoded = await audio.decodeAudioData(bytes.buffer);
  // Only decoded tracks take PCM space. Keep rapid comparisons responsive.
  if (cache.size>=6) cache.delete(cache.keys().next().value);
  cache.set(clip.file,decoded);
  return decoded;
}

async function start(position) {
  const token = ++serial;
  playing=true;
  el('status').textContent='';
  el('play').textContent='Ⅱ　停止';
  try {
    if (!audio) {
      audio=new AudioContext();
      output=audio.createGain();
      output.gain.value=Number(el('volume').value)/100;
      output.connect(audio.destination);
    }
    const row=item(), clip=row.files[selected().amp];
    await audio.resume();
    if (token!==serial) return;
    const data=await buffer(clip);
    if (token!==serial) return;
    // Read the previous clock after decoding so a mid-note switch keeps time.
    let t=position===undefined?now():position;
    const length=Math.min(data.duration,row.duration);
    if (t>=length-.005) t=0;
    stopNode();
    const node=audio.createBufferSource(), gain=audio.createGain();
    node.buffer=data;
    node.loop=loop;
    node.loopEnd=length;
    node.connect(gain).connect(output);
    const when=audio.currentTime;
    gain.gain.setValueAtTime(0,when);
    gain.gain.linearRampToValueAtTime(1,when+.013);
    active={node,gain,start:when,offset:t,length};
    node.onended=()=>{
      if (active && active.node===node && !loop && serial===token) {
        active=null;
        pause(0);
      }
    };
    node.start(when,t);
    draw();
  } catch(error) {
    if (token!==serial) return;
    pause(0);
    el('status').textContent='再生できませんでした。保存した HTML を Edge または Chrome で開いてください。';
  }
}

function pause(position) {
  playhead=position===undefined?now():position;
  ++serial;
  stopNode();
  playing=false;
  el('play').textContent='▶　再生';
  draw();
}

function seek(position) {
  playhead=Math.min(item().duration,Math.max(0,position));
  if (playing) start(playhead);
  else draw();
}

function draw() {
  cancelAnimationFrame(raf);
  const t=now(), row=item(), ratio=Math.min(1,t/row.duration);
  const w=canvas.width,h=canvas.height;
  ctx.clearRect(0,0,w,h);
  const step=w/row.wave.length;
  for (let k=0;k<row.wave.length;k++) {
    const height=Math.max(2,h*.83*row.wave[k]/100);
    ctx.fillStyle=k/row.wave.length<ratio?'#87d8ff':'#3d6178';
    ctx.fillRect(k*step,(h-height)/2,Math.max(1,step*.69),height);
  }
  ctx.fillStyle='#ffcb83';
  ctx.fillRect(Math.min(w-2,ratio*w),0,Math.max(2,devicePixelRatio*1.5),h);
  el('current').textContent=t.toFixed(1);
  el('progress').value=t;
  el('progress').setAttribute('aria-valuetext',t.toFixed(1)+' 秒');
  if (playing) raf=requestAnimationFrame(draw);
}

function resize() {
  canvas.width=Math.round(canvas.clientWidth*devicePixelRatio);
  canvas.height=Math.round(canvas.clientHeight*devicePixelRatio);
  draw();
}

function refresh() {
  const row=item(), state=selected(), comparing=mode==='compare';
  const base=state.amp===reference();
  el('name').textContent=row.title;
  el('tone').textContent=row.labels[state.amp];
  el('type').textContent=comparing?'REFERENCE MATCH':'AMP SELECT';
  el('tip').textContent=row.tip;
  el('source').textContent=row.source;
  el('total').textContent=row.duration.toFixed(1);
  el('progress').max=row.duration;
  el('versus').textContent=base?'元の音色へ':comparing?'お手本と比較':'生音と比較';
  pressed(el('versus'),base);
  el('select').value=state.part;
  for (const [i,node] of Array.from(el('parts').children).entries())
    pressed(node,state.part===i);
  for (const [i,node] of Array.from(el('amps').children).entries()) {
    pressed(node,state.amp===i);
    node.querySelector('small').textContent=row.notes[i];
  }
  draw();
}

function changeAmp(i) {
  const state=selected();
  if (state.amp===i) return;
  if (i!==reference()) state.last=i;
  state.amp=i;
  if (playing) start();
  refresh();
}

function changePart(i) {
  const state=selected();
  if (i===state.part) return;
  state.part=i;
  seek(0);
  refresh();
}

function choice(i,label,click,note) {
  const b=document.createElement('button'), index=document.createElement('span');
  index.className='index';
  index.textContent=i;
  index.setAttribute('aria-hidden','true');
  b.append(index);
  if (note!==undefined) {
    const group=document.createElement('span'),title=document.createElement('b');
    title.textContent=label;
    if (mode==='stock' && Number(i)>8) {
      const tag=document.createElement('em');
      tag.textContent='NEW';
      title.append(tag);
    }
    const description=document.createElement('small');
    description.textContent=note;
    group.append(title,description);
    b.append(group);
  } else b.append(document.createTextNode(label));
  b.addEventListener('click',click);
  return b;
}

function show(next) {
  pause(0);
  mode=next;
  const comparing=mode==='compare',rows=catalog[mode],row=item();
  pressed(el('compare'),comparing);pressed(el('stock'),!comparing);
  el('leftTitle').textContent=comparing?'お手本を選ぶ':'演奏を選ぶ';
  el('rightTitle').textContent=comparing?'演奏補正の前後を比べる':'アンプを選ぶ';
  el('selectLabel').textContent=comparing?'お手本':'演奏';
  el('partsCount').textContent=twoDigits(rows.length)+(comparing?' REFERENCES':' PARTS');
  el('modelCount').textContent=comparing?'SAME DI':'11 AMPS + DI';
  el('parts').replaceChildren();el('select').replaceChildren();el('amps').replaceChildren();
  rows.forEach((r,i)=>{
    el('parts').append(choice(twoDigits(i+1),r.title,()=>changePart(i)));
    el('select').append(new Option(r.title,String(i)));
  });
  row.labels.forEach((name,i)=>{
    el('amps').append(choice(i?twoDigits(i):'IN',name,()=>changeAmp(i),row.notes[i]));
  });
  refresh();
}

el('stock').onclick=()=>show('stock');
el('compare').onclick=()=>show('compare');
el('play').onclick=()=>playing?pause():start(playhead);
el('reset').onclick=()=>seek(0);
el('versus').onclick=()=>changeAmp(selected().amp===reference()?selected().last:reference());
el('loop').onclick=()=>{
  const position=now();
  loop=!loop;
  pressed(el('loop'),loop);
  if (playing) start(position);
};
el('progress').oninput=event=>seek(Number(event.target.value));
el('select').onchange=event=>changePart(Number(event.target.value));
el('volume').oninput=event=>{
  if (output) output.gain.setTargetAtTime(Number(event.target.value)/100,audio.currentTime,.015);
};
document.addEventListener('keydown',event=>{
  if (event.repeat||event.altKey||event.ctrlKey||event.metaKey||
      event.target.closest('input,select,summary,a')) return;
  if (event.code==='Space' && !event.target.closest('button')) {
    event.preventDefault();el('play').click();
  }
  if (event.code==='KeyD') el('versus').click();
});
show('stock');
window.addEventListener('resize',resize);
resize();
