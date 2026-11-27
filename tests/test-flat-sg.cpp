#include <cassert>
#include <cstdint>
#include <cstdio>
#include "flat_sg.hpp"
struct Ops {
 static int fail,tables,arrays;
 static ProbeTable *allocateTable(){if(fail==1)return nullptr;tables++;return new ProbeTable{};}
 static ProbeSG *allocateEntries(unsigned n){if(fail==2)return nullptr;arrays++;return new ProbeSG[n];}
 static void releaseTable(ProbeTable *t){delete t;--tables;}
 static void releaseEntries(ProbeSG *p,unsigned){delete[] p;--arrays;}
};
int Ops::fail,Ops::tables,Ops::arrays;
int main(){
 for(unsigned n:{1U,64U,101U,102U,103U,5400U,16384U}) {
  void **pages=new void *[n];
  for(unsigned i=0;i<n;i++)pages[i]=reinterpret_cast<void *>(uintptr_t(0x10000)+i*4096);
  for(int fail=0;fail<=2;fail++) {
   Ops::fail=fail;auto *t=createFlatSG<Ops>(pages,n);
   if(fail)assert(!t);
   else {
    assert(t->count==n && t->originalCount==n);
    for(unsigned i=0;i<n;i++) {
     auto &e=t->entries[i];assert((e.pageLink&~3ULL)==reinterpret_cast<uintptr_t>(pages[i]));
     assert(!(e.pageLink&1) && bool(e.pageLink&2)==(i+1==n));
     assert(e.length==4096 && !e.offset && !e.dmaLength && !e.dmaAddress && !e.dmaMap);
    }
    destroyFlatSG<Ops>(t);
   }
   assert(!Ops::tables && !Ops::arrays);
  }
  Ops::fail=0;pages[n-1]=reinterpret_cast<void *>(0x10001);
  assert(!createFlatSG<Ops>(pages,n));assert(!Ops::tables && !Ops::arrays);delete[] pages;
 }
 Ops::fail=0;void *page=reinterpret_cast<void *>(0x10000);
 assert(!createFlatSG<Ops>(&page,0) && !createFlatSG<Ops>(&page,16385));
 destroyFlatSG<Ops>(nullptr);assert(!Ops::tables && !Ops::arrays);
 puts("PASS: flat SG 1/64/101/102/103/5400/16384 pages, exact termination, zero DMA state, allocation failures and invalid page unwind");
}
