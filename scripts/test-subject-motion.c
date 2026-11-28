#include "interop/sight_subject_motion.h"
#include <assert.h>
#include <stdio.h>
static struct hs_sight_subject_stats sample(float x,float y,float area){
    struct hs_sight_subject_stats s={0};s.present=area>0;s.center[0]=x;s.center[1]=y;s.coverage=area;return s;
}
int main(void){
    struct hs_subject_motion m={0};
    struct hs_sight_subject_stats s=sample(.25f,.25f,.04f);
    hs_subject_motion_step(&m,&s,1,1,1,1000000000,320,240,640,480);
    assert(!m.valid);
    s=sample(.35f,.20f,.09f);
    hs_subject_motion_step(&m,&s,2,1,1,1200000000,320,240,640,480);
    assert(m.valid&&fabsf(m.vx-.5f)<1e-5f&&fabsf(m.vy+.25f)<1e-5f&&fabsf(m.scale-.5f)<1e-5f);
    hs_subject_motion_step(&m,&s,2,1,1,1200000000,320,240,640,480);
    assert(m.valid&&fabsf(m.vx-.5f)<1e-5f);
    hs_subject_motion_step(&m,&s,3,1,1,1400000000,320,240,640,480);
    assert(m.valid&&m.vx==0&&m.vy==0&&m.scale==0);
    hs_subject_motion_step(&m,&s,4,2,1,1600000000,320,240,640,480);
    assert(!m.valid);
    hs_subject_motion_step(&m,&s,5,2,2,1800000000,320,240,640,480);
    assert(!m.valid);
    hs_subject_motion_step(&m,&s,6,2,2,2000000000,320,240,800,480);
    assert(!m.valid);
    hs_subject_motion_step(&m,&s,7,2,2,3000000000,320,240,800,480);
    assert(!m.valid);
    hs_subject_motion_step(&m,&s,8,2,2,2990000000,320,240,800,480);
    assert(!m.valid);
    s=sample(.3f,.3f,0);
    hs_subject_motion_step(&m,&s,9,2,2,3200000000,320,240,800,480);
    assert(!m.valid&&!m.sequence);
    s=sample(.3f,.3f,.2f);
    hs_subject_motion_step(&m,&s,10,2,2,3400000000,320,240,800,480);
    assert(!m.valid);
    s.center[0]=NAN;
    hs_subject_motion_step(&m,&s,11,2,2,3600000000,320,240,800,480);
    assert(!m.valid&&!m.sequence);
    puts("SUBJECT_MOTION_UNIT_PASS=1");
}
