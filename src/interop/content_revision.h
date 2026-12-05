#pragma once
#include <stdint.h>
#include <stdbool.h>
struct hs_content_revision { uint64_t generation,revision; };
static inline bool hs_content_valid(struct hs_content_revision r)
{ return r.generation && r.revision; }
static inline bool hs_content_equal(struct hs_content_revision a,struct hs_content_revision b)
{ return hs_content_valid(a)&&a.generation==b.generation&&a.revision==b.revision; }
/* Absence of a certificate is not a contradiction. */
static inline bool hs_content_conflict(struct hs_content_revision a,struct hs_content_revision b)
{ return hs_content_valid(a)&&hs_content_valid(b)&&!hs_content_equal(a,b); }
