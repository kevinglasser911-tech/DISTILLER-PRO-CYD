const fs = require('node:fs');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const zlib = require('node:zlib');
const vm = require('node:vm');
const dir = 'docs/install/';
const manifest = JSON.parse(fs.readFileSync(dir+'ota.json'));
const app = fs.readFileSync(dir+manifest.file);
const hash = crypto.createHash('sha256').update(app).digest('hex');
assert.equal(hash,manifest.sha256);
assert.equal(app.length,manifest.size);
assert(app.includes('DISTILLER_FW_VERSION:'+manifest.version+'\0'));
const html = fs.readFileSync('DISTILLER_Pro/web_source.html','utf8').replaceAll('\r','');
const start = app.indexOf(Buffer.from([31,139,8,0,0,0,0,0,2]));
const info = JSON.parse(app.toString('latin1').match(/\{"version":"V[^"]+","storedCopies":1,[^}]+\}/)[0]);
assert.equal(info.version,manifest.version);
assert.equal(zlib.gunzipSync(app.subarray(start,start+info.gzipBytes)).toString(),html);
for(const script of html.matchAll(/<script>([\s\S]*?)<\/script>/g)) new vm.Script(script[1]);
const nodes = {otaInstalled:{textContent:manifest.version}};
const context = {TextDecoder,$:id=>nodes[id]??={}};
function extract(begin,end){
 const pos=html.indexOf(begin);
 assert(pos>=0);
 return html.slice(pos,html.indexOf(end,pos));
}
vm.runInNewContext(extract('let otaFileSeq','function otaPreflightError')+
 extract('async function inspectOtaFile','$(\'otaSend\').onclick')+
 extract('function parseBrowserManifest131','function browserOtaControls131'),context);
assert.equal(context.parseBrowserManifest131(manifest).version,manifest.version);
assert.equal(context.otaVersionOrder('V1.1.36-CYD10','V1.1.36-CYD8'),1);
assert.equal(context.otaVersionOrder('V1.1.36-C3',manifest.version),null);
assert.throws(()=>context.parseBrowserManifest131({...manifest,board:'ESP32-C3'}));
async function inspect(bytes){
 nodes.otaFile.files=[{name:manifest.file,size:bytes.length,arrayBuffer:async()=>bytes}];
 return context.inspectOtaFile();
}
(async()=>{
 assert.equal((await inspect(app)).version,manifest.version);
 const wrong=Buffer.from(app);
 wrong[12]=5;
 assert.equal(await inspect(wrong),null);
 assert.equal(await inspect(fs.readFileSync(dir+manifest.file.replace('.app.','.factory.'))),null);
 assert.equal(await inspect(fs.readFileSync(dir+'DISTILLER-CYD7.app.bin')),null);
 console.log('Embedded UI, catalog, CYD file validation and incompatible images OK');
})().catch(err=>{console.error(err);process.exitCode=1;});
