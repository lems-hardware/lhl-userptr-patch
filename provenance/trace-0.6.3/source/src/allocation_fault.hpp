// SPDX-License-Identifier: BSD-2-Clause
#pragma once
// Caller serializes access. The kernel owns one native task reference for owner.
// Consumption clears the site but leaves ownership until takeRetired after unwind.
struct AllocationFault {
    unsigned long long owner=0;
    unsigned site=0;
    bool arm(unsigned long long key,unsigned target) {
        if(owner || !key || target<1 || target>4)return false;
        owner=key;site=target;return true;
    }
    bool consume(unsigned long long key,unsigned target) {
        if(!owner || owner!=key || !site || site!=target)return false;
        site=0;return true;
    }
    unsigned long long takeRetired() {
        if(site)return 0;
        auto key=owner;owner=0;return key;
    }
    unsigned long long clear() {site=0;return takeRetired();}
};
struct AllocationResources {
    unsigned slots=0,vectors=0,tables=0,entries=0,pages=0;
    bool empty() const {return !slots&&!vectors&&!tables&&!entries&&!pages;}
};
