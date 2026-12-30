import {build} from 'esbuild';
import {readFile, writeFile, copyFile, mkdir} from 'node:fs/promises';
import {join, resolve} from 'node:path';
import {images, digest} from './images.js';

// Build only an explicit allowlist. Never publish a working directory or device backup.
const src = process.argv[2];
if (!src || resolve(src) === resolve('dist')) throw Error('npm run build -- /path/to/unpacked-rc3-ui3a');
const bins = await Promise.all(images.map(async ([name,,hash]) => {
  const bytes = await readFile(join(src,name));
  if(await digest(bytes)!==hash)throw Error('Wrong RC3 UI3a binary: '+name);
  return [name,bytes];
}));
await mkdir('dist',{recursive:true});
for (const [name, bytes] of bins) await writeFile('dist/'+name,bytes);
for (const name of ['index.html','lang.js','style.css','app.js','install.js','images.js','../tools/atlas.js','../tools/map.js','../tools/connect.js'])
  await copyFile(name, 'dist/'+name.split('/').pop());
// Bust cached setup scripts as a unit when the firmware pin changes.
const version = images[2][2].slice(0,12);
for (const file of ['index.html','app.js','install.js']) {
  const html = await readFile('dist/'+file,'utf8');
  const revised = html.replace(/(app|install|images|map|connect|lang)\.js(?=['"])/g, path=>path+'?v='+version);
  await writeFile('dist/'+file,revised);
}
await build({entryPoints:['rom.js'],bundle:true,format:'esm',target:'es2022',minify:true,
             legalComments:'eof',outfile:'dist/rom.js'});
const notices=['Yoke Flight Radar (original code)\n'+await readFile('../LICENSE','utf8'),
  'Barlow Semi Condensed (firmware)\n'+await readFile('../licenses/Barlow-OFL.txt','utf8')];
for(const file of ['@espressif/esptool-js/LICENSE','esp-flasher-stub/LICENSE-MIT','pako/LICENSE','atob-lite/LICENSE.md'])
  notices.push(file+'\n'+await readFile('node_modules/'+file,'utf8'));
await writeFile('dist/licenses.txt',notices.join('\n\n'));
await writeFile('dist/.nojekyll','');
