/* Emits frames in firmware format, for an independent C -> Python check. */
#include "../firmware/src/wire.h"
#include <stdio.h>
#include <assert.h>
int main(void) {
    for (unsigned mtu=100; mtu<=247; mtu+=147) {
        for (unsigned kind=0;kind<2;kind++) {
            struct batch b={0};
            uint32_t crc=0xffffffff;
            for (unsigned i=0;i<capacity(mtu,kind);i++) {
                uint8_t ecg[]={0xc0,0,0,0x80,0,0,0x7f,0xff,0xff};
                uint8_t ppg[]={3,0xff,0xff,1,0x23,0x45};
                struct item p;
                make_item(&p,kind,70000+i,UINT64_C(5000000000)+i*2000,kind?ppg:ecg);
                append(&b,&p,42);
                crc=wire_crc(crc,p.bytes,width(kind));
            }
            assert(HEAD+b.n*width(kind)<=mtu-3);
            for (unsigned j=0;j<HEAD+b.n*width(kind);j++) printf("%02x",b.buf[j]);
            printf(" %u\n",~crc);
        }
    }
    return 0;
}
