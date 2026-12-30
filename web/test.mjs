import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {prepare,flash} from './install.js';
import {images} from './images.js';

const files=await Promise.all(images.map(async ([file,address])=>({address,data:new Uint8Array(await readFile('dist/'+file))})));
const memory=new Uint8Array(4194304).fill(0x42);
let writes=0;
const chip={
  async detectChip(){},chip:{CHIP_NAME:'ESP32-C3'},
  async getSecurityInfo(){return {parsedFlags:{SECURE_BOOT_EN:false,SECURE_DOWNLOAD_ENABLE:false},flashCryptCnt:0}},
  async runStub(){this.IS_STUB=true},async detectFlashSize(){return '4MB'},
  async readFlash(address,n){return memory.slice(address,address+n)},
  async writeFlash(opt){
    writes++;assert.equal(opt.eraseAll,false);
    for(const {address,data} of opt.fileArray)memory.set(data,address);
  }
};
const report=()=>{};
for(const override of [{chip:{CHIP_NAME:'ESP32-S3'}},{detectFlashSize:async()=>'8MB'},
  {getSecurityInfo:async()=>({parsedFlags:{SECURE_BOOT_EN:true},flashCryptCnt:0})},
  {getSecurityInfo:async()=>({parsedFlags:{SECURE_BOOT_EN:false,SECURE_DOWNLOAD_ENABLE:false},flashCryptCnt:1})},
  {readFlash:async()=>new Uint8Array(1)}])await assert.rejects(prepare({...chip,...override},report));
const result=await prepare(chip,report);
assert.deepEqual(result.backup,memory);
await assert.rejects(flash(chip,[files[1],files[0],files[2]],report));
assert.equal(writes,0);
await flash(chip,files,report);
assert.equal(writes,1);assert.equal(memory[0x9000],0x42);
await assert.rejects(flash({...chip,readFlash:async()=>new Uint8Array(2)},files,report));
console.log('PASS: board, security flags, capacity, backup, offsets, SHA-256, write and readback');
