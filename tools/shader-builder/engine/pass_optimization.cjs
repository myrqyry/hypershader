'use strict';
// Only fold exact, normal, nonzero binary32 scalar constants. Preserve
// the original token spelling everywhere else; no algebraic identities,
// reassociation, intrinsic folding, integer folding or fast-math.
const {analyze}=require('./pass_analysis.cjs');
const bits=new DataView(new ArrayBuffer(4));
function units(v){
    if(!Number.isFinite(v)||Math.fround(v)!==v||v===0)return null;
    bits.setFloat32(0,v);const raw=bits.getUint32(0),exponent=(raw>>>23)&255;
    if(exponent===0||exponent===255)return null;
    const magnitude=BigInt((raw&0x7fffff)|0x800000)<<BigInt(exponent-1);
    return raw>>>31?-magnitude:magnitude;
}
const unit=1n<<149n;
function exact(op,a,b){
    const x=units(a),y=units(b);
    if(x===null||y===null)return null;
    const value=op==='+'?a+b:op==='-'?a-b:op==='*'?a*b:a/b;
    const z=units(value);
    if(z===null)return null;
    const equal=op==='+'?x+y===z:op==='-'?x-y===z:op==='*'?x*y===z*unit:x*unit===z*y;
    return equal?value:null;
}
function fold(ast,expression){
    function visit(n){
        const children=(n.args??[]).map(visit);
        let value=null,operations=0;
        if(n.kind==='literal'&&n.type==='float'&&units(n.value)!==null)value=n.value;
        else if(n.kind==='unary'&&n.type==='float'&&['+','-'].includes(n.op)&&children[0].value!==null){
            value=n.op==='-'?-children[0].value:children[0].value;operations=children[0].operations+1;
        }else if(n.kind==='binary'&&n.type==='float'&&['+','-','*','/'].includes(n.op)&&children.every(c=>c.value!==null)){
            value=exact(n.op,children[0].value,children[1].value);
            if(value!==null)operations=children[0].operations+children[1].operations+1;
        }
        if(value!==null&&operations){
            const literal=String(value);
            return {value,operations,edits:[{start:n.start,end:n.end,text:'('+(/[.eE]/.test(literal)?literal:literal+'.0')+')',operations}]};
        }
        return {value,operations,edits:children.flatMap(c=>c.edits)};
    }
    const edits=visit(ast).edits.sort((a,b)=>b.start-a.start);
    let output=expression,previous=expression.length;
    for(const edit of edits){
        if(!Number.isInteger(edit.start)||!Number.isInteger(edit.end)||edit.start<0||edit.end>previous||edit.end<=edit.start)throw Error('invalid optimizer source range');
        output=output.slice(0,edit.start)+edit.text+output.slice(edit.end);previous=edit.start;
    }
    return {expression:output,folds:edits.reduce((n,e)=>n+e.operations,0)};
}
function optimize(modules,mode){
    if(mode===undefined)return {modules};
    if(mode!=='exact-constants')throw Error('optimization: expected exact-constants');
    const {functions}=analyze(modules);
    let folds=0;
    const changes=[];
    const result=modules.map(m=>({...m,functions:m.functions.map(f=>{
        const r=fold(functions.get(f.name).ast,f.expression);folds+=r.folds;
        if(r.folds)changes.push({sourceFile:m.path,function:f.name,folds:r.folds});
        return {...f,expression:r.expression};
    })}));
    // Reparse the resulting source as a typed module before emitting.
    analyze(result);
    return {modules:result,optimization:{mode,folds,changes}};
}
module.exports={optimize};
