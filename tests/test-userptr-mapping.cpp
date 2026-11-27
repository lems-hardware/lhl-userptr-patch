#include <cassert>
#include <string>
#include <cstdio>
#include "userptr_mapping.hpp"
struct Ops {
 static int mode,holds,tables,maps,published,vectors,nodes; static unsigned pages; static std::string calls;
 static void reset(int m){assert(!holds && !tables && !maps && !published && !vectors && !nodes);mode=m;calls.clear();}
 static void **allocatePages(unsigned n){if(mode==9)return nullptr;vectors++;return new void *[n]{};}
 static void freePages(void **p,unsigned n){assert(n>0);delete[] p;vectors--;assert(vectors>=0);}
 static UserptrSlot *allocateSlot(){if(mode==10)return nullptr;nodes++;return new UserptrSlot{};}
 static void freeSlot(UserptrSlot *p){delete p;nodes--;assert(nodes>=0);}
 static int hold(unsigned long long,unsigned long long,bool,void **p,unsigned n){calls+='H';pages=n;if(mode==1)return -1;if(mode==2)n/=2;holds+=n;for(unsigned i=0;i<n;i++)p[i]=(void *)(unsigned long)(i+1);return n;}
 static bool validPage(void *){return mode!=3;}
 static ProbeTable *table(void *,void **,unsigned n){calls+='T';if(mode==4)return nullptr;if(mode==5)return (ProbeTable *)~44ULL;auto *t=new ProbeTable{new ProbeSG[n]{},n,n};tables++;for(unsigned i=0;i<n;i++){t->entries[i].pageLink=i+1==n?2:0;t->entries[i].length=4096;}if(mode==6)t->entries[0].length=0;return t;}
 static int map(void *,ProbeTable *t,bool){calls+='M';if(mode==7)return 0;maps++;for(unsigned i=0;i<t->count;i++){t->entries[i].dmaAddress=0x1000+i*4096;t->entries[i].dmaLength=mode==8?0:4096;}return t->count;}
 static void unmap(void *,ProbeTable *,bool){calls+='U';maps--;assert(maps>=0);}
 static void freeTable(ProbeTable *t){calls+='F';delete[] t->entries;delete t;tables--;assert(tables>=0);}
 static void unwire(void *){calls+='R';holds--;assert(holds>=0);}
 static void invariantFailure(){assert(false);}
 static void publish(void *,ProbeTable *,unsigned long long){calls+='P';published=1;}
 static void clear(void *){calls+='C';published=0;}
};
int Ops::mode,Ops::holds,Ops::tables,Ops::maps,Ops::published,Ops::vectors,Ops::nodes;unsigned Ops::pages;std::string Ops::calls;
int main(){
 const int errors[]={0,-14,-14,-14,-12,-12,-5,-12,-5,-12};
 for(int i=0;i<=9;i++) {
  Ops::reset(i);UserptrMapping m;int e=createUserptr<Ops>(m,(void *)1,(void *)2,0x10000,16384,true);assert(e==errors[i]);
  if(!i){assert(Ops::holds==4 && Ops::tables==1 && Ops::maps==1 && m.mapped);assert(Ops::calls=="HTM");freeUserptr<Ops>(m);assert(Ops::calls=="HTMUFRRRR");}
  assert(!Ops::holds && !Ops::tables && !Ops::maps && !m.count && !m.table && !m.mapped && !m.pages && !m.capacity && !Ops::vectors);
  auto before=Ops::calls;freeUserptr<Ops>(m);assert(before==Ops::calls);
 }
 Ops::reset(0);UserptrSlot s;s.vma=(void *)3;s.length=16384;s.sequence=2;
 assert(!createUserptr<Ops>(s.memory,(void *)1,(void *)2,0x10000,s.length,false));
 assert(!repopulateUserptr<Ops>(s,2));assert(Ops::calls=="HTMP"); // mapped reuse must not hold or map twice
 unmapUserptr<Ops>(s.memory);assert(Ops::holds==4 && Ops::tables==1 && !Ops::maps);
 auto before=Ops::calls;unmapUserptr<Ops>(s.memory);assert(before==Ops::calls);
 assert(repopulateUserptr<Ops>(s,4)==-35 && before==Ops::calls); // changed sequence never republishes
 Ops::mode=7;assert(repopulateUserptr<Ops>(s,2)==-12 && Ops::holds==4 && !Ops::maps);
 Ops::mode=0;assert(!repopulateUserptr<Ops>(s,2) && Ops::holds==4 && Ops::maps==1);
 detachUserptr<Ops>(s);assert(!s.vma && !Ops::holds && !Ops::tables && !Ops::maps && !Ops::published);
 assert(Ops::calls.find("CUFRRRR")!=std::string::npos); // clear precedes unmap/free/release
 for(auto len:{0ULL,1ULL,4097ULL,ImportPolicy::maxImportBytes+4096}){Ops::reset(0);UserptrMapping m;assert(createUserptr<Ops>(m,(void *)1,(void *)2,0x10000,len,true)==-45 && Ops::calls.empty());}
 Ops::reset(0);UserptrMapping a,b;assert(!createUserptr<Ops>(a,(void *)1,(void *)2,0x10000,64*4096,true));assert(!createUserptr<Ops>(b,(void *)1,(void *)2,0x90000,16384,false));assert(Ops::holds==68 && Ops::tables==2 && Ops::maps==2);freeUserptr<Ops>(a);assert(Ops::holds==4 && Ops::tables==1 && Ops::maps==1);freeUserptr<Ops>(b);
 assert(!Ops::holds && !Ops::tables && !Ops::maps);
 // Dynamic registry nodes are allocated only as needed and unlinked exactly once.
 Ops::reset(0);UserptrRegistry<Ops> registry;
 UserptrSlot *owned[64]{};
 for(unsigned i=0;i<64;i++) {owned[i]=registry.allocate(1,4096);assert(owned[i]);owned[i]->vma=(void *)(unsigned long)(i+1);registry.insert(owned[i]);}
 assert(registry.count==64 && Ops::nodes==64 && !registry.allocate(1,4096));
 for(unsigned i=0;i<64;i++)assert(registry.find((void *)(unsigned long)(i+1))==owned[i]);
 // Exercise middle, head and tail unlinking without corrupting neighbours.
 for(unsigned i=0;i<64;i+=2)registry.erase(owned[i]);
 assert(registry.count==32 && Ops::nodes==32);
 for(unsigned i=1;i<64;i+=2)registry.erase(owned[i]);
 assert(!registry.head && !registry.count && !Ops::nodes && !registry.find((void *)1));
 Ops::reset(10);assert(!registry.allocate(1,4096) && !registry.head && !registry.count);
 Ops::reset(0);auto *failed=registry.allocate(1,4096);assert(failed && Ops::nodes==1);Ops::mode=9;
 assert(createUserptr<Ops>(failed->memory,(void *)1,(void *)2,0x10000,16384,true)==-12);
 Ops::freeSlot(failed);assert(!Ops::nodes && !Ops::vectors && !Ops::holds);
 // Exercise the mapping lifecycle at SG boundaries and actual panel size.
 for(unsigned n:{101U,102U,103U,5400U,16384U}) {
  Ops::reset(0);UserptrMapping large;
  assert(!createUserptr<Ops>(large,(void *)1,(void *)2,0x10000,static_cast<unsigned long long>(n)*4096,true));
  assert(large.count==n && Ops::holds==static_cast<int>(n) && Ops::maps==1);
  freeUserptr<Ops>(large);assert(!Ops::holds && !Ops::tables && !Ops::maps && !Ops::vectors);
 }
 // Distinct owners can exceed the old sixteen-record cap, but the global cap is enforced.
 Ops::reset(0);UserptrSlot *global[256]{};
 for(unsigned i=0;i<256;i++){global[i]=registry.allocate(i+1,4096);assert(global[i]);registry.insert(global[i]);}
 assert(!registry.allocate(1000,4096));
 for(unsigned i=0;i<256;i++)registry.erase(global[i]);
 assert(!registry.count && !registry.bytes && !Ops::nodes);
 // Byte budgets apply to retained records even after DMA unmap.
 Ops::reset(0);
 auto *big1=registry.allocate(1,64ULL*1024*1024);assert(big1);registry.insert(big1);
 auto *big2=registry.allocate(1,64ULL*1024*1024);assert(big2);registry.insert(big2);
 assert(!registry.allocate(1,4096));
 auto *big3=registry.allocate(2,64ULL*1024*1024);assert(big3);registry.insert(big3);
 auto *big4=registry.allocate(2,64ULL*1024*1024);assert(big4);registry.insert(big4);
 assert(!registry.allocate(3,4096));
 registry.erase(big2);auto *again=registry.allocate(1,4096);assert(again);registry.insert(again);
 registry.erase(again);registry.erase(big1);registry.erase(big3);registry.erase(big4);
 assert(!registry.bytes && !registry.count && !Ops::nodes);
 assert(!registry.allocate(0,4096) && !registry.allocate(1,0) && !registry.allocate(1,4097));
 puts("PASS: retained ownership, mapped reuse, unmap/remap, retry failure, sequence refusal, independent mappings, 64 MiB per-import bound, owner/global budgets and idempotent cleanup. No VMA publication on construction failure. Dynamic page-vector/node failure paths and registry unlinking passed.");
}
