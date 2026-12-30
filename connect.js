'use strict';
const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
async function session(port,fn){
  await port.open({baudRate:115200});
  const writer=port.writable.getWriter(), reader=port.readable.getReader();
  const decode=new TextDecoder();
  let pending='';
  async function ask(line,expected){
    await writer.write(new TextEncoder().encode(line+'\n'));
    const deadline=Date.now()+6000;
    while(Date.now()<deadline){
      while(pending.includes('\n')){
        const cut=pending.indexOf('\n');
        const msg=pending.slice(0,cut).trim(); pending=pending.slice(cut+1);
        if(msg==='YOKE ERROR'||msg.startsWith('ERR '))throw Error(msg);
        if(msg===expected||msg.startsWith(expected+' '))return msg;
      }
      let timer;
      try{
        const result=await Promise.race([reader.read(),new Promise((_,reject)=>{
          timer=setTimeout(()=>reject(Error('设备没有回应，请检查固件版本和串口占用。')),Math.max(1,deadline-Date.now()));
        })]);
        if(result.done)throw Error('USB 已断开');
        pending+=decode.decode(result.value,{stream:true});
      }finally{clearTimeout(timer)}
    }
    throw Error('设备没有回应，请检查固件版本和串口占用。');
  }
  try{
    await port.setSignals({dataTerminalReady:false,requestToSend:false});
    await pause(1800);return await fn(ask);
  }finally{
    await reader.cancel().catch(()=>{});reader.releaseLock();writer.releaseLock();
    await port.close().catch(()=>{});
  }
}
async function sendMap(port,bytes,progress){
  const hex=n=>n.toString(16).padStart(2,'0');
  const crc=crc32(bytes.subarray(0,-4)).toString(16).padStart(8,'0');
  await session(port,async ask=>{
    const view=await ask('VIEW?','VIEW');
    if(view.split(' ')[1]===crc)return;
    await ask('BEGIN '+bytes.length,'ACK 0');
    for(let n=0;n<bytes.length;n+=192){
      const part=bytes.slice(n,n+192);
      await ask('HEX '+Array.from(part,hex).join(''),'ACK '+(n+part.length));
      progress((n+part.length)/bytes.length);
    }
    await ask('COMMIT','SAVED '+crc);
  });
  return crc;
}
$('write').onclick=async()=>{
  const status=$('status');
  if(!navigator.serial){
    status.textContent='浏览器不支持 Web Serial。请用电脑 Chrome 或 Edge，或导出地图包后使用 upload.py。';return;
  }
  const bytes=packet.slice();
  busy=true;buttons();
  const controls=[...document.querySelectorAll('section input,section select,section button')];
  controls.forEach(el=>el.disabled=true);
  try{
    const port=await navigator.serial.requestPort({filters:[{usbVendorId:0x303a}]});
    status.textContent='正在识别 Yoke…';
    const crc=await sendMap(port,bytes,n=>status.textContent='正在写入 '+Math.round(n*100)+'%');
    status.textContent='已保存，正在等待重启并核对…';
    await pause(3000);
    for(let i=0;i<3;i++){
      try{
        await session(port,ask=>ask('VIEW?','VIEW '+crc));
        status.textContent='已保存，设备读回一致。校验值 '+crc;return;
      }catch(e){await pause(1500)}
    }
    status.textContent='已收到保存确认。重启后未能读回，请重新连接核对。';
  }catch(e){status.textContent='未完成写入。'+e.message}
  finally{
    controls.forEach(el=>el.disabled=false);
    $('radius').disabled=!$('alert').checked;busy=false;$('smooth').disabled=circle||!$('map').checked;buttons();
  }
};
