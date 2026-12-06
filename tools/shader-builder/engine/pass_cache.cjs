'use strict';
// Opt-in cache for generated text and maps, never a native-compile receipt.
// Only trusted, owner-private local storage is appropriate here. Digests
// detect corruption, not a malicious writer with the owner's credentials.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {prepareInputs,generateFromInputs}=require('./pass_modules.cjs');
const sha=x=>crypto.createHash('sha256').update(x).digest('hex');
const maxEntry=4*1024*1024,maxEntries=32,maxBytes=64*1024*1024;
const files=['pass_cache.cjs','pass_modules.cjs','pass_authoring.cjs','pass_analysis.cjs','pass_optimization.cjs','pass_derivative_emission.cjs'];
const entryName=/^[a-f0-9]{64}\.json$/;
function privateDirectory(dir){
    const s=fs.lstatSync(dir);
    if(!s.isDirectory()||s.isSymbolicLink()||(process.getuid&&(s.uid!==process.getuid()||(s.mode&0o077)!==0)))throw Error('cache directory is not owner-private');
}
function privateFile(s){
    return s.isFile()&&!s.isSymbolicLink()&&(!process.getuid||(s.uid===process.getuid()&&(s.mode&0o077)===0));
}
function openCache(root){
    // The supplied root must already exist. Never create arbitrary ancestors.
    const stat=fs.lstatSync(root);
    if(!stat.isDirectory()||stat.isSymbolicLink()||(process.getuid&&(stat.uid!==process.getuid()||(stat.mode&0o022)!==0)))throw Error('invalid or shared cache root');
    const dir=path.join(root,'hypershader-pipeline-v1');
    try{fs.mkdirSync(dir,{mode:0o700});}catch(e){if(e.code!=='EEXIST')throw e;}
    privateDirectory(dir);return dir;
}
function readEntry(file,key,inputs){
    let s;
    try{s=fs.lstatSync(file);}catch(e){if(e.code==='ENOENT')return null;throw e;}
    if(!privateFile(s))throw Error('cache entry is not a private regular file');
    if(s.size>maxEntry)return null;
    // O_NOFOLLOW where available; check the opened descriptor too.
    const fd=fs.openSync(file,fs.constants.O_RDONLY|(fs.constants.O_NOFOLLOW??0));
    let raw;
    try{
        const opened=fs.fstatSync(fd);
        if(!privateFile(opened)||opened.size>maxEntry||opened.ino!==s.ino||opened.dev!==s.dev)throw Error('cache entry changed');
        raw=fs.readFileSync(fd,'utf8');
    }finally{fs.closeSync(fd);}
    let receipt;
    try{receipt=JSON.parse(raw);}catch{return null;}
    if(!receipt||receipt.version!==1||receipt.key!==key||!receipt.bundle)return null;
    const b=receipt.bundle;
    if(receipt.digest!==sha(JSON.stringify(b))||b.version!==1||typeof b.effect!=='string'||!b.sourceMap||!Array.isArray(b.sourceMap.stages)||JSON.stringify(b.dependencies)!==JSON.stringify(inputs.dependencies))return null;
    const expected=sha(JSON.stringify({abi:'hs-pipeline-modules-1',effect:sha(b.effect),dependencies:inputs.dependencies}));
    return b.buildKey===expected?b:null;
}
function prune(dir,keep){
    // Only our own content-key entries, never user files or symlinks.
    const entries=[];
    for(const name of fs.readdirSync(dir)){
        if(!entryName.test(name))continue;
        const file=path.join(dir,name);
        try{const s=fs.lstatSync(file);if(privateFile(s))entries.push({name,file,size:s.size,mtime:s.mtimeMs});}catch{}
    }
    entries.sort((a,b)=>(a.name===keep?-1:b.name===keep?1:b.mtime-a.mtime)||a.name.localeCompare(b.name));
    let bytes=0,count=0;
    for(const e of entries){
        if(count<maxEntries&&bytes+e.size<=maxBytes){count++;bytes+=e.size;continue;}
        try{if(privateFile(fs.lstatSync(e.file)))fs.unlinkSync(e.file);}catch{}
    }
}
function prepareCached(doc,root,cacheRoot){
    // Always validate the current source contract and resolve the real
    // transitive inputs before looking up any cached artifact.
    const inputs=prepareInputs(doc,root);
    const compiler=files.map(f=>[f,sha(fs.readFileSync(path.join(__dirname,f)))]);
    const key=sha(JSON.stringify({version:1,compiler,runtime:process.versions.node,v8:process.versions.v8,arch:process.arch,inputs}));
    let dir,file;
    try{
        dir=openCache(cacheRoot);file=path.join(dir,key+'.json');
        const found=readEntry(file,key,inputs);
        if(found)return {...found,cache:{status:'hit',key}};
    }catch(e){
        const {generated}=generateFromInputs(inputs);
        return {...generated,cache:{status:'bypass',key,reason:String(e.message)}};
    }
    const {generated}=generateFromInputs(inputs);
    const payload=JSON.stringify({version:1,key,digest:sha(JSON.stringify(generated)),bundle:generated});
    if(Buffer.byteLength(payload)>maxEntry)return {...generated,cache:{status:'bypass',key,reason:'artifact exceeds entry limit'}};
    let temp;
    try{
        privateDirectory(dir);
        // Recheck the target; don't replace someone else's non-cache file.
        try{if(!privateFile(fs.lstatSync(file)))throw Error('cache entry is not a private regular file');}catch(e){if(e.code!=='ENOENT')throw e;}
        temp=path.join(dir,'.'+key+'.'+crypto.randomBytes(8).toString('hex')+'.tmp');
        fs.writeFileSync(temp,payload,{flag:'wx',mode:0o600});
        fs.renameSync(temp,file);temp=undefined;
        prune(dir,key+'.json');
        return {...generated,cache:{status:'miss',key}};
    }catch(e){
        return {...generated,cache:{status:'bypass',key,reason:String(e.message)}};
    }finally{if(temp)try{fs.unlinkSync(temp);}catch{}}
}
module.exports={prepareCached};
