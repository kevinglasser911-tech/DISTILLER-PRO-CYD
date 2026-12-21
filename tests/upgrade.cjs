// Feed the new catalog and app to the web clients actually shipped in CYD8–17.
const fs=require('node:fs'),vm=require('node:vm'),zlib=require('node:zlib');
const assert=require('node:assert/strict');
const dir='docs/install/';
const manifest=JSON.parse(fs.readFileSync(dir+'ota.json'));
const app=fs.readFileSync(dir+manifest.file);
async function test(n){
 const old=fs.readFileSync(dir+'DISTILLER-CYD'+n+'.app.bin');
 const start=old.indexOf(Buffer.from([31,139,8,0,0,0,0,0,2]));
 const html=zlib.gunzipSync(old.subarray(start,start+JSON.parse(old.toString('latin1').match(/\{"version":"V[^"]+","storedCopies":1,[^}]+\}/)[0]).gzipBytes)).toString();
 const installed='V1.1.36-CYD'+n;
 const nodes={otaInstalled:{textContent:installed},otaFile:{files:[{name:manifest.file,size:app.length,arrayBuffer:async()=>app}]}};
 const ctx={TextDecoder,$:id=>nodes[id]??={}};
 function part(begin,end){
  const pos=html.indexOf(begin),stop=html.indexOf(end,pos);
  assert(pos>=0&&stop>pos,installed+' '+begin);
  return html.slice(pos,stop);
 }
 vm.runInNewContext(part('let otaFileSeq','function otaPreflightError')+
   part('async function inspectOtaFile',"$('otaSend').onclick")+
   part('function parseBrowserManifest131','function browserOtaControls131'),ctx);
 assert.equal(ctx.parseBrowserManifest131(manifest).version,manifest.version);
 assert.equal(ctx.otaVersionOrder(manifest.version,installed),1);
 assert.equal((await ctx.inspectOtaFile()).version,manifest.version);
 console.log(installed,'accepts',manifest.version);
}
(async()=>{for(let n=8;n<=17;n++)await test(n)})().catch(err=>{console.error(err);process.exitCode=1;});
