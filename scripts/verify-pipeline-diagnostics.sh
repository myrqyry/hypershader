#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/hs-pipeline-diagnostics-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$work/config"
g++ -std=c++17 -O2 -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/scripts/verify-shader-builder-obs.cpp" -o "$work/probe" $(pkg-config --libs libobs)
mode=software
if [[ "${HS_PIPELINE_HARDWARE:-0}" == 1 ]]; then mode=hardware; fi
node "$repo/scripts/test-pipeline-diagnostics.cjs"
node - "$repo" "$work" "$mode" <<'JS'
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {spawnSync}=require('node:child_process');
const [repo,work,mode]=process.argv.slice(2);
const source=JSON.parse(fs.readFileSync(path.join(repo,'tools/shader-builder/examples/persistent-glow.pipeline.json')));
const {normalize,compile}=require(path.join(repo,'tools/shader-builder/engine/pass_authoring.cjs'));
const original=JSON.stringify(source);
function check(name,doc,expected,code,stage){
    const dir=path.join(work,name);fs.mkdirSync(dir);fs.mkdirSync(path.join(dir,'home'));fs.mkdirSync(path.join(dir,'config'));
    const input=path.join(dir,'source.json'),raw=JSON.stringify(doc);
    fs.writeFileSync(input,raw);
    const r=spawnSync(process.execPath,[path.join(repo,'tools/shader-builder/pipeline_native_check.cjs'),input,dir,path.join(work,'probe'),mode],{encoding:'utf8'});
    assert.equal(r.status,expected?0:1,r.stderr+' '+r.stdout);
    const receipt=JSON.parse(r.stdout);
    assert.equal(receipt.ok,expected);
    assert.equal(fs.readFileSync(input,'utf8'),raw);
    if(code==='HS_PIPELINE_CONTRACT'){
        assert.equal(receipt.diagnostics[0].code,code);
        assert.equal(receipt.diagnostics[0].pointer,'/passes/1');
        assert.equal(receipt.diagnostics[0].stage,'blur');
        assert.equal(fs.existsSync(path.join(dir,'generated.effect')),false);
    }else{
        const digest=crypto.createHash('sha256').update(compile(normalize(doc))).digest('hex');
        assert.equal(receipt.effectSha256,digest);
        assert.match(receipt.adapter,mode==='hardware'?/NVIDIA|AMD|Intel/i:/llvmpipe/i);
        if(expected)assert.equal(receipt.diagnostics.filter(x=>x.severity==='error').length,0);
        else{
            const d=receipt.diagnostics.find(x=>x.code===code&&x.stage===stage&&x.message.includes('missing_symbol'));
            assert.ok(d,JSON.stringify(receipt));
            assert.equal(d.pointer,stage==='draw'?'/draw/body':'/passes/1/body');
            assert.equal(d.coordinateSpace,'backend');assert.equal(d.bodyLine,null);
        }
    }
    console.log('PIPELINE_DIAGNOSTIC_CASE '+name+' PASS=1');
}
const bad=structuredClone(source);
bad.passes[1].body='float4 c=hs_pass_trail.Sample(textureSampler,v.uv);\nreturn float4(c.rgb * missing_symbol,1.0);';
check('bad-blur',bad,false,'HS_NATIVE_BACKEND','blur');
bad.passes[1].body=source.passes[1].body;
check('repaired',bad,true);
bad.draw.body='return hs_pass_blur.Sample(textureSampler,v.uv)*missing_symbol;';
check('bad-draw',bad,false,'HS_NATIVE_BACKEND','draw');
bad.passes[1].reads=[];
check('bad-contract',bad,false,'HS_PIPELINE_CONTRACT');
assert.equal(JSON.stringify(source),original);
JS
