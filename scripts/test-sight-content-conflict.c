#include <assert.h>
#include <stdio.h>
#include "interop/content_revision.h"
int main(void)
{
    const struct hs_content_revision a={1,1},b={1,2},c={2,1},unknown={0},partial={1,0};
    assert(!hs_content_conflict(a,a));
    assert(hs_content_conflict(a,b));
    assert(hs_content_conflict(a,c));
    assert(!hs_content_conflict(a,unknown));
    assert(!hs_content_conflict(unknown,b));
    assert(!hs_content_conflict(partial,b));
    puts("SIGHT_CONTENT_CONFLICT_PASS");
}
