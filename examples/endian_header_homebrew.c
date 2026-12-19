/* An original mixed-endian header commonly encountered in binary file I/O.
 * The PPC guest sees the initial struct as big-endian storage. No source
 * assets are read. Volatile values prevent folding away the byte swaps. */
struct Header {
    unsigned magic;
    unsigned short count, version;
    unsigned data;
};
#ifndef HB_HEADER_FROM_FILE
static volatile struct Header input = {0x48425731u,0x0300,0x0200,0x78563412u};
#endif

static volatile unsigned short mode=1,want_count=3,want_version=2;
static volatile unsigned want_payload=0x12345678u;

static unsigned long update(volatile struct Header *header){
    unsigned increment=mode;
    unsigned magic=header->magic;
    unsigned count=__builtin_bswap16(header->count);
    unsigned version=__builtin_bswap16(header->version);
    unsigned payload=__builtin_bswap32(header->data);
    if(magic!=0x48425731u || count!=want_count || version!=want_version || payload!=want_payload)return 11;
    header->count=__builtin_bswap16((unsigned short)(count+increment));
    header->data=__builtin_bswap32(payload+increment);
    if(header->magic!=0x48425731u || header->count!=0x0400 ||
       header->version!=0x0200 || header->data!=0x79563412u)return 12;
    return 42;
}

unsigned long guest_entry(void){
#ifdef HB_HEADER_FROM_FILE
    extern int sysFsOpen(const char *,int,int *,void *,unsigned long);
    extern int sysFsRead(int,void *,unsigned long,unsigned long *);
    extern int sysFsClose(int);
    struct Header h;
    int fd;unsigned long n=0;
    if(sysFsOpen("/app_home/header.bin",0,&fd,(void*)0,0))return 13;
    int rc=sysFsRead(fd,&h,sizeof h,&n);
    if(sysFsClose(fd) || rc || n!=sizeof h)return 14;
    return update(&h);
#else
    return update(&input);
#endif
}
