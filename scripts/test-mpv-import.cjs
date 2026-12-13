'use strict';
const assert=require('node:assert/strict');
const {spawnSync}=require('node:child_process');
const path=require('node:path');
const fs=require('node:fs');
const cli=path.join(__dirname,'../tools/shader-builder/native_cli.cjs');
const source=`//!DESC Intermediate
//!HOOK MAIN
//!BIND HOOKED
//!SAVE HALF_COLOR
vec4 hook() {
    vec4 c=HOOKED_tex(HOOKED_pos);
    return vec4(c.rgb*0.5,c.a);
}
//!DESC Resolve
//!HOOK MAIN
//!BIND HOOKED
//!BIND HALF_COLOR
vec4 hook() {
    vec4 a=HOOKED_tex(HOOKED_pos);
    vec4 b=HALF_COLOR_tex(HALF_COLOR_pos);
    return vec4(mix(a.rgb,b.rgb,0.5),a.a);
}
`;
function run(op,input){return spawnSync(process.execPath,[cli,op],{input,encoding:'utf8'});}
const result=run('pipeline-import-mpv',source);
assert.equal(result.status,0,result.stderr);
const doc=JSON.parse(result.stdout);
assert.equal(doc.passes.length,1);
assert.deepEqual(doc.passes[0].size,{divisor:1});
assert.equal(doc.passes[0].format,'rgba32f');
assert.deepEqual(doc.draw.reads,[{pass:'hook_0',frame:'current'}]);
assert.match(doc.draw.body,/hs_pass_hook_0\.Sample\(textureSampler,/);
assert.equal(run('pipeline-import-mpv',source).stdout,result.stdout);
assert.equal(run('pipeline-import-mpv','/*\n//!HOOK LUMA\n*/\n'+source).stdout,result.stdout);
const compiled=run('pipeline-compile',result.stdout);
assert.equal(compiled.status,0,compiled.stderr);
for(const [bad,why] of [
 [source.replace('//!HOOK MAIN','//!HOOK LUMA'),/hook/i],
 [source.replace('//!SAVE HALF_COLOR','//!SAVE HALF_COLOR\n//!WIDTH HOOKED.w 2 *'),/width/i],
 [source.replace('//!BIND HALF_COLOR','//!BIND UNKNOWN'),/unknown/i],
 [source.replace('//!BIND HALF_COLOR','//!BIND HALF_COLOR\n//!WHEN 1'),/when/i],
 [source.replace('return vec4(c.rgb*0.5,c.a);','return vec4(c.rgb*0.5,c.a); } float other(){return 1.0;'),/hook|body/i],
 [source.replace('HOOKED_tex(HOOKED_pos)','HOOKED_texOff(vec2(1.0))'),/unsupported/i],
 [source.replace('//!SAVE HALF_COLOR','//!SAVE MAIN'),/save/i],
 [source.replace('//!SAVE HALF_COLOR','//!SAVE CHROMA'),/save/i],
 [source.replace('//!HOOK MAIN','//!HOOK MAIN\n//!when 1'),/directive/i],

 [source.replace('vec4 c=','vec4 hs_pass_hook_0='),/reserved/i],
 [source.replace('//!BIND HALF_COLOR','//!BIND HALF_COLOR\n//!SAVE FINAL'),/final/i],
]){const r=run('pipeline-import-mpv',bad);assert.notEqual(r.status,0,bad);assert.equal(r.stdout,'');assert.match(r.stderr,why);}
if(process.env.HS_MPV_FIXTURE)fs.writeFileSync(process.env.HS_MPV_FIXTURE,compiled.stdout);
console.log('MPV_IMPORT_PASS: explicit static hook chain, deterministic conversion, contract rejection');
