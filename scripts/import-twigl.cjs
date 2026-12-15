#!/usr/bin/env node
// Explicit file or URL -> new native candidate. Never alters an OBS scene.
const fs=require('node:fs/promises');
const api=require('../tools/shader-builder/twigl.js');
async function main(){
 const args=process.argv.slice(2);
 if(args.length!==4||!['--mode','--url'].includes(args[0]))throw Error('Usage: node scripts/import-twigl.cjs --mode classic|geek|geeker|geekest INPUT OUTPUT.effect\n       node scripts/import-twigl.cjs --url HTTPS_TWIGL_LINK --output OUTPUT.effect');
 let draft,output=args[3];
 if(!output.endsWith('.effect'))throw Error('Output must end in .effect');
 if(args[0]==='--url'){
  if(args[2]!=='--output')throw Error('Expected --output');
  draft=await api.loadTwiglUrl(args[1]);
 }else{
  if(!api.modes.includes(args[1]))throw Error('Unknown mode');
  const stat=await fs.stat(args[2]);if(!stat.isFile()||stat.size>262144)throw Error('Input file must be a shader file under 256 KiB');
  draft={mode:args[1],source:await fs.readFile(args[2],'utf8')};
 }
 const result=api.prepare(draft.source,draft.mode);
 if(!result.native)throw Error(result.nativeError);
 await fs.writeFile(output,result.native,{flag:'wx',encoding:'utf8'});
 console.log('Native candidate saved: '+output+' — validate in hypershader before applying.');
 if(draft.soundSource)console.log('Sound source is present in the link; use Compact Shader Lab for local audio synthesis.');
}
main().catch(e=>{console.error(e.message);process.exitCode=1;});
