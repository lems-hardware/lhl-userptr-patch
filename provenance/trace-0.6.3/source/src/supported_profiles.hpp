// SPDX-License-Identifier: BSD-2-Clause
#pragma once
static bool xeSRCUSupportedUUID(const unsigned char *u) {
    static const unsigned char profiles[][16] = {
        {0x71,0x1c,0x3c,0xe5,0xc9,0xae,0x53,0x11,0xaf,0xfc,0x4e,0x6a,0xe2,0x47,0xf5,0x29}
    };
    for (const auto &profile : profiles) {
        bool same=true;
        for(unsigned i=0;i<16;++i) if(u[i]!=profile[i]) same=false;
        if(same) return true;
    }
    return false;
}
// Portable bounds-checked Mach-O header parser, shared with the host tests.
static unsigned xeRead32(const unsigned char *p) {
    return unsigned(p[0]) | (unsigned(p[1])<<8) | (unsigned(p[2])<<16) | (unsigned(p[3])<<24);
}
static bool xeSRCUSupportedHeader(const unsigned char *b, unsigned long size) {
    if(size<32 || xeRead32(b)!=0xfeedfacf || xeRead32(b+4)!=0x01000007 || xeRead32(b+12)!=11) return false;
    unsigned count=xeRead32(b+16), cmds=xeRead32(b+20);
    if(cmds>size-32 || count>cmds/8) return false;
    unsigned long off=32, end=32+cmds;unsigned uuids=0;bool supported=false;
    for(unsigned i=0;i<count;++i) {
        if(end-off<8) return false;
        unsigned cmd=xeRead32(b+off), len=xeRead32(b+off+4);
        if(len<8 || len>end-off) return false;
        if(cmd==0x1b) {
            if(len!=24 || ++uuids!=1) return false;
            supported=xeSRCUSupportedUUID(b+off+8);
        }
        off+=len;
    }
    return off==end && uuids==1 && supported;
}
