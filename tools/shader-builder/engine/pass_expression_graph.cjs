'use strict';
const crypto=require('node:crypto');
const {prepare}=require('./pass_modules.cjs');
const {analyze}=require('./pass_analysis.cjs');
const binary=['+','-','*','/','%','==','!=','<','>','<=','>=','&&','||'];
const unary=['+','-','!'];
const hash=s=>crypto.createHash('sha256').update(s).digest('hex');
const canonical=x=>Array.isArray(x)?x.map(canonical):x&&typeof x==='object'?Object.fromEntries(Object.keys(x).sort().map(k=>[k,canonical(x[k])])):x;
function read(source,root,name){
    const {ir,generated}=prepare(source,root);
    const {functions}=analyze(ir.modules);
    const f=functions.get(name);
    if(!f)throw Error('unknown imported helper '+name);
    const sourceSha256=generated.dependencies.find(d=>d.path===f.modulePath)?.sha256;
    const revision=hash(JSON.stringify(canonical({source,dependencies:generated.dependencies,function:name,expression:f.expression})));
    const nodes=[],edges=[],lookup=new Map();
    function walk(n,id){
        lookup.set(id,n);
        let text,editable=false;
        if(n.kind==='literal'){
            text=f.expression.slice(n.column-1).match(/^(?:true|false|(?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?[fF]?)/)?.[0];
            editable=true;
        }else if(n.kind==='swizzle'){text=n.indices.map(i=>'xyzw'[i]).join('');editable=true;}
        else if(n.kind==='variable'||n.kind==='call'){text=n.name;editable=true;}
        else if(n.kind==='binary'||n.kind==='unary'){text=n.op;editable=true;}
        else text='?:';
        if(!text)throw Error('missing expression node token');
        nodes.push({id,kind:n.kind,type:n.type,text,editable,start:n.start,end:n.end,column:n.column});
        for(const [i,child] of (n.args??[]).entries()){
            const childId=id+'.'+i;
            edges.push({from:childId,to:id,input:i});walk(child,childId);
        }
    }
    walk(f.ast,'0');
    return {f,lookup,report:{version:1,function:name,sourceFile:f.modulePath,pointer:f.pointer,sourceSha256,revision,expression:f.expression,parameters:f.parameters,returnType:f.returns,nodes,edges}};
}
function graph(source,root,name){return read(source,root,name).report;}
function shape(n){
    return {kind:n.kind,type:n.type,...(n.op!==undefined?{op:n.op}:{}),...(n.name!==undefined?{name:n.name}:{}),...(n.value!==undefined?{value:n.value}:{}),...(n.indices?{indices:n.indices}:{}),args:(n.args??[]).map(shape)};
}
function editGraph(source,root,name,revision,edit){
    const {f,lookup,report}=read(source,root,name);
    if(revision!==report.revision)throw Error('stale expression graph revision; reload first');
    if(!edit||typeof edit!=='object'||Array.isArray(edit))throw Error('invalid graph edit');
    const next=structuredClone(source);
    const overrides=(next.expressionOverrides??[]).filter(o=>o.function!==name);
    if(edit.reset===true&&Object.keys(edit).length===1){
        if(overrides.length)next.expressionOverrides=overrides;else delete next.expressionOverrides;
        return {source:next,...graph(next,root,name)};
    }
    if(Object.keys(edit).length!==2||typeof edit.node!=='string'||(!Object.hasOwn(edit,'value')&&!Object.hasOwn(edit,'copyFrom')))throw Error('expected node and value or copyFrom');
    const n=lookup.get(edit.node);
    if(!n)throw Error('unknown graph node');
    const original=f.expression;
    const snippet=node=>original.slice(node.start,node.end);
    let replacement,start=n.start,end=n.end;
    let expected=shape(f.ast);
    const indices=edit.node.split('.').slice(1).map(Number);
    let parent=null,target=expected,slot=0;
    for(const i of indices){parent=target;slot=i;target=target.args[i];}
    if(Object.hasOwn(edit,'copyFrom')){
        const other=lookup.get(edit.copyFrom);
        if(!other||edit.copyFrom===edit.node||edit.node.startsWith(edit.copyFrom+'.'))throw Error('invalid copy or ancestor cycle');
        if(other.type!==n.type)throw Error('connection type mismatch');
        replacement='('+snippet(other)+')';
        if(parent)parent.args[slot]=shape(other);else expected=shape(other);
    }else{
        const value=edit.value;
        if(typeof value!=='string'||value.length>64)throw Error('invalid node value');
        if(n.kind==='literal'){
            if(n.type==='bool'?!/^(true|false)$/.test(value):n.type==='int'?!/^\d+$/.test(value):! /^(?:(?:\d+\.\d*|\.\d+)(?:[eE][+-]?\d+)?[fF]?|\d+[eE][+-]?\d+[fF]?|\d+[fF])$/.test(value))throw Error('invalid literal type');
            target.value=n.type==='bool'?value==='true':Number(value.replace(/[fF]$/,''));
            start=n.column-1;end=start+report.nodes.find(x=>x.id===edit.node).text.length;replacement=value;
        }else if(n.kind==='binary'||n.kind==='unary'){
            if(!(n.kind==='binary'?binary:unary).includes(value))throw Error('invalid operator');
            target.op=value;
            replacement=n.kind==='binary'?'(('+snippet(n.args[0])+') '+value+' ('+snippet(n.args[1])+'))':'('+value+'('+snippet(n.args[0])+'))';
        }else if(n.kind==='swizzle'){
            if(!/^[xyzw]{1,4}$/.test(value)||value.length!==n.indices.length)throw Error('invalid swizzle width');
            target.indices=[...value].map(c=>'xyzw'.indexOf(c));
            start=n.column-1;end=start+n.indices.length;replacement=value;
        }else if(n.kind==='variable'||n.kind==='call'){
            if(!/^[A-Za-z_][A-Za-z0-9_]*$/.test(value))throw Error('invalid identifier');
            target.name=value;start=n.column-1;end=start+n.name.length;replacement=value;
        }else throw Error('node is not directly editable');
    }
    const expression=original.slice(0,start)+replacement+original.slice(end);
    overrides.push({function:name,sourceSha256:report.sourceSha256,expression});
    next.expressionOverrides=overrides;
    const result=read(next,root,name);
    if(JSON.stringify(shape(result.f.ast))!==JSON.stringify(expected))throw Error('edit changes expression structure or type outside the selected node');
    return {source:next,...result.report};
}
module.exports={graph,editGraph};
