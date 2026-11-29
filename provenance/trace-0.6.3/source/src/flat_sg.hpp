// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include "dma_probe.hpp"
#include "import_policy.hpp"
// Own a flat table rather than entering the core allocator's chained/page
// allocation paths. Only this plugin may destroy these allocations.
template<class Ops> ProbeTable *createFlatSG(void **pages,unsigned count) {
    if(!pages || !count || count>ImportPolicy::maxImportBytes/4096)return nullptr;
    auto *t=Ops::allocateTable();if(!t)return nullptr;
    t->entries=nullptr;t->count=t->originalCount=count;
    t->entries=Ops::allocateEntries(count);
    if(!t->entries){Ops::releaseTable(t);return nullptr;}
    for(unsigned i=0;i<count;i++) {
        auto pointer=reinterpret_cast<unsigned long long>(pages[i]);
        if(!pointer || (pointer&3)) {
            Ops::releaseEntries(t->entries,count);Ops::releaseTable(t);return nullptr;
        }
        t->entries[i]=ProbeSG{};
        t->entries[i].pageLink=pointer|(i+1==count?2ULL:0ULL);
        t->entries[i].length=4096;
    }
    return t;
}
template<class Ops> void destroyFlatSG(ProbeTable *t) {
    if(!t)return;
    Ops::releaseEntries(t->entries,t->originalCount);Ops::releaseTable(t);
}
