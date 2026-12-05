#pragma once
#include <cstdint>

// Research fixture only. Producer lifetime and sequence are supplied by
// the owner of the exact depth resource, never inferred from a pointer.
struct DepthIdentity {
    uint64_t owner=0,sequence=0;
    uint32_t width=0,height=0,format=0;
    bool valid() const {return owner&&sequence&&width&&height&&format;}
    bool operator==(const DepthIdentity& b) const {
        return owner==b.owner&&sequence==b.sequence&&width==b.width&&height==b.height&&format==b.format;
    }
};
class HierarchyCache {
    DepthIdentity key{};
public:
    bool matches(const DepthIdentity& candidate) const {
        return key.valid()&&candidate.valid()&&key==candidate;
    }
    void invalidate(){key={};}
    // Call only after the bound build completed successfully.
    void publish(const DepthIdentity& candidate){key=candidate.valid()?candidate:DepthIdentity{};}
};
