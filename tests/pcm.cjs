const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),os=require('node:os');
const {execFileSync}=require('node:child_process');
const {samples}=require('../tools/sounds.cjs');
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'cyd-audio-'));
const exe=path.join(dir,'pcm');
try {
 execFileSync('g++',['-std=c++17','-Wall','-Werror','-I','DISTILLER_Pro','tests/pcm.cpp','-o',exe]);
 const bytes=execFileSync(exe);
 let i=0;
 for(const wave of samples)for(const value of wave){
   assert.equal(bytes.readInt16LE(i),value||0);
   i+=2;
 }
 assert.equal(bytes.length,i);
 console.log(i/2,'PCM samples match exactly');
}finally{
 fs.rmSync(exe,{force:true});
 fs.rmdirSync(dir);
}
