'use strict';
// A bounded portable SDR swatch, not a general-purpose shader language.
const modes=['normal','add','multiply','screen','overlay','subtract','difference'];
const masks=['uniform','vertical','rim','grain'];
function fields(value,keys,where){
 if(!value||typeof value!=='object'||Array.isArray(value)||Object.keys(value).length!==keys.length||keys.some(k=>!Object.hasOwn(value,k)))throw Error(where+': invalid fields');
}
function unit(x){return typeof x==='number'&&Number.isFinite(x)&&x>=0&&x<=1;}
function rgb(x){return Array.isArray(x)&&x.length===3&&[0,1,2].every(i=>unit(x[i]));}
function validateMaterialStack(doc){
 fields(doc,['version','kind','base','layers'],'stack');
 if(doc.version!==1||doc.kind!=='material-stack'||!rgb(doc.base)||!Array.isArray(doc.layers)||doc.layers.length>8)throw Error('invalid material stack');
 for(const [i,layer] of doc.layers.entries()){
  fields(layer,['name','enabled','mode','color','opacity','mask','audio'],'layer '+i);
  if(typeof layer.name!=='string'||layer.name.length<1||layer.name.length>60||!layer.name.trim()||/[\x00-\x1f\x7f]/.test(layer.name)||typeof layer.enabled!=='boolean'||!modes.includes(layer.mode)||!masks.includes(layer.mask)||!rgb(layer.color)||!unit(layer.opacity)||!unit(layer.audio))throw Error('invalid layer '+i);
 }
 return structuredClone(doc);
}
const n=x=>{const s=String(x);return /[.eE]/.test(s)?s:s+'.0';};
const color=x=>'float3('+x.map(n).join(',')+')';
function compileMaterialStack(input,{target="swatch"}={}){
 if(!["swatch","filter"].includes(target))throw Error("invalid material stack target");
 const stack=validateMaterialStack(input),parameters=[];
 const lines=['float2 coord=saturate(v.uv);','float2 q=(coord-0.5)*2.0;','float radial=saturate(dot(q,q));','float rim=1.0-sqrt(max(0.0,1.0-radial));','float grain=0.5+0.5*sin(coord.x*64.0)*sin(coord.y*64.0);','float3 rgb='+color(stack.base)+';'];
 if(target==='filter'){
  parameters.push({name:'stack_mix',type:'float',default:1,min:0,max:1,step:0.01,label:'Mix',group:'Material'});
  lines.unshift('float4 src=image.Sample(dataSampler,v.uv);','if(stack_mix<=0.0||src.a<=0.000001) return src;');
  lines[lines.length-1]='float3 rgb=saturate(src.rgb/src.a);';
 }
 const expressions={uniform:'1.0',vertical:'coord.y',rim:'rim*rim',grain:'grain'};
 for(const [i,layer] of stack.layers.entries()){
  if(!layer.enabled)continue;
  const prefix='layer_'+(i+1);
  for(const [suffix,value,label] of [['opacity',layer.opacity,'Opacity'],['audio',layer.audio,'Audio Response']]){
   parameters.push({name:prefix+'_'+suffix,type:'float',default:value,min:0,max:1,step:0.01,label,group:'Layer '+(i+1)});
  }
  lines.push('rgb=lib_layer_'+layer.mode+'(rgb,'+color(layer.color)+','+prefix+'_opacity*('+expressions[layer.mask]+')*lerp(1.0,saturate(audio_envelope),'+prefix+'_audio));');
 }
 if(target==='filter'&&!stack.layers.some(l=>l.enabled))lines.splice(0,lines.length,'float4 src=image.Sample(dataSampler,v.uv);','return src;');
 if(target!=='filter'||stack.layers.some(l=>l.enabled))lines.push(target==='filter'?'return float4(lerp(src.rgb,rgb*src.a,saturate(stack_mix)),src.a);':'return float4(rgb,1.0);');
 return {version:1,kind:'pipeline',imports:['modules/material-layers.json'],parameters,passes:[{id:'material',size:{divisor:1},format:'rgba16f',reads:[],body:lines.join('\n')}],draw:{reads:[{pass:'material',frame:'current'}],body:'return hs_pass_material.Sample(dataSampler,v.uv);'}};
}
module.exports={validateMaterialStack,compileMaterialStack};
