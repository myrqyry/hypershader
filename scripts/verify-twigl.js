const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const api = require('../tools/shader-builder/twigl.js');
const cases = [
 ['classic', 'precision highp float; uniform vec2 resolution; uniform float time; void main(){gl_FragColor=vec4(gl_FragCoord.xy/resolution,0.5+0.1*sin(time),1.0);}'],
 ['geek', 'precision highp float; uniform vec2 r; uniform float t; void main(){gl_FragColor=vec4(gl_FragCoord.xy/r,0.5+0.1*sin(t),1.0);}'],
 ['geeker', 'void main(){o=vec4(gl_FragCoord.xy/r,0.5+0.1*sin(t),1.0);}'],
 ['geekest', 'o=vec4(FC.xy/r,0.5+0.1*sin(t),1.0);'],
 ['classic', '#version 300 es\nprecision highp float; uniform vec2 resolution; out vec4 outColor; void main(){outColor=vec4(gl_FragCoord.xy/resolution,0.0,1.0);}'],
 ['geekest', 'o=vec4(hsv(0.5,0.8,0.7),1.0);'],
 ['geeker', 'void main(){o=vec4(texture(b,gl_FragCoord.xy/r).rgb*0.8+vec3(0.1),1.0);}'],
 ['geekest', 'o=vec4(vec3(atan(0.5,1.0)+mod(-0.2,1.0)),1.0);'],
];
for (const [mode, source] of cases) {
 const draft = api.prepare(source, mode);
 assert.match(draft.browser, /#version 300 es/);
 assert.match(draft.native, /technique Draw/);
 assert.deepEqual(api.decodeShare(api.encodeShare(source, mode)), {source,mode});
}
assert.match(api.prepare(cases[6][1],cases[6][0]).native,/hs_history/);
const audio='vec2 mainSound(float time){return vec2(0.0);}';
assert.deepEqual(api.decodeShare(api.encodeShare('o=vec4(1.0);','geekest',audio)),{source:'o=vec4(1.0);',mode:'geekest',soundSource:audio});

assert.throws(()=>api.prepare('o0=vec4(1.0);o1=vec4(0.0);','geekest'),/multiple render targets/i);
assert.throws(()=>api.prepare('uniform sampler2D unknown; void main(){o=texture(unknown,vec2(0.0));}','geeker'),/unsupported uniform/i);
assert.throws(()=>api.decodeShare('#twigl=invalid'),/invalid/i);
const sourceUrl='https://twigl.app/?mode=7&source='+encodeURIComponent('o=vec4(1.0);')+'&soundsource='+encodeURIComponent('vec2 mainSound(float t){return vec2(0.0);}')+'&sound=true';
assert.deepEqual(api.decodeTwiglUrl(sourceUrl),{mode:'geekest',source:'o=vec4(1.0);',soundSource:'vec2 mainSound(float t){return vec2(0.0);}'});
assert.throws(()=>api.decodeTwiglUrl('https://evil.example/?mode=7&source=x'),/twigl.app/i);
assert.throws(()=>api.decodeTwiglUrl('https://twigl.app/?mode=11&source=x'),/multiple render targets/i);
assert.throws(()=>api.decodeTwiglUrl('https://twigl.app/?ss=-P123'),/snapshot/i);
const swizzles=api.prepare('vec3 color=vec3(0.1,0.2,0.3);o=vec4(color.r,color.b,color.g,1.0);','geekest');
assert.ok(swizzles.native);
assert.match(swizzles.native,/color\.r,color\.b,color\.g/);
assert.doesNotMatch(swizzles.native,/uniform texture2d hs_history/);
const commentedMain=api.prepare('// void main()\nvoid main(){o=vec4(1.0);}','geeker');
assert.match(commentedMain.native,/\nvoid hs_twigl_main\(/);
const classicLocal=api.prepare('uniform vec2 resolution;void main(){vec2 r=resolution;gl_FragColor=vec4(r/r,0.0,1.0);}','classic');
assert.ok(classicLocal.native);
const comment=api.prepare('// b o0 gl_FragCoord\no=vec4(1.0);','geekest');
assert.doesNotMatch(comment.native,/uniform texture2d hs_history/);
assert.throws(()=>api.prepare('#include "secret"\no=vec4(1.0);','geekest'),/directive/i);
if(process.env.HS_TWIGL_FIXTURES) cases.forEach(([m,s],i)=>fs.writeFileSync(path.join(process.env.HS_TWIGL_FIXTURES, 'twigl-'+i+'.effect'),api.prepare(s,m).native));
async function snapshots(){
 const link='https://twigl.app/?ol=true&ss=-P6lpvcajG9e0mC9j4U_';
 const snapshot_fixture_fetch=async(url,options)=>{
  assert.equal(url,'https://twigl-f67a0.firebaseio.com/snapshot/-P6lpvcajG9e0mC9j4U_.json');
  assert.equal(options.credentials,'omit');assert.equal(options.redirect,'error');
  return new Response(JSON.stringify({graphics:{mode:7,source:'o=vec4(1.0);'},sound:{source:'vec2 mainSound(float time){return vec2(0.0);}'}}),{status:200});
 };
 const d=await api.loadTwiglUrl(link,snapshot_fixture_fetch);
 assert.equal(d.source,'o=vec4(1.0);');assert.equal(d.mode,'geekest');assert.match(d.soundSource,/mainSound/);
 await assert.rejects(api.loadTwiglUrl('https://twigl.app/?ss=../private',snapshot_fixture_fetch),/snapshot id/i);
 await assert.rejects(api.loadTwiglUrl(link,async()=>new Response('denied',{status:403})),/403/);
 await assert.rejects(api.loadTwiglUrl(link,async()=>new Response('null',{status:200})),/snapshot/i);
 await assert.rejects(api.loadTwiglUrl(link,async()=>new Response('x'.repeat(524289),{status:200})),/too large/i);
}
snapshots().then(()=>console.log('TWIGL modes, share, feedback, public snapshot guards: PASS')).catch(e=>{console.error(e);process.exitCode=1;});
