// SPDX-License-Identifier: BSD-2-Clause
// Exact deployed LinuxKPI ABI. This probe owns a separate table, never the VMA's table.
#pragma once
struct ProbeSG {
    unsigned long long pageLink;
    unsigned offset, length;
    unsigned long long dmaAddress;
    unsigned dmaLength, padding;
    void *dmaMap;
};
struct ProbeTable { ProbeSG *entries; unsigned count, originalCount; };
static_assert(sizeof(ProbeSG)==40 && sizeof(ProbeTable)==16,"SG ABI");
static_assert(__builtin_offsetof(ProbeSG,dmaMap)==32,"DMA map ABI");
struct DMAReport {
    int status=1, held=0, mappedCount=0;
    unsigned pages=0, entries=0, released=0;
    unsigned long long bytes=0;
    bool tableFreed=false, unmapped=false;
};
template<class Ops> DMAReport runDMAProbe(void *drm,void *device,
    unsigned long long address,unsigned long long length,bool writable) {
    DMAReport r;
    // At most 64 pages implies at most 64 SG entries. The deployed allocator's
    // 102-entry page/chaining branch cannot be reached, so kfree is the right free.
    if(!drm || !device || !address || !length || (address&4095) || (length&4095) ||
        length>64*4096 || address+length<address || address+length>0x7ffffffff000ULL)return r;
    r.pages=static_cast<unsigned>(length/4096);
    void *pages[64]{};
    r.held=Ops::hold(address,length,writable,pages,r.pages);
    if(r.held<0){r.status=2;return r;} // The helper unwinds partial acquisition itself.
    // A positive short result still owns exactly that many returned page holds.
    if(static_cast<unsigned>(r.held)>r.pages){Ops::invariantFailure();return r;}
    if(static_cast<unsigned>(r.held)!=r.pages){r.status=3;}
    else {
        bool valid=true;
        for(unsigned i=0;i<r.pages;i++)if(!pages[i] || !Ops::validPage(pages[i]))valid=false;
        if(!valid)r.status=4;
        else {
            ProbeTable *table=Ops::table(drm,pages,r.pages);
            if(!table || reinterpret_cast<unsigned long long>(table)>=~4094ULL)r.status=5;
            else {
                // Helper byte guards and bounded input establish a single chunk.
                if(!table->entries || !table->count || table->count!=table->originalCount ||
                    table->count>r.pages){Ops::invariantFailure();return r;}
                r.entries=table->count;
                unsigned long long total=0;
                for(unsigned i=0;i<r.entries;i++) {
                    const auto &sg=table->entries[i];
                    if((sg.pageLink&1) || !sg.length || sg.offset || (sg.length&4095) ||
                        bool(sg.pageLink&2)!=(i+1==r.entries))valid=false;
                    total+=sg.length;
                }
                if(!valid || total!=length)r.status=6;
                else {
                    r.mappedCount=Ops::map(device,table,writable);
                    // This LinuxKPI helper returns zero on failure after destroying
                    // any partial DMA map. Do not unmap that destroyed handle.
                    if(r.mappedCount<=0)r.status=7;
                    else {
                        valid=static_cast<unsigned>(r.mappedCount)==r.entries;
                        for(unsigned i=0;i<r.entries;i++) {
                            const auto &sg=table->entries[i];
                            if(!sg.dmaLength || sg.dmaLength!=sg.length || (sg.dmaAddress&4095) ||
                                sg.dmaAddress+sg.dmaLength<sg.dmaAddress)valid=false;
                            r.bytes+=sg.dmaLength;
                        }
                        r.status=valid && r.bytes==length?0:8;
                        Ops::unmap(device,table,writable);r.unmapped=true;
                    }
                }
                Ops::freeTable(table);r.tableFreed=true;
            }
        }
    }
    for(int i=r.held;i>0;i--){Ops::unwire(pages[i-1]);r.released++;}
    return r;
}
