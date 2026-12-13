#!/usr/bin/env node
'use strict';
const fs=require('node:fs');
const path=require('node:path');
const {compileMaterialStack}=require('../tools/shader-builder/engine/material_stack.cjs');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
try{
 const raw=fs.readFileSync(0,'utf8');
 if(raw.length>32768)throw Error('stack exceeds 32 KiB');
 const args=process.argv.slice(2);
 const filter=args.includes('--filter');
 const format=args.filter(x=>x!=='--filter');
 if(args.filter(x=>x==='--filter').length>1||format.length>1||format.some(x=>!['--effect','--pipeline'].includes(x)))throw Error('expected [--filter] [--effect|--pipeline]');
 const pipeline=compileMaterialStack(JSON.parse(raw),{target:filter?'filter':'swatch'});
 const root=path.join(__dirname,'../tools/shader-builder/examples');
 const {generated}=prepare(pipeline,root);
 process.stdout.write(format[0]==='--effect'?generated.effect:JSON.stringify(pipeline,null,2)+'\n');
}catch(err){console.error(err.message);process.exitCode=1;}
