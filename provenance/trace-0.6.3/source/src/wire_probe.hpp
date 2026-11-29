// SPDX-License-Identifier: BSD-2-Clause
#pragma once
struct WireProbeReport {
    int status;
    unsigned pages;
    unsigned prepareStatus;
    unsigned completeStatus;
    bool prepared;
    bool completed;
};
// Temporary wiring only. No page-table/SG publication and no buffer writes.
template<class Ops>
static WireProbeReport runWireProbe(unsigned long long address,unsigned long long length,bool writable) {
    WireProbeReport report{};
    if(!address || !length || ((address|length)&4095) || length>1024*1024 || address+length<address) {
        report.status=-1;return report;
    }
    auto descriptor=Ops::create(address,length,writable);
    if(!descriptor){report.status=-2;return report;}
    report.prepareStatus=Ops::prepare(descriptor);
    if(report.prepareStatus) { report.status=-3;Ops::release(descriptor);return report; }
    report.prepared=true;
    for(unsigned long long offset=0;offset<length;offset+=4096) {
        unsigned long long segment=0;
        auto physical=Ops::physical(descriptor,offset,segment);
        if(!physical || (physical&4095) || segment<4096){report.status=-4;break;}
        ++report.pages;
    }
    report.completeStatus=Ops::complete(descriptor);report.completed=report.completeStatus==0;
    if(report.completeStatus)report.status=-5;
    Ops::release(descriptor);
    return report;
}
