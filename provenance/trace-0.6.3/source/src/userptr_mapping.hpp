// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include "dma_probe.hpp"
#include "import_policy.hpp"
struct UserptrMapping {
    void **pages=nullptr;
    unsigned capacity=0;
    ProbeTable *table=nullptr;
    void *drm=nullptr, *device=nullptr;
    unsigned count=0;
    bool writable=false, mapped=false;
};
template<class Ops> void unmapUserptr(UserptrMapping &m) {
    if(m.mapped){Ops::unmap(m.device,m.table,m.writable);m.mapped=false;}
}
template<class Ops> void freeUserptr(UserptrMapping &m) {
    unmapUserptr<Ops>(m);
    if(m.table){Ops::freeTable(m.table);m.table=nullptr;}
    while(m.count)Ops::unwire(m.pages[--m.count]);
    if(m.pages){Ops::freePages(m.pages,m.capacity);m.pages=nullptr;m.capacity=0;}
}
template<class Ops> int mapUserptr(UserptrMapping &m,unsigned long long length) {
    if(m.mapped)return 0;
    int mapped=Ops::map(m.device,m.table,m.writable);
    if(mapped<=0)return -12;
    m.mapped=true;
    bool valid=static_cast<unsigned>(mapped)==m.table->count;
    unsigned long long bytes=0;
    for(unsigned i=0;i<m.table->count;i++) {
        const auto &sg=m.table->entries[i];
        if(sg.dmaLength!=sg.length || !sg.dmaLength || (sg.dmaAddress&4095) ||
            sg.dmaAddress+sg.dmaLength<sg.dmaAddress)valid=false;
        bytes+=sg.dmaLength;
    }
    if(valid && bytes==length)return 0;
    unmapUserptr<Ops>(m);return -5;
}
template<class Ops> int createUserptr(UserptrMapping &m,void *drm,void *device,
    unsigned long long address,unsigned long long length,bool writable) {
    if(m.table || m.count || m.mapped || m.pages || m.capacity)return -16;
    if(!drm || !device || !address || !length || (address&4095) || (length&4095) ||
        length>ImportPolicy::maxImportBytes || address+length<address || address+length>0x7ffffffff000ULL)return -45;
    m.drm=drm;m.device=device;m.writable=writable;
    unsigned count=static_cast<unsigned>(length/4096);
    m.pages=Ops::allocatePages(count);
    if(!m.pages)return -12;
    m.capacity=count;
    int held=Ops::hold(address,length,writable,m.pages,count);
    if(held<0){freeUserptr<Ops>(m);return -14;}
    if(static_cast<unsigned>(held)>count){Ops::invariantFailure();return -5;}
    m.count=static_cast<unsigned>(held);
    int error=0;
    if(m.count!=count)error=-14;
    for(unsigned i=0;!error && i<count;i++)if(!m.pages[i] || !Ops::validPage(m.pages[i]))error=-14;
    if(!error) {
        auto *t=Ops::table(drm,m.pages,count);
        if(!t || reinterpret_cast<unsigned long long>(t)>=~4094ULL)error=-12;
        else {
            m.table=t;
            if(!t->entries || !t->count || t->count!=t->originalCount || t->count>count){Ops::invariantFailure();return -5;}
            unsigned long long bytes=0;
            for(unsigned i=0;i<t->count;i++) {
                const auto &sg=t->entries[i];
                if((sg.pageLink&1) || !sg.length || sg.offset || (sg.length&4095) ||
                    bool(sg.pageLink&2)!=(i+1==t->count))error=-5;
                bytes+=sg.length;
            }
            if(bytes!=length)error=-5;
            if(!error)error=mapUserptr<Ops>(m,length);
        }
    }
    if(error)freeUserptr<Ops>(m);
    return error;
}

// This controller is shared by the kernel hooks and host lifecycle tests.
// Ops must serialize these functions and provide guarded VMA publication.
struct UserptrSlot {
    UserptrSlot *next=nullptr;
    void *vma=nullptr;
    unsigned long long address=0,length=0,sequence=0,owner=0,accountingOwner=0;
    int diagnosticCreatorPid=0;
    UserptrMapping memory;
};
template<class Ops> int repopulateUserptr(UserptrSlot &s,unsigned long long sequence) {
    // The shim does not deliver invalidations. A changed actual sequence is
    // unsupported here, rather than falsely accepting stale pinned memory.
    if(sequence!=s.sequence)return -35;
    int error=mapUserptr<Ops>(s.memory,s.length);
    if(!error)Ops::publish(s.vma,s.memory.table,sequence);
    return error;
}
template<class Ops> void detachUserptr(UserptrSlot &s) {
    Ops::clear(s.vma);
    freeUserptr<Ops>(s.memory);
    s.vma=nullptr;
}

// Heap storage is separate from explicit qualification limits. All registry
// access is serialized by the existing mapping lock in the kernel hooks.
template<class Ops> struct UserptrRegistry {
    UserptrSlot *head=nullptr;
    unsigned count=0;
    unsigned long long bytes=0;
    UserptrSlot *find(void *vma) {
        for(auto *s=head;s;s=s->next)if(s->vma==vma)return s;
        return nullptr;
    }
    UserptrSlot *allocate(unsigned long long accountingOwner,unsigned long long length) {
        if(!accountingOwner || !length || (length&4095) || length>ImportPolicy::maxImportBytes ||
           count>=ImportPolicy::maxGlobalRecords || bytes>ImportPolicy::maxGlobalBytes ||
           length>ImportPolicy::maxGlobalBytes-bytes)return nullptr;
        unsigned ownerRecords=0;unsigned long long ownerBytes=0;
        for(auto *s=head;s;s=s->next)if(s->accountingOwner==accountingOwner){ownerRecords++;ownerBytes+=s->length;}
        if(ownerRecords>=ImportPolicy::maxOwnerRecords || ownerBytes>ImportPolicy::maxOwnerBytes ||
           length>ImportPolicy::maxOwnerBytes-ownerBytes)return nullptr;
        auto *s=Ops::allocateSlot();if(s){s->accountingOwner=accountingOwner;s->length=length;}return s;
    }
    void insert(UserptrSlot *s) {s->next=head;head=s;count++;bytes+=s->length;}
    void erase(UserptrSlot *s) {
        auto **link=&head;
        while(*link && *link!=s)link=&(*link)->next;
        if(!*link){Ops::invariantFailure();return;}
        *link=s->next;count--;bytes-=s->length;Ops::freeSlot(s);
    }
};
