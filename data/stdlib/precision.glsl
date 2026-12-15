// hypershader bounded fixed-point arithmetic, Q10.70, modulo 2^80.
// Independent implementation inspired by GLSL arbitrary-precision arithmetic.
// Eight little-endian base-1024 digits; two's complement signed representation.
// Every digit product and convolution sum is an exact float32 integer (<2^24).
#ifndef HS_PRECISION_H
#define HS_PRECISION_H
struct hs_fixed {float4 lo;float4 hi;};
hs_fixed hs_fixed_make(float4 lo,float4 hi){hs_fixed r;r.lo=lo;r.hi=hi;return r;}
hs_fixed hs_fixed_zero(){return hs_fixed_make(float4(0,0,0,0),float4(0,0,0,0));}
float hs_fixed_digit(hs_fixed a,int i){if(i<4)return a.lo[i];return a.hi[i-4];}
hs_fixed hs_fixed_set(hs_fixed a,int i,float v){if(i<4)a.lo[i]=v;else a.hi[i-4]=v;return a;}
bool hs_fixed_negative(hs_fixed a){return a.hi.w>=512.0;}
bool hs_fixed_equal(hs_fixed a,hs_fixed b){return a.lo.x==b.lo.x&&a.lo.y==b.lo.y&&a.lo.z==b.lo.z&&a.lo.w==b.lo.w&&a.hi.x==b.hi.x&&a.hi.y==b.hi.y&&a.hi.z==b.hi.z&&a.hi.w==b.hi.w;}
hs_fixed hs_fixed_add(hs_fixed a,hs_fixed b){
 hs_fixed r=hs_fixed_zero();float carry=0.0;
 for(int i=0;i<8;i++){
  float t=hs_fixed_digit(a,i)+hs_fixed_digit(b,i)+carry;
  carry=floor(t/1024.0);r=hs_fixed_set(r,i,t-carry*1024.0);
 }return r;
}
hs_fixed hs_fixed_neg(hs_fixed a){
 hs_fixed r=hs_fixed_zero();float carry=1.0;
 for(int i=0;i<8;i++){
  float t=1023.0-hs_fixed_digit(a,i)+carry;
  carry=floor(t/1024.0);r=hs_fixed_set(r,i,t-carry*1024.0);
 }return r;
}
hs_fixed hs_fixed_sub(hs_fixed a,hs_fixed b){return hs_fixed_add(a,hs_fixed_neg(b));}
// Multiply magnitudes then restore sign; truncate toward zero at 70 fractional bits.
hs_fixed hs_fixed_mul(hs_fixed a,hs_fixed b){
 bool negative=hs_fixed_negative(a)!=hs_fixed_negative(b);
 if(hs_fixed_negative(a))a=hs_fixed_neg(a);
 if(hs_fixed_negative(b))b=hs_fixed_neg(b);
 hs_fixed r=hs_fixed_zero();float carry=0.0;
 for(int k=0;k<15;k++){
  float t=carry;
  for(int i=0;i<8;i++){
   int j=k-i;
   if(j>=0&&j<8)t+=hs_fixed_digit(a,i)*hs_fixed_digit(b,j);
  }
  carry=floor(t/1024.0);
  if(k>=7)r=hs_fixed_set(r,k-7,t-carry*1024.0);
 }
 if(negative)r=hs_fixed_neg(r);
 return r;
}
bool hs_fixed_gt(hs_fixed a,hs_fixed b){
 if(hs_fixed_negative(a)!=hs_fixed_negative(b))return !hs_fixed_negative(a);
 for(int i=7;i>=0;i--){float x=hs_fixed_digit(a,i),y=hs_fixed_digit(b,i);if(x!=y)return x>y;}
 return false;
}
// Four exact 20-bit words, least significant first.
hs_fixed hs_fixed_words(float4 words){
 float4 high=floor(words/1024.0),low=words-high*1024.0;
 return hs_fixed_make(float4(low.x,high.x,low.y,high.y),float4(low.z,high.z,low.w,high.w));
}
// Conversion is for already bounded local float offsets, not high-precision centers.
hs_fixed hs_fixed_from_float(float v){
 float m=abs(v);hs_fixed r=hs_fixed_zero();
 for(int i=7;i>=0;i--){
  float digit=floor(m);r=hs_fixed_set(r,i,digit);m=(m-digit)*1024.0;
 }
 if(v<0.0)r=hs_fixed_neg(r);
 return r;
}
float hs_fixed_to_float(hs_fixed a){
 bool negative=hs_fixed_negative(a);if(negative)a=hs_fixed_neg(a);
 float v=0.0;
 for(int i=0;i<8;i++)v=v/1024.0+hs_fixed_digit(a,i);
 return negative?-v:v;
}
#endif
