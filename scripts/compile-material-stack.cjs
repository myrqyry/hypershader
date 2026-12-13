#!/usr/bin/env node
'use strict';
const fs=require('node:fs');
const path=require('node:path');
const {compileMaterialStack}=require('../tools/shader-builder/engine/material_stack.cjs');
const {prepare}=require('../tools/shader-builder/engine/pass_modules.cjs');
try{
 const raw=fs.readFileSync(0,'utf8');
 if(raw.length>32768)throw Error('stack exceeds 32 KiB');
 const pipeline=compileMaterialStack(JSON.parse(raw));
 const root=path.join(__dirname,'../tools/shader-builder/examples');
 const {generated}=prepare(pipeline,root);
 if(process.argv.length>3||process.argv[2]&&!['--effect','--pipeline'].includes(process.argv[2]))throw Error('expected --effect or --pipeline');
 process.stdout.write(process.argv[2]==='--effect'?generated.effect:JSON.stringify(pipeline,null,2)+'\n');
}catch(err){console.error(err.message);process.exitCode=1;}
