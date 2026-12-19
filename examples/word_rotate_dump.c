#include "ppu.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
    if(argc!=2)return 1;
    size_t n=(size_t)strtoul(argv[1],NULL,10);
    PpuSession g={0};
    uint64_t address,byte;
    if(ppu_session_open(&g)!=PPU_OK)return 2;
    if(ppu_session_step(&g,12000,&address,NULL,NULL)!=PPU_OK)return 3;
    for(size_t i=0;i<n;i++)
        if(ppu_read(&g.cpu,address+i,1,&byte)!=PPU_OK || putchar((int)byte)==EOF)return 4;
    ppu_session_close(&g); return 0;
}
