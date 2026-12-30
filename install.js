import {images, digest} from './images.js?v=e3abdb9c9d16';
const capacity=4*1024*1024;

export async function firmware() {
  return Promise.all(images.map(async ([name,address,hash])=>{
    const response=await fetch('./'+name+'?v='+hash.slice(0,12),{cache:'no-store',credentials:'omit',redirect:'error'});
    if(!response.ok)throw Error('下载失败，请检查网络后重试。');
    const data=new Uint8Array(await response.arrayBuffer());
    if(await digest(data)!==hash)throw Error('固件校验不符，已停止。请刷新页面。');
    return {address,data};
  }));
}

export async function prepare(loader,progress) {
  progress('识别芯片',0);
  await loader.detectChip('usb_reset',3);
  if(loader.chip?.CHIP_NAME!=='ESP32-C3')throw Error('仅支持 ESP32-C3，已停止。');
  const info=await loader.getSecurityInfo();
  if(info.parsedFlags.SECURE_BOOT_EN!==false || info.parsedFlags.SECURE_DOWNLOAD_ENABLE!==false ||
      info.flashCryptCnt!==0)throw Error('检测到安全启动、受限下载或加密配置，已停止。');
  await loader.runStub();
  if(!loader.IS_STUB || await loader.detectFlashSize()!=='4MB')
    throw Error('未能确认 4 MB Flash，已停止。');
  // Bounded chunks avoid repeated allocation of a 4 MiB buffer by readFlash.
  const backup=new Uint8Array(capacity), chunk=256*1024;
  for(let offset=0;offset<capacity;offset+=chunk){
    const part=await loader.readFlash(offset,chunk,(_,n)=>progress('备份整机',(offset+n)/capacity));
    if(part.length!==chunk)throw Error('备份长度不符，未写入。');
    backup.set(part,offset);
  }
  return {backup,hash:await digest(backup)};
}

export async function flash(loader,fileArray,progress) {
  for(const [i,[,address,hash]] of images.entries()){
    if(fileArray.length!==images.length || fileArray[i].address!==address ||
        await digest(fileArray[i].data)!==hash)throw Error('镜像验证失败。');
  }
  const total=fileArray.reduce((s,x)=>s+x.data.length,0);
  await loader.writeFlash({fileArray,flashMode:'keep',flashFreq:'keep',flashSize:'keep',
    compress:true,eraseAll:false,reportProgress:(i,n)=>{
      const prev=fileArray.slice(0,i).reduce((s,x)=>s+x.data.length,0);
      progress('写入固件 · 请勿拔线',(prev+n)/total);
    }});
  let done=0;
  for(const [i,{address,data}] of fileArray.entries()){
    const read=await loader.readFlash(address,data.length,(_,n)=>progress('回读验证',(done+n)/total));
    if(await digest(read)!==images[i][2])throw Error('回读不一致，请保留备份并重新刷写。');
    done+=data.length;
  }
}
