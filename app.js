import {prepare,firmware,flash} from './install.js?v=5ec15753792e';
const t=mapText;
const supported=!!navigator.serial && window.isSecureContext;
const choose=()=>navigator.serial.requestPort({filters:[{usbVendorId:0x303a,usbProductId:0x1001}]});
let chosen=false, current=0, lastView='', message=null;
const modes=[
  ['演示模式','Demo mode'],['正在连接 Wi-Fi','Connecting to Wi-Fi'],['等待航班数据','Waiting for feed'],
  ['实况在线','Live feed'],['数据已过期','Stale data'],['航班接口异常','Feed error'],
  ['响应过大','Feed too large'],['配置或存储异常','Configuration or storage error']
];
function device(view){
  lastView=view;
  const mode=Number(view.match(/mode=(\d+)/)?.[1]);
  $('device').textContent=view?'YOKE · '+t(...(modes[mode]||['状态未知','Unknown status']))+' · '+view.match(/range=(\d+)/)?.[1]+' km':t('尚未读取设备','Device not checked');
}
function say(zh='',en='',error=false) {
  message=[zh,en,error];
  $('notice').textContent=t(zh,en);
  $('notice').dataset.error=String(error);
}
function progress(label,n){
  $('progress').hidden=false;$('progress').value=n;
  const pct=' '+Math.min(100,Math.round(100*n))+'%';
  say(label+pct,(phrases[label]||label)+pct);
}
function page(index){
  current=index;
  history.replaceState(null,'',location.pathname+location.search+['','#wifi','#map'][index]);
  ['install','network','chart'].forEach((id,i)=>$(id).hidden=i!==index);
  document.querySelectorAll('#steps button').forEach((el,i)=>el.setAttribute('aria-pressed',i===index));
  $(index===1?'netCenter':'mapCenter').append($('center'));
  $('status').textContent='';say();
}
function unlock() {
  document.querySelectorAll('button,input,select').forEach(el=>el.disabled=false);
  $('smooth').disabled=circle||!$('map').checked;
  $('radius').disabled=!$('alert').checked;
  buttons();
  $('backup').disabled=!$('model').checked||!supported;
  $('save').disabled=$('probe').disabled=!supported;
  if(!supported)$('write').disabled=true;
}
function lock(){
  busy=true;
  document.querySelectorAll('button,input,select').forEach(el=>el.disabled=true);
}
function report(error){
  const msg=error.message;
  if(Object.hasOwn(phrases,msg))return say(msg,phrases[msg],true);
  if(error.name==='NotFoundError')return say('已取消选择串口。','Port selection canceled.');
  if(msg==='YOKE ERROR'||msg.startsWith('ERR '))return say('设备拒绝写入。请检查配置和可用存储空间。','Write rejected. Check settings and available storage.',true);
  say('连接未完成。请检查原生 USB 连接、设备型号、串口占用和浏览器权限。','Connection failed. Check the native USB port, board type, serial locks and browser permissions.',true);
}
async function run(operation) {
  if(busy)return;
  if(!supported)return say('请用电脑 Chrome 或 Edge。','Use desktop Chrome or Edge.',true);
  lock();$('status').textContent='';
  try{await operation()}catch(error){report(error)}
  finally{busy=false;unlock();$('progress').hidden=true}
}
async function identify(ask) {
  const view=await ask('VIEW?','VIEW');
  if(!/^VIEW [a-f0-9]{8} range=\d+ style=(square|circle) map=[01] trails=[01] alert=\d+ mode=\d+$/.test(view))
    throw Error('设备没有回应，请检查固件版本和串口占用。');
  device(view);
  return view;
}
// Opening native USB can reset a C3. Reuse this session while Wi-Fi and
// time sync settle. Reopening between polls would keep sampling early boot.
async function settledView(ask){
  const deadline=Date.now()+25000;
  let view=await identify(ask);
  while(/mode=[12]$/.test(view)&&Date.now()<deadline){
    await pause(1250);
    view=await identify(ask);
  }
  return view;
}
async function reboot(port){
  await pause(2600);
  for(let i=0;i<3;i++){
    try{return await session(port,settledView)}catch{await pause(1100)}
  }
  device('');
  return '';
}
function centerConfirmed(){
  if(!chosen||!valid('lat')||!valid('lon')){
    say('请确认观测中心，定位或输入有效坐标。','Confirm the center, use your location or enter valid coordinates.',true);return false;
  }
  return true;
}
function accept(){
  chosen=true;$('centerNote').hidden=$('example').hidden=true;
}
$('useExample').onclick=accept;
for(const id of ['lat','lon'])$(id).addEventListener('input',accept);
$('legacy').onchange=()=>{
  $('credentials').hidden=$('legacy').checked;
  if($('legacy').checked)$('pwd').value='';
};
$('relative').onchange=()=>$('origin').hidden=!$('relative').checked;
$('model').onchange=unlock;
if(!supported)$('write').hidden=true;
$('unsupported').hidden=supported;
for(const el of document.querySelectorAll('[data-page]'))el.onclick=()=>page(+el.dataset.page);
$('language').onclick=()=>{
  const en=document.documentElement.lang!=='en';
  setLanguage(en);
  history.replaceState(null,'',(en?'?lang=en':'?lang=zh')+['','#wifi','#map'][current]);
  if(message)say(...message);
  device(lastView);update();
  if(!local.length)$('loaded').textContent='';
  if(local.length)$('loaded').textContent=t('已读取 '+local.length+' 个要素',local.length+' features loaded');
};
$('probe').onclick=()=>run(async()=>{
  const port=await choose();
  device('');say('正在读取设备…','Checking device…');
  await session(port,settledView);
  say('已读取，串口已释放。','Status read. USB port released.');
});
function network(){
  const length=s=>new TextEncoder().encode(s).length;
  const saved=$('legacy').checked;
  const ssid=saved?'':$('ssid').value,password=saved?'':$('pwd').value,url=$('feed').value.trim();
  if(!saved && (length(ssid)<1||length(ssid)>32||length(password)<8||length(password)>63)){
    say('名称限 1–32 字节，密码限 8–63 字节。','Use 1–32 bytes for the SSID and 8–63 for the password.',true);return;
  }
  if(!/^https?:\/\/[^/]/.test(url)||!URL.canParse(url)||length(url)>160||/[@?#\s\\]/.test(url)){
    say('请检查 HTTP(S) 地址，不含账号、查询或片段，最多 160 字节。','Use an HTTP(S) URL up to 160 bytes without credentials, query or fragment.',true);return;
  }
  if(!centerConfirmed())return;
  if(!valid('timezone')||!valid('light')||($('relative').checked&&(!valid('olat')||!valid('olon')))){
    say('请检查时区、亮度与中转站原点。','Check time zone, brightness and relay origin.',true);return;
  }
  const cfg={ssid,password,url,lat:+$('lat').value,lon:+$('lon').value,range:km,
             utc_minutes:+$('timezone').value,brightness:+$('light').value};
  if(saved)cfg.saved_wifi=true;
  if($('relative').checked){cfg.origin_lat=+$('olat').value;cfg.origin_lon=+$('olon').value}
  const line=JSON.stringify(cfg);
  if(length(line)>=768){say('设置过长，请缩短配置。','Settings too long. Shorten the values.',true);return}
  return 'SET '+line;
}
$('save').onclick=()=>{
  const line=network();
  if(!line)return;
  if(!confirm(t('覆盖网络设置并清除设备上的旧地图？','Replace network settings and clear the current map?')))return;
  run(async()=>{
    const port=await choose();
    say('正在核对设备并写入…','Checking the device and saving settings…');
    await session(port,async ask=>{
      await identify(ask);
      await ask(line,'YOKE OK');
    });
    $('pwd').value='';
    say('设置已保存，等待重启…','Saved. Waiting for restart…');
    const view=await reboot(port);
    if(!view)return say('设备已确认保存，尚未读回。重新连接后读取状态。','Save confirmed. Reconnect to check status.',true);
    if(/mode=[07]$/.test(view))return say('请检查 Wi-Fi 槽位和存储状态，或手动输入网络。','Check the saved Wi-Fi slots and storage, or enter credentials manually.',true);
    page(2);
    if(view.endsWith('mode=3'))say('设置已保存，实况在线。请写入地图。','Settings saved. Live feed online. Write your map.');
    else say('设置已保存。实况尚未就绪，请查看设备状态。','Settings saved. Live data is not ready yet. Check device status.');
  });
};
$('write').onclick=()=>{
  if(!packet||!centerConfirmed())return;
  const bytes=packet.slice();
  run(async()=>{
    const port=await choose();
    say('正在读取地图配置…','Reading map settings…');
    const crc=await sendMap(port,bytes,n=>progress('正在写入',n));
    say('等待重启并核对地图…','Waiting for restart and checking the map…');
    const view=await reboot(port);
    if(!view.startsWith('VIEW '+crc+' '))return say('未能核对地图，请重新连接后再写入。','Map verification failed. Reconnect and retry.',true);
    say('设备地图已核对 · '+crc,'Map verified · '+crc);
  });
};

function confirmation(backup,hash,port){
  const link=$('again');
  link.download='yoke-private-'+hash.slice(0,12)+'.bin';
  link.href=URL.createObjectURL(new Blob([backup]));
  $('hash').textContent='SHA-256 '+hash;
  $('progress').hidden=true;
  $('confirm').hidden=false;
  $('backup').hidden=true;
  $('saved').checked=false;
  $('cancel').disabled=$('saved').disabled=false;
  $('saved').onchange=()=>$('flash').disabled=!$('saved').checked;
  say('备份已读取。确认前请勿拔线。','Backup read. Keep USB connected while confirming.');
  link.click();
  return new Promise(resolve=>{
    const disconnect=e=>{if(e.target===port)finish(false)};
    function finish(ok){
      navigator.serial.removeEventListener('disconnect',disconnect);
      $('confirm').hidden=true;$('backup').hidden=false;lock();
      URL.revokeObjectURL(link.href);link.removeAttribute('href');
      $('flash').onclick=$('cancel').onclick=null;
      resolve(ok);
    }
    navigator.serial.addEventListener('disconnect',disconnect);
    $('cancel').onclick=()=>finish(false);
    $('flash').onclick=()=>finish($('saved').checked);
  });
}
$('backup').onclick=()=>run(async()=>{
  if(!$('model').checked)return;
  const port=await choose();
  say('正在下载并校验 RC3 UI3a 固件…','Downloading and verifying RC3 UI3a images…');
  const [files,{createLoader}]=await Promise.all([firmware(),import('./rom.js')]);
  const loader=createLoader(port);
  let writing=false;
  try{
    const {backup,hash}=await prepare(loader,progress);
    if(!await confirmation(backup,hash,port))return say('已取消，未刷机。','Canceled. No firmware written.');
    writing=true;
    await flash(loader,files,progress);
  }catch(error){
    if(writing&&!Object.hasOwn(phrases,error.message)){
      say('刷写或校验中断。请保留备份，重新连接后再试。','Write or verification interrupted. Keep the backup, reconnect and retry.',true);return;
    }
    throw error;
  }finally{
    if(loader.chip)await loader.after('hard_reset',false).catch(()=>{});
    await loader.transport.disconnect().catch(()=>{});
    $('model').checked=false;
  }
  say('固件读回一致，正在检查启动…','Firmware verified. Checking startup…');
  if(!await reboot(port))return say('固件已核对。请重新插拔，再读取状态。','Firmware verified. Reconnect USB and check status.',true);
  page(1);say('RC3 UI3a 已启动。','RC3 UI3a started.');
});
window.addEventListener('beforeunload',e=>{if(busy){e.preventDefault();e.returnValue=true}});
window.addEventListener('pagehide',()=>{$('pwd').value=''});
page(location.hash==='#map'?2:location.hash==='#wifi'?1:0);unlock();
