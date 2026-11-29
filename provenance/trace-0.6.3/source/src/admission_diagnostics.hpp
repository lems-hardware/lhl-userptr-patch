// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include "userptr_mapping.hpp"
// Compatibility grouping is observed separately from native quota grouping.
struct AdmissionDiagnostics {
    unsigned compatRecords=0,crossPidRecords=0,unknownPidRecords=0,nativeRecords=0,nativeCrossPidRecords=0;
    unsigned long long compatBytes=0,nativeBytes=0;
    const char *reason="none";
    bool policyEligible=true;
    void refuse(const char *value){reason=value;policyEligible=false;}
};
template<class Ops> AdmissionDiagnostics inspectAdmission(const UserptrRegistry<Ops> &r,
    unsigned long long owner,unsigned long long length,int pid,unsigned long long accountingOwner) {
    AdmissionDiagnostics d;
    for(auto *s=r.head;s;s=s->next)if(s->owner==owner){
        d.compatRecords++;d.compatBytes+=s->length;
        if(s->diagnosticCreatorPid<=0)d.unknownPidRecords++;
        else if(s->diagnosticCreatorPid!=pid)d.crossPidRecords++;
    }
    for(auto *s=r.head;s;s=s->next)if(s->accountingOwner==accountingOwner){
        d.nativeRecords++;d.nativeBytes+=s->length;
        if(s->diagnosticCreatorPid>0&&s->diagnosticCreatorPid!=pid)d.nativeCrossPidRecords++;
    }
    if(!owner||!accountingOwner)d.refuse("invalid_owner");
    else if(!length || (length&4095))d.refuse("invalid_range");
    else if(length>ImportPolicy::maxImportBytes)d.refuse("import_bytes");
    else if(r.count>=ImportPolicy::maxGlobalRecords)d.refuse("global_records");
    else if(r.bytes>ImportPolicy::maxGlobalBytes || length>ImportPolicy::maxGlobalBytes-r.bytes)d.refuse("global_bytes");
    else if(d.nativeRecords>=ImportPolicy::maxOwnerRecords)d.refuse("owner_records");
    else if(d.nativeBytes>ImportPolicy::maxOwnerBytes || length>ImportPolicy::maxOwnerBytes-d.nativeBytes)d.refuse("owner_bytes");
    return d;
}
