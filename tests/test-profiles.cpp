#include <cassert>
#include <cstring>
#include <vector>
#include "supported_profiles.hpp"
static void put(std::vector<unsigned char>& b,unsigned o,unsigned v){for(unsigned i=0;i<4;i++)b[o+i]=v>>(8*i);}
int main(){
 const unsigned char id[]={0x71,0x1c,0x3c,0xe5,0xc9,0xae,0x53,0x11,0xaf,0xfc,0x4e,0x6a,0xe2,0x47,0xf5,0x29};
 std::vector<std::vector<unsigned char>> all;all.emplace_back(id,id+16);
 for(const auto& id:all){
  std::vector<unsigned char>b(80);put(b,0,0xfeedfacf);put(b,4,0x01000007);put(b,12,11);put(b,16,1);put(b,20,24);put(b,32,0x1b);put(b,36,24);std::memcpy(b.data()+40,id.data(),16);
  assert(xeSRCUSupportedHeader(b.data(),56));
  for(unsigned n=0;n<56;n++)assert(!xeSRCUSupportedHeader(b.data(),n));
  auto c=b;c[40]^=1;assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,4,0x0100000c);assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,12,2);assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,20,0xffffffff);assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,16,0xffffffff);assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,36,0);assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,36,25);assert(!xeSRCUSupportedHeader(c.data(),56));
  c=b;put(c,20,48);put(c,16,2);std::memcpy(c.data()+56,c.data()+32,24);assert(!xeSRCUSupportedHeader(c.data(),80));
  c=b;put(c,20,32);assert(!xeSRCUSupportedHeader(c.data(),64));
 }
}
