#include <assert.h>
#include <stdio.h>
#include "shader/graph-budget.h"

int main(void)
{
    uint64_t bytes = 0;
    const uint32_t full[2] = {1, 1}, scaled[2] = {2, 4};
    const uint32_t rgba[2] = {4, 4}, half[2] = {8, 8};
    const uint64_t MiB = UINT64_C(1024) * 1024;
    assert(hs_graph_budget_bytes(1920, 1080, 4, full, rgba, 2, &bytes));
    assert(bytes == UINT64_C(1920)*1080*4*7 + 4);
    assert(hs_graph_budget_bytes(1920, 1080, 4, scaled, half, 2, &bytes));
    assert(bytes == UINT64_C(1920)*1080*4*3 + UINT64_C(960)*540*16 + UINT64_C(480)*270*16 + 4);
    assert(hs_graph_budget_bytes(237, 133, 4, scaled, half, 2, &bytes));
    assert(bytes == UINT64_C(237)*133*12 + UINT64_C(119)*67*16 + UINT64_C(60)*34*16 + 4);
    assert(hs_graph_budget_bytes(3840, 2160, 8, full, half, 2, &bytes) && bytes <= 512*MiB);
    assert(hs_graph_budget_bytes(7680, 4320, 4, full, rgba, 2, &bytes) && bytes > 512*MiB);
    assert(hs_graph_budget_bytes(240, 136, 4, full, half, 2, &bytes) && bytes > MiB);
    assert(hs_graph_budget_bytes(120, 68, 4, full, half, 2, &bytes) && bytes < MiB);
    assert(!hs_graph_budget_bytes(UINT32_MAX, UINT32_MAX, 8, full, half, 2, &bytes));
    assert(!hs_graph_budget_bytes(0, 1080, 4, full, rgba, 2, &bytes));
    const uint32_t invalid[2] = {0, 2};
    assert(!hs_graph_budget_bytes(1920, 1080, 4, invalid, rgba, 2, &bytes));
    assert(!hs_graph_budget_bytes(1920, 1080, 1, full, rgba, 2, &bytes));
    const uint32_t d3[] = {2,4,8}, b3[] = {8,8,8};
    assert(hs_graph_budget_bytes(237,133,4,d3,b3,3,&bytes));
    assert(bytes == UINT64_C(237)*133*12 + UINT64_C(119)*67*16 + UINT64_C(60)*34*16 + UINT64_C(30)*17*16 + 4);
    assert(!hs_graph_budget_bytes(240,136,4,d3,b3,0,&bytes));
    assert(!hs_graph_budget_bytes(240,136,4,d3,b3,9,&bytes));
    const uint32_t fixed_w[] = {37,5,0}, fixed_h[] = {160,141,0};
    const uint32_t fixed_d[] = {1,1,8}, float_bpp[] = {16,16,16};
    assert(hs_graph_budget_bytes_sized(1920,1080,4,fixed_d,fixed_w,fixed_h,float_bpp,3,&bytes));
    assert(bytes == UINT64_C(1920)*1080*12 + (UINT64_C(37)*160+UINT64_C(5)*141+UINT64_C(240)*135)*32 + 4);
    assert(!hs_graph_budget_bytes_sized(1920,1080,4,fixed_d,fixed_w,NULL,float_bpp,3,&bytes));
    const uint32_t bad_h[] = {0,141,0}, bad_d[] = {2,1,8}, huge_w[] = {8193,5,0};
    assert(!hs_graph_budget_bytes_sized(1920,1080,4,fixed_d,fixed_w,bad_h,float_bpp,3,&bytes));
    assert(!hs_graph_budget_bytes_sized(1920,1080,4,bad_d,fixed_w,fixed_h,float_bpp,3,&bytes));
    assert(!hs_graph_budget_bytes_sized(1920,1080,4,fixed_d,huge_w,fixed_h,float_bpp,3,&bytes));
    // One persistent state and three transient steps, inclusive last use.
    const uint32_t d4[]={2,2,2,2}, zeros[]={0,0,0,0}, formats[]={0,0,0,0}, bpp4[]={4,4,4,4};
    const bool trans[]={false,true,true,true};
    const unsigned ends[]={4,2,3,4};
    unsigned owner[4];
    assert(hs_graph_plan_slots_sized(4,d4,zeros,zeros,formats,trans,ends,owner));
    assert(owner[0]==0&&owner[1]==1&&owner[2]==2&&owner[3]==1);
    assert(hs_graph_planned_bytes_sized(1920,1080,4,d4,zeros,zeros,bpp4,trans,owner,4,&bytes));
    assert(bytes==UINT64_C(1920)*1080*12+UINT64_C(960)*540*4*4+4);
    const uint32_t different_format[]={0,0,0,2};
    assert(hs_graph_plan_slots_sized(4,d4,zeros,zeros,different_format,trans,ends,owner)&&owner[3]==3);
    const uint32_t fixed_d4[]={2,1,2,1}, fixed_width4[]={0,37,0,38}, fixed_height4[]={0,160,0,160};
    assert(hs_graph_plan_slots_sized(4,fixed_d4,fixed_width4,fixed_height4,formats,trans,ends,owner)&&owner[3]==3);
    const unsigned invalid_ends[]={4,0,3,4};
    assert(!hs_graph_plan_slots_sized(4,d4,zeros,zeros,formats,trans,invalid_ends,owner));
    puts("GRAPH_BUDGET_UNIT_PASS");
    return 0;
}
