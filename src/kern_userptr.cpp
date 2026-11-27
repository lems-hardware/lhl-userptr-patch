// SPDX-License-Identifier: BSD-2-Clause
#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include "supported_profiles.hpp"
#include "abi_checks.hpp"
#include "userptr_mapping.hpp"
#include "flat_sg.hpp"
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <mach/vm_param.h>
extern "C" int proc_selfpid(void);
static mach_vm_address_t originalPopulate, originalBind, originalFree, originalUnmap, lkpiCurrent;
static IOLock *mappingLock;
inline void *operator new(size_t,void *memory) {return memory;}
static unsigned long long read64(const void *object,unsigned offset) {
    const auto *p=static_cast<const unsigned char *>(object)+offset;
    unsigned long long value=0;for(unsigned i=0;i<8;i++)value|=static_cast<unsigned long long>(p[i])<<(8*i);
    return value;
}
static mach_vm_address_t holdPages, pagesToSG, dmaMap, dmaUnmap, freeMemory, unwirePage;
struct KernelDMAOps {
    static void **allocatePages(unsigned count) {
        auto *memory=static_cast<void **>(IOMalloc(static_cast<size_t>(count)*sizeof(void *)));
        if(memory)for(unsigned i=0;i<count;i++)memory[i]=nullptr;
        return memory;
    }
    static void freePages(void **pages,unsigned count) {IOFree(pages,static_cast<size_t>(count)*sizeof(void *));}
    static UserptrSlot *allocateSlot() {
        void *memory=IOMalloc(sizeof(UserptrSlot));
        return memory?new(memory) UserptrSlot{}:nullptr;
    }
    static void freeSlot(UserptrSlot *slot) {slot->~UserptrSlot();IOFree(slot,sizeof(UserptrSlot));}

    static int hold(unsigned long long a,unsigned long long n,bool w,void **p,unsigned count) {
        SYSLOG("XeUserptrFix","SG_HOLD_ENTER pages=%u",count);
        return reinterpret_cast<int (*)(void *,unsigned long long,unsigned long long,int,void **,int)>(holdPages)(nullptr,a,n,w?3:1,p,count);
    }
    static bool validPage(void *page) {auto pa=read64(page,0x20);return pa>=4096 && !(pa&4095);}
    static ProbeTable *allocateTable() {return static_cast<ProbeTable *>(IOMalloc(sizeof(ProbeTable)));}
    static ProbeSG *allocateEntries(unsigned n) {return static_cast<ProbeSG *>(IOMalloc(static_cast<size_t>(n)*sizeof(ProbeSG)));}
    static void releaseTable(ProbeTable *t) {IOFree(t,sizeof(ProbeTable));}
    static void releaseEntries(ProbeSG *s,unsigned n) {IOFree(s,static_cast<size_t>(n)*sizeof(ProbeSG));}
    static ProbeTable *table(void *,void **pages,unsigned count) {
        return createFlatSG<KernelDMAOps>(pages,count);
    }
    static int map(void *device,ProbeTable *t,bool w) {
        SYSLOG("XeUserptrFix","SG_DMA_MAP_ENTER entries=%u",t->count);
        return reinterpret_cast<int (*)(void *,ProbeSG *,int,int,unsigned long)>(dmaMap)(device,t->entries,t->count,w?0:1,0x30);
    }
    static void unmap(void *device,ProbeTable *t,bool w) {
        SYSLOG("XeUserptrFix","SG_DMA_UNMAP_ENTER entries=%u",t->count);
        reinterpret_cast<void (*)(void *,ProbeSG *,int,int,unsigned long)>(dmaUnmap)(device,t->entries,t->originalCount,w?0:1,0);
    }
    static void freeTable(ProbeTable *t) {destroyFlatSG<KernelDMAOps>(t);}
    static void unwire(void *page) {reinterpret_cast<void (*)(void *,unsigned char)>(unwirePage)(page,0xff);}
    static void invariantFailure() {panic("XeUserptrFix: pinned helper ABI contract violated");}
};
static unsigned populateCount, bindCount;
static unsigned long long acquire64(const void *vma,unsigned offset) {
    return __atomic_load_n(reinterpret_cast<const unsigned long long *>(static_cast<const unsigned char *>(vma)+offset),__ATOMIC_ACQUIRE);
}
static void store64(void *vma,unsigned offset,unsigned long long value) {
    __atomic_store_n(reinterpret_cast<unsigned long long *>(static_cast<unsigned char *>(vma)+offset),value,__ATOMIC_RELEASE);
}
struct MappingOps: KernelDMAOps {
    static void publish(void *vma,ProbeTable *table,unsigned long long sequence) {
        store64(vma,0x128,reinterpret_cast<unsigned long long>(table));
        store64(vma,0x130,sequence);
    }
    static void clear(void *vma) {store64(vma,0x130,0x7fffffffffffffffULL);store64(vma,0x128,0);}
};
static UserptrRegistry<KernelDMAOps> registry;
static UserptrSlot *lookup(void *vma) {return registry.find(vma);}
static bool equalBytes(const void *a,const unsigned char *b,size_t n) {
    auto p=static_cast<const unsigned char *>(a);
    for(size_t i=0;i<n;i++)if(p[i]!=b[i])return false;
    return true;
}
static int populateLocked(void *uvma,unsigned seq,int pid) {
    auto address=read64(uvma,0x28),length=read64(uvma,0x20),owner=read64(uvma,0xf0);
    auto sequence=acquire64(uvma,0x110);
    bool writable=!(read64(uvma,0x10)&4);
    bool rangeMatch=address==read64(uvma,0x100) && length==read64(uvma,0x108);
    auto *existing=lookup(uvma);
    if(existing) {
        if(!rangeMatch || existing->address!=address || existing->length!=length || existing->owner!=owner || existing->memory.writable!=writable ||
            acquire64(uvma,0x128)!=reinterpret_cast<unsigned long long>(existing->memory.table))return -5;
        int error=repopulateUserptr<MappingOps>(*existing,sequence);
        SYSLOG("XeUserptrFix","USERPTR_REUSE seq=%u pid=%d result=%d mapped=%d active=%u",seq,pid,error,existing->memory.mapped,registry.count);
        return error;
    }
    auto current=reinterpret_cast<void *(*)()>(lkpiCurrent)();
    bool ownerMatch=owner && current && owner==read64(current,8);
    if(!ownerMatch || !rangeMatch || current_task()==kernel_task || acquire64(uvma,0x128) || !sequence || (sequence&1)) {
        SYSLOG("XeUserptrFix","USERPTR_REFUSED seq=%u owner_match=%d range_match=%d",seq,ownerMatch,rangeMatch);return -45;
    }
    auto vm=read64(uvma,0),drm=vm?read64(reinterpret_cast<void *>(vm),0x148):0;
    auto device=drm?read64(reinterpret_cast<void *>(drm),8):0;
    if(!device || !read64(reinterpret_cast<void *>(device),0x90))return -45;
    UserptrSlot *slot=registry.allocate(owner,length);
    if(!slot)return -12;
    int error=createUserptr<MappingOps>(slot->memory,reinterpret_cast<void *>(drm),reinterpret_cast<void *>(device),address,length,writable);
    if(error){KernelDMAOps::freeSlot(slot);return error;}
    // Do not publish if an invalidation changed the actual sequence while wiring.
    if(acquire64(uvma,0x110)!=sequence){freeUserptr<MappingOps>(slot->memory);KernelDMAOps::freeSlot(slot);return -35;}
    slot->address=address;slot->length=length;slot->sequence=sequence;slot->owner=owner;slot->vma=uvma;
    MappingOps::publish(uvma,slot->memory.table,sequence);registry.insert(slot);
    SYSLOG("XeUserptrFix","USERPTR_PUBLISHED seq=%u pid=%d pages=%u entries=%u bytes=%llu mapped=1 active=%u",seq,pid,slot->memory.count,slot->memory.table->count,length,registry.count);
    return 0;
}
static int tracePopulate(void *uvma,bool locked) {
    unsigned seq=__atomic_add_fetch(&populateCount,1U,__ATOMIC_RELAXED);int pid=proc_selfpid();
    SYSLOG("XeUserptrFix","HMM_ENTER seq=%u pid=%d locked=%d",seq,pid,locked);
    IOLockLock(mappingLock);int result=populateLocked(uvma,seq,pid);IOLockUnlock(mappingLock);
    SYSLOG("XeUserptrFix","HMM_EXIT seq=%u pid=%d result=%d",seq,pid,result);return result;
}
static void replaceUnmap(void *uvma) {
    IOLockLock(mappingLock);auto *slot=lookup(uvma);
    if(slot) {
        unmapUserptr<MappingOps>(slot->memory);
        store64(uvma,0x130,0x7fffffffffffffffULL);
        SYSLOG("XeUserptrFix","USERPTR_UNMAPPED pages_retained=%u active=%u",slot->memory.count,registry.count);
    } else if(acquire64(uvma,0x128))panic("XeUserptrFix: unowned published SG at unmap");
    IOLockUnlock(mappingLock);
}
static void replaceFree(void *uvma) {
    IOLockLock(mappingLock);auto *slot=lookup(uvma);
    if(slot) {
        unsigned pages=slot->memory.count;detachUserptr<MappingOps>(*slot);registry.erase(slot);
        SYSLOG("XeUserptrFix","USERPTR_FREED released=%u active=%u",pages,registry.count);
    } else if(acquire64(uvma,0x128))panic("XeUserptrFix: unowned published SG at free");
    IOLockUnlock(mappingLock);
}
static int traceBind(void *device,void *data,void *file) {
    unsigned seq=__atomic_add_fetch(&bindCount,1U,__ATOMIC_RELAXED);
    int pid=proc_selfpid();
    if(seq<=256)SYSLOG("XeUserptrFix", "VM_BIND_ENTER seq=%u pid=%d",seq,pid);
    int result=reinterpret_cast<int (*)(void *,void *,void *)>(originalBind)(device,data,file);
    if(seq<=256 || result)SYSLOG("XeUserptrFix", "VM_BIND_EXIT seq=%u pid=%d result=%d",seq,pid,result);
    return result;
}
void startXeUserptrFixTrace() {
    mappingLock=IOLockAlloc();if(!mappingLock){SYSLOG("XeUserptrFix","REFUSED: mapping lock allocation failed");return;}
    static const char *paths[]={"/Library/Extensions/XeGfx.kext/Contents/MacOS/XeGfx"};
    static KernelPatcher::KextInfo info {"org.watchthelight.XeGfx",paths,1,{true},{},KernelPatcher::KextInfo::Unloaded};
    auto error=lilu.onKextLoad(&info,1,
        [](void *,KernelPatcher &p,size_t id,mach_vm_address_t start,size_t size) {
            if(id!=info.loadIndex)return;
            if(!xeSRCUSupportedHeader(reinterpret_cast<const unsigned char *>(start),size)) {
                SYSLOG("XeUserptrFix","REFUSED: exact core UUID/header mismatch");return;
            }
            const char *names[]={"_xe_hmm_userptr_populate_range","_xe_vm_bind_ioctl"};
            const size_t offsets[]={0xd90b0,0x120650};
            const unsigned char populateSig[]={0x55,0x48,0x89,0xe5,0xb8,0xd3,0xff,0xff,0xff,0x5d,0xc3,0x0f,0x1f,0x44,0x00,0x00};
            const unsigned char bindSig[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0x18,0x01,0x00,0x00};
            mach_vm_address_t addr[2]{};
            for(unsigned i=0;i<2;i++) {
                addr[i]=p.solveSymbol(id,names[i]);p.clearError();
                size_t needed=i?sizeof(bindSig):sizeof(populateSig);
                if(offsets[i]>size || needed>size-offsets[i] || addr[i]!=start+offsets[i]) {
                    SYSLOG("XeUserptrFix","REFUSED: exact symbol/VM mismatch index=%u",i);return;
                }
            }
            if(!equalBytes(reinterpret_cast<void *>(addr[0]),populateSig,sizeof(populateSig)) ||
               !equalBytes(reinterpret_cast<void *>(addr[1]),bindSig,sizeof(bindSig))) {
                SYSLOG("XeUserptrFix","REFUSED: exact function signatures differ");return;
            }
            lkpiCurrent=p.solveSymbol(id,"___lkpi_current");p.clearError();
            if(lkpiCurrent!=start+0x62ed0) {SYSLOG("XeUserptrFix","REFUSED: current-task helper mismatch");return;}
            for(const auto &guard:abiReadGuards) {
                if(guard.offset>size || guard.length>size-guard.offset ||
                    !equalBytes(reinterpret_cast<void *>(start+guard.offset),guard.bytes,guard.length)) {
                    SYSLOG("XeUserptrFix","REFUSED: exact ABI read-site instruction mismatch");return;
                }
            }
            mach_vm_address_t *helperSlots[]={&holdPages,&pagesToSG,&dmaMap,&dmaUnmap,&freeMemory,&unwirePage};
            for(unsigned i=0;i<6;i++) {
                *helperSlots[i]=p.solveSymbol(id,dmaHelpers[i].name);p.clearError();
                if(*helperSlots[i]!=start+dmaHelpers[i].offset) {SYSLOG("XeUserptrFix","REFUSED: DMA helper symbol mismatch index=%u",i);return;}
            }
            for(const auto &guard:dmaABIGuards) {
                if(guard.offset>size || guard.length>size-guard.offset || !equalBytes(reinterpret_cast<void *>(start+guard.offset),guard.bytes,guard.length)) {
                    SYSLOG("XeUserptrFix","REFUSED: exact SG/DMA ABI mismatch");return;
                }
            }
            const char *freeName="_xe_hmm_userptr_free_sg",*unmapName="_xe_hmm_userptr_unmap";
            const auto freeAddress=p.solveSymbol(id,freeName);p.clearError();
            const auto unmapAddress=p.solveSymbol(id,unmapName);p.clearError();
            if(freeAddress!=start+0xd90c0 || unmapAddress!=start+0xd90d0){SYSLOG("XeUserptrFix","REFUSED: lifecycle helper symbol mismatch");return;}
            // Install cleanup hooks first. No population is enabled if an earlier route fails.
            KernelPatcher::RouteRequest routes[]={
                {freeName,replaceFree,originalFree},
                {unmapName,replaceUnmap,originalUnmap},
                {names[1],traceBind,originalBind},
                {names[0],tracePopulate,originalPopulate}
            };
            bool ok=p.routeMultipleLong(id,routes,4,start,size);
            if(ok && originalPopulate && originalBind && originalFree && originalUnmap)
                SYSLOG("XeUserptrFix","USERPTR_MAPPING_INSTALLED version=0.6.0 original_bind_preserved=1 dynamic_storage=1 flat_sg=1 budgets=1");
            else SYSLOG("XeUserptrFix","REFUSED: routing error=%d",static_cast<int>(p.getError()));
            p.clearError();
        },nullptr);
    SYSLOG("XeUserptrFix","callback error=%d",static_cast<int>(error));
}
