const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const base = path.join(__dirname,'../tools/shader-builder');
const context = vm.createContext({console,window:{}});
for(const name of ['engine/graph.js','nodes/colormap-kernels.js','engine/codegen.js','nodes/catalog.js','nodes/catalog_extended.js','native_bridge.js'])
    vm.runInContext(fs.readFileSync(path.join(base,name),'utf8'),context,{filename:name});
const bridge = context.window.nativeGraph;
const g = {version:1,name:"Native test",nodes:[
    {id:'node_12',type:'input_color',position:{x:2,y:3},values:{r:0.25,g:0.5,b:0.75,a:1}},
    {id:'node_17',type:'output_color',position:{x:300,y:0},values:{}}
],edges:[{from:{nodeId:'node_12',port:'output'},to:{nodeId:'node_17',port:'color'}}]};
assert.match(bridge.compile(JSON.stringify(g)), /float4 v0 = float4\(0.25, 0.5, 0.75, 1.0\)/);
assert.ok(JSON.parse(bridge.catalog()).categories.length > 12);
function bad(mutate, error) {
    const a=JSON.parse(JSON.stringify(g)); mutate(a); assert.throws(()=>bridge.validate(JSON.stringify(a)), error);
}
bad(a=>a.nodes.push(a.nodes[0]), /duplicate/i);
bad(a=>a.nodes[0].id='bad name', /id/i);
bad(a=>a.nodes[0].values.r='0; evil()', /value/i);
bad(a=>a.edges[0].to.port='missing', /port/i);
bad(a=>a.edges.push(a.edges[0]), /occupied/i);
bad(a=>a.nodes[0].type='nonexistent', /unknown/i);
bad(a=>a.version=2, /version/i);
const cycle={version:1,nodes:[{id:'node_1',type:'math_add',position:{x:0,y:0},values:{}},{id:'node_2',type:'math_add',position:{x:0,y:0},values:{}}],edges:[
    {from:{nodeId:'node_1',port:'result'},to:{nodeId:'node_2',port:'a'}},
    {from:{nodeId:'node_2',port:'result'},to:{nodeId:'node_1',port:'a'}}
]};
assert.throws(()=>bridge.validate(JSON.stringify(cycle)),/cycle/i);
console.log('PASS: native bridge catalog, actual codegen, malformed graphs, duplicates, cycle and value rejection');
