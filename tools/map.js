'use strict';
const mapText=(zh,en)=>document.documentElement.lang==='en'?en:zh;
const $ = id => document.getElementById(id);
const ranges = [25,45,90,120], colors = ['#0a1125','#264b61','#45527d','#98afcc'];
const c = document.querySelector('canvas').getContext('2d');
const layer = document.createElement('canvas');
layer.width=layer.height=224;
const g=layer.getContext('2d',{willReadFrequently:true});
let atlas, local=[], circle=false, km=45, ready=false, revision=0, packet=null, busy=false;
let viewMap=false, geoRevision=0;
const rad=Math.PI/180;
const {sin,cos,atan2,hypot}=Math;

async function transform(bytes,stream){
  const body=new Blob([bytes]).stream().pipeThrough(stream);
  return new Uint8Array(await new Response(body).arrayBuffer());
}
function crc32(bytes){
  let crc=-1;
  for(const byte of bytes){
    crc^=byte;
    for(let k=0;k<8;k++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);
  }
  return (~crc)>>>0;
}
function project(lat,lon,radius){
  const a=lat*rad;
  return (lng,latitude)=>{
    const b=latitude*rad,dl=(lng-lon)*rad;
    const x=cos(b)*sin(dl),y=cos(a)*sin(b)-sin(a)*cos(b)*cos(dl);
    const d=hypot(x,y),z=sin(a)*sin(b)+cos(a)*cos(b)*cos(dl);
    const k=d?6371*atan2(d,z)/d*107/radius:0;
    return [112+x*k,112-y*k];
  };
}

// AA1/RC3 square-map extension. Rasterize glyphs here, so the device
// only needs a bounded mask, not fonts or an on-board text shaper.
const overlay=document.createElement('canvas');
overlay.width=overlay.height=224;
const ink=overlay.getContext('2d');
function smoothTiles(names){
  const bytes=new Uint8Array(4096);
  const scale=8,h=18,placed=[[112,112,7]],seen=new Set();
  const tile=document.createElement('canvas');
  const ctx=tile.getContext('2d',{willReadFrequently:true});
  const font='600 12.5px "Avenir Next",system-ui,sans-serif';
  let offset=1;
  for(const [name,px,py] of names){
    if(seen.has(name)||bytes[0]>=12)continue;
    ctx.font=font;ctx.letterSpacing='.15px';
    const w=2*Math.ceil(ctx.measureText(name).width/2+2.5);
    if(w>202||offset+4+w*h>bytes.length)continue;
    const x=Math.round(px),origin=Math.round(py);
    if(x<w/2+5||x>219-w/2)continue;
    const y=[origin,origin-18,origin+18].find(y=>y>=18&&y<=206&&
      !placed.some(([a,b,width])=>Math.abs(x-a)<w/2+width+2&&Math.abs(y-b)<18));
    if(y===undefined)continue;
    placed.push([x,y,w/2]);seen.add(name);
    tile.width=w*scale;tile.height=h*scale;
    ctx.scale(scale,scale);ctx.font=font;ctx.letterSpacing='.15px';
    ctx.fillStyle='#fff';ctx.textAlign='center';ctx.fillText(name,w/2,13);
    const samples=ctx.getImageData(0,0,tile.width,tile.height).data;
    const a=new Float32Array(w*h);
    for(let j=0;j<h*scale;j++)for(let i=0;i<w*scale;i++)
      a[(j>>3)*w+(i>>3)]+=samples[4*(j*w*scale+i)+3]/(255*scale*scale);
    bytes[0]++;bytes.set([x-w/2,y-h/2,w,h],offset);offset+=4;
    for(let j=0;j<h;j++)for(let i=0;i<w;i++){
      let halo=0;
      for(let dy=-2;dy<=2;dy++)for(let dx=-2;dx<=2;dx++){
        if(i+dx<0||i+dx>=w||j+dy<0||j+dy>=h)continue;
        halo=Math.max(halo,a[(j+dy)*w+i+dx]*Math.max(0,1.4-.55*Math.hypot(dx,dy)));
      }
      const shadow=Math.min(15,Math.round(halo*16)),alpha=Math.round(15*Math.pow(a[j*w+i],.82));
      bytes[offset++]=shadow*16+alpha;
      if(!shadow&&!alpha)continue;
      const tx=x-w/2+i,ty=y-h/2+j;
      ink.fillStyle='rgba(8,14,34,'+shadow*16/255+')';ink.fillRect(tx,ty,1,1);
      ink.fillStyle='rgba(174,200,222,'+alpha/15+')';ink.fillRect(tx,ty,1,1);
    }
  }
  return bytes[0]?bytes:null;
}

function drawMap(lat,lon,smooth){
  ink.clearRect(0,0,224,224);
  const xy=project(lat,lon,km);
  const dy=km/100,dx=Math.min(180,dy/Math.max(.0001,cos(Math.min(90,Math.abs(lat)+dy)*rad)));
  const names=[];
  function path(points,level,flat=false){
    g.beginPath();
    let prev=null;
    for(let i=0;i<points.length;i+=flat?2:1){
      const pt=flat?[points[i]/1000,points[i+1]/1000]:points[i];
      if(!Array.isArray(pt)||!Number.isFinite(pt[0])||!Number.isFinite(pt[1]))continue;
      const [x,y]=xy(...pt);
      if(!prev || Math.abs(x-prev[0])>2000 || Math.abs(y-prev[1])>2000)g.moveTo(x,y);
      else g.lineTo(x,y);
      prev=[x,y];
    }
    g.lineWidth=level===0?0.95:level===1?1.35:1.15;
    g.strokeStyle=level===0?'#484848':level===1?'#555':'#aaa';g.stroke();
  }
  function name(text,point){
    if(!text || !Array.isArray(point) || !point.slice(0,2).every(Number.isFinite))return;
    const [x,y]=xy(...point);
    if(x>6 && x<218 && y>9 && y<215 && (!circle || hypot(x-112,y-112)<91))
      names.push([String(text).replace(/(.{2,})[市县区]$/,'$1').slice(0,14),x,y]);
  }
  g.fillStyle='#000';g.fillRect(0,0,224,224);
  if(atlas){
    for(const [level,left,bottom,right,top,pts] of atlas[0]){
      if(level===0 && !$('roads').checked)continue;
      if(bottom>(lat+dy)*1000 || top<(lat-dy)*1000)continue;
      if(![lon,lon-360,lon+360].some(l=>left<=(l+dx)*1000 && right>=(l-dx)*1000))continue;
      path(pts,level,true);
    }
  }
  function geometry(geom){
    if(!geom)return;
    const pts=geom.coordinates;
    switch(geom.type){
      case 'LineString':path(pts,2);break;
      case 'MultiLineString':case 'Polygon':for(const p of pts)path(p,2);break;
      case 'MultiPolygon':for(const poly of pts)for(const p of poly)path(p,2);break;
      case 'GeometryCollection':geom.geometries.forEach(geometry);break;
    }
  }
  for(const f of local){
    geometry(f.geometry);
    const props=f.properties||{};
    const en=props.name_en||props.NAME_EN||props['name:en'];
    const zh=props.name_zh||props['name:zh'];
    name((document.documentElement.lang==='en'?en:zh)||props.name||props.NAME||en||zh,f.geometry?.type==='Point'?f.geometry.coordinates:props.center||props.centroid);
  }
  names.sort((a,b)=>hypot(a[1]-112,a[2]-112)-hypot(b[1]-112,b[2]-112));
  if(atlas)for(const [label,x,y] of atlas[1])name(label,[x,y]);
  g.textAlign='center';g.textBaseline='middle';g.font='600 11px system-ui, sans-serif';
  let occupied=[[112,112,7]];
  const tiles=smooth?smoothTiles(names):null;
  if(!tiles)for(const [label,x,py] of names){
    const y=(Math.abs(x-112)<24 && Math.abs(py-112)<16)?(py<112?92:132):py;
    const half=Math.ceil(g.measureText(label).width/2)+2;
    if(occupied.length>11 || x<half+4 || x>220-half || y<15 || y>209 ||
       occupied.some(([a,b,w])=>Math.abs(x-a)<half+w+4 && Math.abs(y-b)<16))continue;
    occupied.push([x,y,half]);g.fillStyle='#000';g.fillRect(x-half,y-7,2*half,14);
    g.fillStyle='#fff';g.fillText(label,x,y);
  }
  const image=g.getImageData(0,0,224,224), data=image.data;
  const packed=new Uint8Array(224*224/4);
  const rgb=colors.map(s=>s.slice(1).match(/../g).map(n=>parseInt(n,16)));
  let count=0;
  for(let i=0;i<224*224;i++){
    const l=data[i*4],level=l>=186?3:l>=99?2:l>=32?1:0;
    if(level)count++;
    packed[i>>2]|=level<<((i&3)*2);
    data.set(rgb[level],i*4);
  }
  g.putImageData(image,0,0);
  if(!tiles)return count?packed:null;
  const extended=new Uint8Array(packed.length+tiles.length);
  extended.set(packed);extended.set(tiles,packed.length);
  return extended;
}

function valid(id){
  return $(id).value!=='' && $(id).checkValidity() && Number.isFinite($(id).valueAsNumber);
}
function buttons(){
  $('write').disabled=$('download').disabled=busy||!packet;
}
function update(){
  const rev=++revision;
  packet=null;viewMap=false;buttons();
  $('smooth').disabled=busy||circle||!$('map').checked;
  $('radius').disabled=!$('alert').checked;
  $('status').textContent='';
  for(const id of ['shape','range'])Array.from($(id).children).forEach((b,i)=>{
    b.setAttribute('aria-pressed',id==='shape'?i===Number(circle):km===ranges[i]);
    b.onclick=()=>{if(id==='shape')circle=!!i;else km=ranges[i];update()};
  });
  $('cap').textContent=mapText('模拟航班','DEMO')+'  /  '+(circle?mapText('圆形雷达','Circle'):mapText('经典方屏','Square'))+'  /  '+km+' km';
  $('message').className='';
  if(!ready){$('message').textContent=mapText('正在读取离线地图…','Loading the offline atlas…');return}
  if(!valid('lat')||!valid('lon')){
    $('message').textContent=mapText('请输入经纬度或定位。','Enter valid coordinates or use your location.');return;
  }
  $('message').textContent=mapText('正在生成地图包…','Building the map…');
  setTimeout(()=>{if(rev===revision)generate(rev).catch(err=>{
    if(rev===revision)$('message').textContent=mapText('无法生成，请检查浏览器和地图内容。','Check your browser and map data.');
  })},120);
}
async function generate(rev){
  const lat=Math.round($('lat').valueAsNumber*1e6),lon=Math.round($('lon').valueAsNumber*1e6);
  const want=$('map').checked;
  const render=aa=>drawMap(lat/1e6,lon/1e6,aa);
  let raw=want?render(!circle&&$('smooth').checked):null;
  let data=raw?await transform(raw,new CompressionStream('deflate')):new Uint8Array();
  if(rev!==revision)return;
  if(data.length>5580 && raw.length>12544){
    raw=render(false);
    data=raw?await transform(raw,new CompressionStream('deflate')):new Uint8Array();
    if(rev!==revision)return;
    $('status').textContent=mapText('地图较密，已改用标准地名。','Dense map. Using standard labels.');
  }
  if(rev!==revision)return;
  if(data.length>5580){
    if($('roads').checked){$('roads').checked=false;update();$('status').textContent=mapText('地图过密，已关闭主干道图层。','Map too dense. Roads disabled.');return}
    $('message').textContent=mapText('图层太密，请减少导入文件或关闭底图。','Map too dense. Remove layers or disable the map.');return
  }
  viewMap=!!raw;
  const bytes=new Uint8Array(20+data.length),v=new DataView(bytes.buffer);
  bytes.set([89,75,48,50]);
  v.setInt32(4,lat,true);v.setInt32(8,lon,true);bytes[12]=km;
  bytes[13]=Number(circle)+($('trail').checked?0:2)+(viewMap?4:0);
  bytes[14]=$('alert').checked?parseInt($('radius').value,10):0;
  bytes[15]=Number(raw?.length>12544);
  bytes.set(data,16);
  v.setUint32(bytes.length-4,crc32(bytes.subarray(0,-4)),true);
  packet=bytes;buttons();
  $('message').className=want&&!raw?'miss':'';
  $('message').textContent=mapText((raw?'已生成 '+km+' km 底图。':want?'此处缺少匹配图层，已改用网格。可导入本地 GeoJSON。':'已关闭地图，使用网格。')+
       ' 写入量 '+bytes.length+' B。'+(!atlas?' 未加载 atlas.js。':''),
       (raw?km+' km map ready.':want?'No matching features. Using grid.':'Grid only.')+
       ' '+bytes.length+' B.'+(!atlas?' Atlas unavailable.':''));
}
$('geo').onchange=async()=>{
  const current=++geoRevision;
  try{
    const features=[];
    for(const f of $('geo').files){
      const obj=JSON.parse(await f.text());
      if(obj.type==='FeatureCollection')for(const x of obj.features)features.push(x);
      else if(obj.type==='Feature')features.push(obj);
      else if(obj.coordinates)features.push({geometry:obj});
      else throw Error('格式不支持');
    }
    if(current!==geoRevision)return;
    local=features;$('loaded').textContent=mapText('已读取 '+local.length+' 个要素',local.length+' features loaded');update();
  }catch(e){$('loaded').textContent=mapText('文件无效，未替换原图层。','Invalid file. Previous layers kept.')}
};
$('clear').onclick=()=>{geoRevision++;local=[];$('geo').value='';$('loaded').textContent='';update()};
$('locate').onclick=()=>{
  if(!navigator.geolocation){$('status').textContent=mapText('无法使用定位，请输入坐标。','Location unavailable. Enter coordinates.');return}
  navigator.geolocation.getCurrentPosition(({coords})=>{
    if(busy)return;
    $('lat').value=coords.latitude.toFixed(6);$('lon').value=coords.longitude.toFixed(6);$('lat').dispatchEvent(new Event('input'));
  },()=>{$('status').textContent=mapText('定位未成功。可直接输入经纬度。','Location unavailable. Enter coordinates.')},{timeout:12000});
};
for(const id of ['lat','lon','trail','map','alert','radius','roads','smooth'])$(id).oninput=update;
$('download').onclick=()=>{
  const link=document.createElement('a');
  link.href=URL.createObjectURL(new Blob([packet]));
  link.download='yoke-'+km+'km.ymap';link.click();setTimeout(()=>URL.revokeObjectURL(link.href),1000);
};
async function init(){
  update();
  try{
    const src=document.currentScript?.dataset.atlas;
    if(src)await new Promise(resolve=>{
      const script=document.createElement('script');
      script.src=src;script.onload=script.onerror=resolve;document.head.append(script);
    });
    if(window.atlasData){
      const data=Uint8Array.from(atob(window.atlasData),x=>x.charCodeAt(0));
      window.atlasData=null;
      atlas=JSON.parse(new TextDecoder().decode(await transform(data,new DecompressionStream('gzip'))));
    }
  }catch{atlas=null}finally{ready=true;update()}
}
init();
function rect(x,y,w,h,col){c.fillStyle=col;c.fillRect(x,y,w,h)}
function txt(text,x,y,size,col='#b6f7dc'){c.fillStyle=col;c.font='bold '+size+'px monospace';c.fillText(text,x,y)}
function line(x,y,X,Y,col){c.strokeStyle=col;c.lineWidth=.65;c.beginPath();c.moveTo(x,y);c.lineTo(X,Y);c.stroke()}
// Illustrative traffic only. The timer starts on the first painted frame.
const samples=[
  [-13,-14,2.6,'HGH','SZX','B738',3040,748],
  [22,-9,1.5,'SHA','CAN','A321',8750,825],
  [10,25,2.9,'XMN','PEK','B789',10400,886],
  [-28,22,.82,'PVG','FOC','A320',2760,590]
];
let previewStart;
function demoCallsign(index){return 'DEMO'+String(index+1).padStart(2,'0')}
function paintPanel(ms,index,x,y){
 const [,,,origin,dest,type,alt,speed]=samples[index];
 const white='#e4f2fa',muted='#95b1c6',gold='#ffc247';
 const two=n=>String(n).padStart(2,'0');
 const dir=['N','NE','E','SE','S','SW','W','NW'][Math.round(atan2(x,-y)*4/Math.PI+8)%8];
 c.save();
 function label(text,top,size=11,color=muted,right=false,max=65){
   c.font='600 '+size+'px "Arial Narrow",system-ui,sans-serif';
   c.fillStyle=color;c.textAlign=right?'right':'left';
   c.fillText(text,right?313:248,top+size*.73,max);
 }
 rect(240,0,80,240,'#0a1523');rect(240,0,1,240,'#253c52');
 label('● DEMO',9,11,gold);
 label(two(Math.floor(ms/60000)%100)+':'+two(Math.floor(ms/1000)%60),26,19,white);
 for(const top of [50,115])rect(248,top,65,1,'#253c52');
 label(demoCallsign(index),61,15,gold);
 label(origin,81,11,white,false,23);label(dest,81,11,white,true,23);
 line(275,85,285,85,muted);line(282,82,285,85,muted);line(282,88,285,85,muted);
 label(type,98);label(two(index+1)+'/04',98,11,muted,true);
 label(dir,126,11,'#71cec5',true);
 for(const [top,name,value,unit,width] of [[126,'DIST',hypot(x,y).toFixed(1),'km',46],
     [164,'ALT',alt,'m',51],[202,'SPEED',speed,'km/h',36]]){
   label(name,top);label(value,top+14,19,white,false,width);
   label(unit,top+20,11,muted,true);
 }
 c.restore();
}
function paint(t){
 c.setTransform(2,0,0,2,0,0);rect(0,0,320,240,'#070b18');c.save();c.beginPath();if(circle)c.arc(120,120,110,0,Math.PI*2);else c.rect(8,8,224,224);c.clip();rect(8,8,224,224,'#042b29');
 if(viewMap){c.imageSmoothingEnabled=false;c.drawImage(layer,8,8,224,224);}
 {c.strokeStyle=viewMap?'#2a2e4f':'#387868';c.lineWidth=.55;for(let r of circle?[54,107]:[111.5]){c.beginPath();if(circle)c.arc(120,120,r,0,Math.PI*2);else c.rect(120-r,120-r,2*r,2*r);c.stroke()}line(8,120,232,120,'#162a3b');line(120,8,120,232,'#162a3b')}
 let ang=(t%6000)*Math.PI/3000-Math.PI/2;for(let i=1;i<=36;i++){c.fillStyle='rgba(82,248,179,'+(.27*(1-i/36)**2)+')';c.beginPath();c.moveTo(120,120);c.arc(120,120,162,ang-i*.023,ang-(i-1)*.023);c.fill()}
 line(120,120,120+162*Math.cos(ang),120+162*Math.sin(ang),'#8dffce');rect(119,119,3,3,'#fefdf2');
 if(viewMap&&packet?.[15]) c.drawImage(overlay,8,8);
 previewStart??=t;
 const elapsed=t-previewStart,selected=Math.floor(elapsed/30000)%samples.length;
 const step=km/45,fit=Math.min(1,km/40);
 const planes=samples.map(([x,y,h],i)=>[fit*(x+2*sin(t/7000+i)),fit*(y+3*sin(t/7000+i)),h]);
 const [dx,dy]=planes[selected];
 for(const [i,[a,b,h]] of planes.entries()){
 const focus=i===selected;
 let x=120+a*107/km,y=120+b*107/km;c.save();c.translate(x,y);c.rotate(h);
 if($('trail').checked)line(0,0,0,24/step,'#9afadd88');
 const scale=focus?1:.73;c.scale(scale,scale);
 c.fillStyle=focus?'#ffc247':samples[i][6]<3000?'#8ccaef':'#d3fff2';
 c.beginPath();
 const wing=[[0,-7],[.72,-6.4],[1,-5],[1,-2],[6.7,1.35],[6.7,2.6],[.94,.85],[.67,4.2],[2.75,5.8],[2.75,6.6],[0,5.95]];
 for(const [u,v] of wing)c.lineTo(u,v);
 for(const [u,v] of wing.reverse())c.lineTo(-u,v);
 c.closePath();c.fill();c.restore();
 }
 // Draw last, above place names. Keep all four sample callsigns inside the scope.
 const px=120+dx*107/km,py=120+dy*107/km;
 const tagX=Math.round(px<120?px+11:px-51),tagY=Math.round(py-6);
 rect(tagX,tagY,40,12,'rgba(5,11,24,.88)');
 c.font='600 9px monospace';c.fillStyle='#ffc247';c.textAlign='center';
 c.fillText(demoCallsign(selected),tagX+20,tagY+9,37);
 c.restore();
 for(const [x,y,dir,col] of [[circle?228:235,160,Math.PI,'#5cf9c1'],[158,circle?228:235,Math.PI/2,'#ff9157']]){
   c.save();c.translate(x,y);c.rotate(dir);c.strokeStyle=col;c.lineWidth=1.5;
   c.beginPath();c.moveTo(-2,-3);c.lineTo(1,0);c.lineTo(-2,3);c.stroke();c.restore();
 }
 txt('N',117,17,9,'#85a6c4');txt(km+'KM',13,18,9,'#85a6c4');txt('04 AC',197,18,9,'#85a6c4');
 paintPanel(elapsed,selected,dx,dy);
 requestAnimationFrame(paint)
}

requestAnimationFrame(paint);
