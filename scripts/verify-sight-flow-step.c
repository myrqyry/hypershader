#include "interop/sight_flow_step.h"
#include <stdio.h>
int main(void)
{
    bool first=!hs_sight_flow_step(0,100,true);
    bool newer=hs_sight_flow_step(100,101,true);
    bool repeated=!hs_sight_flow_step(101,101,true);
    bool missing=!hs_sight_flow_step(101,102,false);
    bool rewind=!hs_sight_flow_step(101,99,true);
    bool skipped=hs_sight_flow_step(101,105,true);
    printf("SIGHT_FLOW_STEP first=%d newer=%d repeated=%d missing=%d rewind=%d skipped=%d\n",
        first,newer,repeated,missing,rewind,skipped);
    bool linked=hs_sight_flow_linked_step(101,105,101,true,true);
    bool gap=!hs_sight_flow_linked_step(101,105,104,true,true);
    bool unknown=!hs_sight_flow_linked_step(101,105,0,true,false);
    bool missing_link=!hs_sight_flow_linked_step(101,105,101,true,false);
    bool absent=!hs_sight_flow_linked_step(101,105,101,false,true);
    bool invalid=!hs_sight_flow_linked_step(0,105,0,true,true)&&
        !hs_sight_flow_linked_step(105,105,105,true,true)&&
        !hs_sight_flow_linked_step(105,104,105,true,true);
    printf("SIGHT_FLOW_LINKED match=%d gap=%d unknown=%d missing_link=%d absent=%d invalid=%d\n",
        linked,gap,unknown,missing_link,absent,invalid);
    return !(first&&newer&&repeated&&missing&&rewind&&skipped&&linked&&gap&&unknown&&missing_link&&absent&&invalid);
}
