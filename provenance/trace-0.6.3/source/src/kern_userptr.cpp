// SPDX-License-Identifier: BSD-2-Clause
#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>
#include "supported_profiles.hpp"
#include "abi_checks.hpp"
#include "userptr_mapping.hpp"
#include "admission_diagnostics.hpp"
#include "accounting_owner.hpp"
#include <kern/task.h>
#include <sys/sysctl.h>
#include <sys/errno.h>
#include "allocation_fault.hpp"
#include "flat_sg.hpp"
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <mach/vm_param.h>
extern "C" int proc_selfpid(void);
static mach_vm_address_t originalPopulate, originalBind, originalFree, originalUnmap, lkpiCurrent;
static IOLock *mappingLock;
static unsigned nativeOwnerReferences;
struct NativeOwnerOps {
    static void retain(void *owner){
        task_reference(static_cast<task_t>(owner));
        auto refs=__atomic_add_fetch(&nativeOwnerReferences,1U,__ATOMIC_ACQ_REL);
        SYSLOG("XeUserptr","NATIVE_OWNER_RETAIN refs=%u",refs);
    }
    static void release(void *owner){
        auto previous=__atomic_fetch_sub(&nativeOwnerReferences,1U,__ATOMIC_ACQ_REL);
        if(!previous)panic("XeUserptr: native task reference underflow");
        task_deallocate(static_cast<task_t>(owner));
        SYSLOG("XeUserptr","NATIVE_OWNER_RELEASE refs=%u",previous-1);
    }
};
using NativeOwnerLease=AccountingOwnerLease<NativeOwnerOps>;
inline void *operator new(size_t,void *memory) {return memory;}
static unsigned long long read64(const void *object,unsigned offset) {
    const auto *p=static_cast<const unsigned char *>(object)+offset;
    unsigned long long value=0;for(unsigned i=0;i<8;i++)value|=static_cast<unsigned long long>(p[i])<<(8*i);
    return value;
}
static mach_vm_address_t holdPages, pagesToSG, dmaMap, dmaUnmap, freeMemory, unwirePage;
static AllocationFault allocationFault;
static AllocationResources resources;
static unsigned faultReferences;
static void releaseFaultOwner(unsigned long long key) {
    if(!key)return;
    task_deallocate(reinterpret_cast<task_t>(key));
    auto refs=__atomic_sub_fetch(&faultReferences,1U,__ATOMIC_ACQ_REL);
    SYSLOG("XeUserptr","FAULT_OWNER_RELEASE refs=%u",refs);
}
static bool failAllocation(unsigned site) {
    if(!allocationFault.consume(reinterpret_cast<unsigned long long>(current_task()),site))return false;
    SYSLOG("XeUserptr","FAULT_CONSUMED pid=%d site=%u",proc_selfpid(),site);
    return true;
}
static void reportResources(const char *phase,int pid) {
    SYSLOG("XeUserptr","ALLOCATION_RESOURCES phase=%s pid=%d slots=%u vectors=%u tables=%u entries=%u pages=%u",
        phase,pid,resources.slots,resources.vectors,resources.tables,resources.entries,resources.pages);
}
static int faultHandler(sysctl_oid *oid,void *,int,sysctl_req *req) {
    IOLockLock(mappingLock);int value=static_cast<int>(allocationFault.site);IOLockUnlock(mappingLock);
    int error=sysctl_handle_int(oid,&value,0,req);
    if(error || !req->newptr)return error;
    if(value<0 || value>4)return EINVAL;
    task_t task=current_task();
    if(value && (!task || task==kernel_task))return EINVAL;
    // Reference operations and copyin/copyout stay outside the mapping lock.
    unsigned long long candidate=0;
    if(value) {
        task_reference(task);candidate=reinterpret_cast<unsigned long long>(task);
        auto refs=__atomic_add_fetch(&faultReferences,1U,__ATOMIC_ACQ_REL);
        SYSLOG("XeUserptr","FAULT_OWNER_RETAIN refs=%u",refs);
    }
    unsigned long long retired=0;
    IOLockLock(mappingLock);
    if(!value)retired=allocationFault.clear();
    else if(!allocationFault.arm(candidate,static_cast<unsigned>(value)))error=EBUSY;
    else candidate=0;
    if(!error) {
        SYSLOG("XeUserptr","FAULT_CONTROL pid=%d site=%d",proc_selfpid(),value);
        reportResources("control",proc_selfpid());
    }
    IOLockUnlock(mappingLock);
    releaseFaultOwner(retired);releaseFaultOwner(candidate);
    return error;
}
// Root writes only. Default zero. No boot argument or automatic arming.
static sysctl_oid faultOID=SYSCTL_STRUCT_INIT(_debug,OID_AUTO,lhl_userptr_allocfail,
    CTLTYPE_INT|CTLFLAG_RW|CTLFLAG_LOCKED,nullptr,0,faultHandler,"I","One-shot native-task allocation failure: 0 clear, 1 slot, 2 vector, 3 SG table, 4 SG entries");
struct KernelDMAOps {
    static void **allocatePages(unsigned count) {
        if(failAllocation(2))return nullptr;
        auto *memory=static_cast<void **>(IOMalloc(static_cast<size_t>(count)*sizeof(void *)));
        if(memory)resources.vectors++;
        if(memory)for(unsigned i=0;i<count;i++)memory[i]=nullptr;
        else SYSLOG("XeUserptr","USERPTR_ALLOC_FAILED pid=%d kind=page_vector bytes=%llu",proc_selfpid(),static_cast<unsigned long long>(count)*sizeof(void *));
        return memory;
    }
    static void freePages(void **pages,unsigned count) {IOFree(pages,static_cast<size_t>(count)*sizeof(void *));resources.vectors--;}
    static UserptrSlot *allocateSlot() {
        if(failAllocation(1))return nullptr;
        void *memory=IOMalloc(sizeof(UserptrSlot));
        if(memory)resources.slots++;
        if(!memory)SYSLOG("XeUserptr","USERPTR_ALLOC_FAILED pid=%d kind=slot bytes=%llu",proc_selfpid(),static_cast<unsigned long long>(sizeof(UserptrSlot)));
        return memory?new(memory) UserptrSlot{}:nullptr;
    }
    static void freeSlot(UserptrSlot *slot) {slot->~UserptrSlot();IOFree(slot,sizeof(UserptrSlot));resources.slots--;}

    static int hold(unsigned long long a,unsigned long long n,bool w,void **p,unsigned count) {
        SYSLOG("XeUserptr","SG_HOLD_ENTER pages=%u",count);
        int result=reinterpret_cast<int (*)(void *,unsigned long long,unsigned long long,int,void **,int)>(holdPages)(nullptr,a,n,w?3:1,p,count);
        if(result>0)resources.pages+=static_cast<unsigned>(result);
        return result;
    }
    static bool validPage(void *page) {auto pa=read64(page,0x20);return pa>=4096 && !(pa&4095);}
    static ProbeTable *allocateTable() {
        if(failAllocation(3))return nullptr;
        auto *t=static_cast<ProbeTable *>(IOMalloc(sizeof(ProbeTable)));if(t)resources.tables++;return t;
    }
    static ProbeSG *allocateEntries(unsigned n) {
        if(failAllocation(4))return nullptr;
        auto *s=static_cast<ProbeSG *>(IOMalloc(static_cast<size_t>(n)*sizeof(ProbeSG)));if(s)resources.entries++;return s;
    }
    static void releaseTable(ProbeTable *t) {IOFree(t,sizeof(ProbeTable));resources.tables--;}
    static void releaseEntries(ProbeSG *s,unsigned n) {IOFree(s,static_cast<size_t>(n)*sizeof(ProbeSG));resources.entries--;}
    static ProbeTable *table(void *,void **pages,unsigned count) {
        return createFlatSG<KernelDMAOps>(pages,count);
    }
    static int map(void *device,ProbeTable *t,bool w) {
        SYSLOG("XeUserptr","SG_DMA_MAP_ENTER entries=%u",t->count);
        return reinterpret_cast<int (*)(void *,ProbeSG *,int,int,unsigned long)>(dmaMap)(device,t->entries,t->count,w?0:1,0x30);
    }
    static void unmap(void *device,ProbeTable *t,bool w) {
        SYSLOG("XeUserptr","SG_DMA_UNMAP_ENTER entries=%u",t->count);
        reinterpret_cast<void (*)(void *,ProbeSG *,int,int,unsigned long)>(dmaUnmap)(device,t->entries,t->originalCount,w?0:1,0);
    }
    static void freeTable(ProbeTable *t) {destroyFlatSG<KernelDMAOps>(t);}
    static void unwire(void *page) {reinterpret_cast<void (*)(void *,unsigned char)>(unwirePage)(page,0xff);resources.pages--;}
    static void invariantFailure() {panic("XeUserptr: pinned helper ABI contract violated");}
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
static int populateLocked(void *uvma,unsigned seq,int pid,NativeOwnerLease &nativeOwner) {
    auto address=read64(uvma,0x28),length=read64(uvma,0x20),owner=read64(uvma,0xf0);
    auto sequence=acquire64(uvma,0x110);
    bool writable=!(read64(uvma,0x10)&4);
    bool rangeMatch=address==read64(uvma,0x100) && length==read64(uvma,0x108);
    auto *existing=lookup(uvma);
    if(existing) {
        if(!rangeMatch || existing->address!=address || existing->length!=length || existing->owner!=owner || existing->memory.writable!=writable ||
            acquire64(uvma,0x128)!=reinterpret_cast<unsigned long long>(existing->memory.table))return -5;
        int error=repopulateUserptr<MappingOps>(*existing,sequence);
        SYSLOG("XeUserptr","USERPTR_REUSE seq=%u pid=%d result=%d mapped=%d active=%u",seq,pid,error,existing->memory.mapped,registry.count);
        return error;
    }
    auto current=reinterpret_cast<void *(*)()>(lkpiCurrent)();
    bool ownerMatch=owner && current && owner==read64(current,8);
    if(!ownerMatch || !rangeMatch || !nativeOwner.key() || current_task()==kernel_task || acquire64(uvma,0x128) || !sequence || (sequence&1)) {
        SYSLOG("XeUserptr","USERPTR_REFUSED seq=%u owner_match=%d range_match=%d",seq,ownerMatch,rangeMatch);return -45;
    }
    auto vm=read64(uvma,0),drm=vm?read64(reinterpret_cast<void *>(vm),0x148):0;
    auto device=drm?read64(reinterpret_cast<void *>(drm),8):0;
    if(!device || !read64(reinterpret_cast<void *>(device),0x90))return -45;
    const auto admission=inspectAdmission(registry,owner,length,pid,nativeOwner.key());
    SYSLOG("XeUserptr","USERPTR_ADMISSION seq=%u pid=%d reason=%s request_bytes=%llu global_records=%u global_bytes=%llu",
        seq,pid,admission.reason,length,registry.count,registry.bytes);
    SYSLOG("XeUserptr","USERPTR_COMPAT_OWNER seq=%u pid=%d compat_records=%u compat_bytes=%llu cross_pid_records=%u unknown_pid_records=%u",
        seq,pid,admission.compatRecords,admission.compatBytes,admission.crossPidRecords,admission.unknownPidRecords);
    SYSLOG("XeUserptr","USERPTR_NATIVE_OWNER seq=%u pid=%d native_records=%u native_bytes=%llu native_cross_pid_records=%u",
        seq,pid,admission.nativeRecords,admission.nativeBytes,admission.nativeCrossPidRecords);
    UserptrSlot *slot=registry.allocate(nativeOwner.key(),length);
    if(!slot){
        SYSLOG("XeUserptr","USERPTR_ADMISSION_FAILED seq=%u pid=%d reason=%s",seq,pid,admission.policyEligible?"slot_allocation":admission.reason);
        return -12;
    }
    int error=createUserptr<MappingOps>(slot->memory,reinterpret_cast<void *>(drm),reinterpret_cast<void *>(device),address,length,writable);
    if(error){SYSLOG("XeUserptr","USERPTR_CREATE_FAILED seq=%u pid=%d result=%d after_slot=1",seq,pid,error);KernelDMAOps::freeSlot(slot);return error;}
    // Do not publish if an invalidation changed the actual sequence while wiring.
    if(acquire64(uvma,0x110)!=sequence){freeUserptr<MappingOps>(slot->memory);KernelDMAOps::freeSlot(slot);return -35;}
    slot->address=address;slot->length=length;slot->sequence=sequence;slot->owner=owner;slot->vma=uvma;slot->diagnosticCreatorPid=pid;
    MappingOps::publish(uvma,slot->memory.table,sequence);registry.insert(slot);
    nativeOwner.detach(); // Slot now owns the reference. Reuse never changes it.
    SYSLOG("XeUserptr","USERPTR_PUBLISHED seq=%u pid=%d pages=%u entries=%u bytes=%llu mapped=1 active=%u",seq,pid,slot->memory.count,slot->memory.table->count,length,registry.count);
    return 0;
}
static int tracePopulate(void *uvma,bool locked) {
    unsigned seq=__atomic_add_fetch(&populateCount,1U,__ATOMIC_RELAXED);int pid=proc_selfpid();
    SYSLOG("XeUserptr","HMM_ENTER seq=%u pid=%d locked=%d",seq,pid,locked);
    task_t task=current_task();
    NativeOwnerLease nativeOwner(task&&task!=kernel_task?static_cast<void *>(task):nullptr);
    IOLockLock(mappingLock);int result=populateLocked(uvma,seq,pid,nativeOwner);
    auto retiredFault=allocationFault.takeRetired();
    reportResources("populate",pid);
    IOLockUnlock(mappingLock);
    releaseFaultOwner(retiredFault);
    // An untransferred temporary reference is released by RAII after unlock.
    SYSLOG("XeUserptr","HMM_EXIT seq=%u pid=%d result=%d",seq,pid,result);return result;
}
static void replaceUnmap(void *uvma) {
    IOLockLock(mappingLock);auto *slot=lookup(uvma);
    if(slot) {
        unmapUserptr<MappingOps>(slot->memory);
        store64(uvma,0x130,0x7fffffffffffffffULL);
        SYSLOG("XeUserptr","USERPTR_UNMAPPED pages_retained=%u active=%u",slot->memory.count,registry.count);
    } else if(acquire64(uvma,0x128))panic("XeUserptr: unowned published SG at unmap");
    IOLockUnlock(mappingLock);
}
static void replaceFree(void *uvma) {
    void *retiredOwner=nullptr;
    IOLockLock(mappingLock);auto *slot=lookup(uvma);
    if(slot) {
        retiredOwner=reinterpret_cast<void *>(slot->accountingOwner);
        unsigned pages=slot->memory.count;detachUserptr<MappingOps>(*slot);registry.erase(slot);
        SYSLOG("XeUserptr","USERPTR_FREED released=%u active=%u",pages,registry.count);
        reportResources("free",proc_selfpid());
    } else if(acquire64(uvma,0x128))panic("XeUserptr: unowned published SG at free");
    IOLockUnlock(mappingLock);
    if(retiredOwner)NativeOwnerOps::release(retiredOwner);
}
static int traceBind(void *device,void *data,void *file) {
    unsigned seq=__atomic_add_fetch(&bindCount,1U,__ATOMIC_RELAXED);
    int pid=proc_selfpid();
    if(seq<=256)SYSLOG("XeUserptr", "VM_BIND_ENTER seq=%u pid=%d",seq,pid);
    int result=reinterpret_cast<int (*)(void *,void *,void *)>(originalBind)(device,data,file);
    if(seq<=256 || result)SYSLOG("XeUserptr", "VM_BIND_EXIT seq=%u pid=%d result=%d",seq,pid,result);
    return result;
}
void startXeUserptrTrace() {
    mappingLock=IOLockAlloc();if(!mappingLock){SYSLOG("XeUserptr","REFUSED: mapping lock allocation failed");return;}
    static const char *paths[]={"/Library/Extensions/XeGfx.kext/Contents/MacOS/XeGfx"};
    static KernelPatcher::KextInfo info {"org.watchthelight.XeGfx",paths,1,{true},{},KernelPatcher::KextInfo::Unloaded};
    auto error=lilu.onKextLoad(&info,1,
        [](void *,KernelPatcher &p,size_t id,mach_vm_address_t start,size_t size) {
            if(id!=info.loadIndex)return;
            if(!xeSRCUSupportedHeader(reinterpret_cast<const unsigned char *>(start),size)) {
                SYSLOG("XeUserptr","REFUSED: exact core UUID/header mismatch");return;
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
                    SYSLOG("XeUserptr","REFUSED: exact symbol/VM mismatch index=%u",i);return;
                }
            }
            if(!equalBytes(reinterpret_cast<void *>(addr[0]),populateSig,sizeof(populateSig)) ||
               !equalBytes(reinterpret_cast<void *>(addr[1]),bindSig,sizeof(bindSig))) {
                SYSLOG("XeUserptr","REFUSED: exact function signatures differ");return;
            }
            lkpiCurrent=p.solveSymbol(id,"___lkpi_current");p.clearError();
            if(lkpiCurrent!=start+0x62ed0) {SYSLOG("XeUserptr","REFUSED: current-task helper mismatch");return;}
            for(const auto &guard:abiReadGuards) {
                if(guard.offset>size || guard.length>size-guard.offset ||
                    !equalBytes(reinterpret_cast<void *>(start+guard.offset),guard.bytes,guard.length)) {
                    SYSLOG("XeUserptr","REFUSED: exact ABI read-site instruction mismatch");return;
                }
            }
            mach_vm_address_t *helperSlots[]={&holdPages,&pagesToSG,&dmaMap,&dmaUnmap,&freeMemory,&unwirePage};
            for(unsigned i=0;i<6;i++) {
                *helperSlots[i]=p.solveSymbol(id,dmaHelpers[i].name);p.clearError();
                if(*helperSlots[i]!=start+dmaHelpers[i].offset) {SYSLOG("XeUserptr","REFUSED: DMA helper symbol mismatch index=%u",i);return;}
            }
            for(const auto &guard:dmaABIGuards) {
                if(guard.offset>size || guard.length>size-guard.offset || !equalBytes(reinterpret_cast<void *>(start+guard.offset),guard.bytes,guard.length)) {
                    SYSLOG("XeUserptr","REFUSED: exact SG/DMA ABI mismatch");return;
                }
            }
            const char *freeName="_xe_hmm_userptr_free_sg",*unmapName="_xe_hmm_userptr_unmap";
            const auto freeAddress=p.solveSymbol(id,freeName);p.clearError();
            const auto unmapAddress=p.solveSymbol(id,unmapName);p.clearError();
            if(freeAddress!=start+0xd90c0 || unmapAddress!=start+0xd90d0){SYSLOG("XeUserptr","REFUSED: lifecycle helper symbol mismatch");return;}
            // Install cleanup hooks first. No population is enabled if an earlier route fails.
            KernelPatcher::RouteRequest routes[]={
                {freeName,replaceFree,originalFree},
                {unmapName,replaceUnmap,originalUnmap},
                {names[1],traceBind,originalBind},
                {names[0],tracePopulate,originalPopulate}
            };
            bool ok=p.routeMultipleLong(id,routes,4,start,size);
            if(ok && originalPopulate && originalBind && originalFree && originalUnmap) {
                sysctl_register_oid(&faultOID);
                SYSLOG("XeUserptr","USERPTR_MAPPING_INSTALLED version=0.6.3 original_bind_preserved=1 dynamic_storage=1 flat_sg=1 budgets=1 admission_diagnostics=1 native_accounting=1 task_refs=1 limits_unchanged=1 allocation_faults=1");
            } else SYSLOG("XeUserptr","REFUSED: routing error=%d",static_cast<int>(p.getError()));
            p.clearError();
        },nullptr);
    SYSLOG("XeUserptr","callback error=%d",static_cast<int>(error));
}
