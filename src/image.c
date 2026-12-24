#include "spectrum.h"
#include <CommonCrypto/CommonDigest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
static uint32_t le32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static uint16_t be16(const uint8_t *p){return (uint16_t)((p[0]<<8)|p[1]);}
uint32_t sp_crc32(const uint8_t *p,size_t n){uint32_t c=0;while(n--){c^=(uint32_t)*p++<<24;for(unsigned i=0;i<8;i++)c=(c<<1)^((c&0x80000000u)?0x04c11db7u:0);}return c;}
uint16_t sp_crc16(const uint8_t *p,size_t n){uint16_t c=0;while(n--){c^=(uint16_t)*p++<<8;for(unsigned i=0;i<8;i++)c=(uint16_t)((c<<1)^((c&0x8000)?0x8005:0));}return c;}
void sp_sha256(const uint8_t *p,size_t n,char out[65]){uint8_t h[CC_SHA256_DIGEST_LENGTH];CC_SHA256(p,(CC_LONG)n,h);for(unsigned i=0;i<sizeof h;i++)snprintf(out+i*2,3,"%02x",h[i]);out[64]=0;}
static int bad(char *e,size_t z,const char *m){snprintf(e,z,"%s",m);return -1;}
/* Expanded bytes are discarded; never allocate according to an untrusted size. */
static int raw_stream(const uint8_t *p,size_t n,size_t *consumed,size_t *expanded){
    z_stream z={0};uint8_t out[32768];if(n>UINT32_MAX||inflateInit2(&z,-15)!=Z_OK)return -1;
    z.next_in=(Bytef *)p;z.avail_in=(uInt)n;int r=Z_OK;
    while(r==Z_OK){z.next_out=out;z.avail_out=sizeof out;r=inflate(&z,Z_NO_FLUSH);if(z.total_out>16u*1024u*1024u){r=Z_MEM_ERROR;break;}}
    *consumed=z.total_in;*expanded=z.total_out;inflateEnd(&z);return r==Z_STREAM_END?0:-1;
}
static int validate_vendor(const uint8_t *d,size_t n,sp_image *o,char *e,size_t z){
    const size_t table=0x32080,main=0x33880;const uint8_t magic[]={0x54,0x45,0x4c,9,0x58,0x33,0x69,0};
    if(n<=main+6||n>SP_LIMIT-SP_BASE)return bad(e,z,"Scaler image size invalid (maximum 4 MiB).");
    if(memcmp(d+0xff00,"MST9U4",6)||memcmp(d+table,magic,8))return bad(e,z,"Not a Spectrum MST9U4 update container.");
    uint32_t start=le32(d+0x10000),end=le32(d+0x1000c),footer=le32(d+0x10020);
    if(start!=0x30080||end<=main||end>=footer||footer!=n-4||le32(d+0x10064)!=SP_BASE)return bad(e,z,"Unexpected application, flash base or footer layout.");
    unsigned count=be16(d+table+12);if(!count||count>64||table+14+11*count>main)return bad(e,z,"Invalid component table count.");
    uint32_t offsets[64],sizes[64];uint16_t ids[64];size_t first=footer;
    for(unsigned i=0;i<count;i++){
        const uint8_t *p=d+table+14+11*i;ids[i]=be16(p);offsets[i]=be32(p+2);sizes[i]=be32(p+6);uint8_t flags=p[10];
        if(sizes[i]<2||offsets[i]<end||(uint64_t)offsets[i]+sizes[i]>footer||(flags!=0&&flags!=4))return bad(e,z,"Invalid component range or flags.");
        for(unsigned j=0;j<i;j++)if(ids[i]==ids[j]||((uint64_t)offsets[i]< (uint64_t)offsets[j]+sizes[j]&&(uint64_t)offsets[j]<(uint64_t)offsets[i]+sizes[i]))return bad(e,z,"Duplicate or overlapping components.");
        const uint8_t *c=d+offsets[i];size_t size=sizes[i];if(sp_crc16(c,size-2)!=be16(c+size-2))return bad(e,z,"Component CRC16 mismatch.");
        if(flags==4){size_t used,expanded;if(size<8||raw_stream(c,size,&used,&expanded)||used>size-8||le32(c+used)!=expanded||c[used+4]!=0xbe||c[used+5]!=0xef)return bad(e,z,"Invalid compressed component or trailer.");for(size_t j=used+6;j<size-2;j++)if(c[j])return bad(e,z,"Unknown compressed-component trailer bytes.");}
        if(offsets[i]<first)first=offsets[i];
    }
    if(sp_crc32(d+start,end-start)!=le32(d+0x10014)||sp_crc32(d,n-4)!=be32(d+n-4))return bad(e,z,"Application or whole-image CRC32 mismatch.");
    uint16_t staged=0;
    for(size_t i=0x10000;i<end-2;i++){
        uint8_t b=((i>=0x10014&&i<0x10018)||(i>=0x10060&&i<0x10068))?0:d[i];
        staged^=(uint16_t)b<<8;for(unsigned bit=0;bit<8;bit++)staged=(uint16_t)((staged<<1)^((staged&0x8000)?0x8005:0));
    }
    if(staged!=be16(d+end-2))return bad(e,z,"Staged main-build CRC16 mismatch.");
    size_t used,expanded;if(raw_stream(d+main,first-main,&used,&expanded)||main+used+6!=end||le32(d+main+used)!=expanded)return bad(e,z,"Main stream length or trailer invalid.");
    memset(o,0,sizeof *o);o->bytes=n;o->expanded_bytes=expanded;o->components=count;sp_sha256(d,n,o->sha256);
    struct {const char *hash,*name;} known[]={
      {"5f0a7bf92119fcc5965f09985d41645a062e86fabd993de86635a515b6e92162","ES07D02 V101"},
      {"e319da9490df8cec4ff94677385e57a560899a9ef335b6dc7e9b052bf3bcc9f0","ES07D02 Beta01"},
      {"0b5d8350af9997e35b8591b4d5585ae859988129b72b4e7b8d55a3ab68ea56a9","ES07DC9 V101"},
      {"d9be1e1c7aad81813faa7490a200fe6cfb83d0f371169f4ff94b829ea64c5ce3","Beta03"},
      {"136d982c65f8c7615c6f5dd4adc6f9bfa8226f1f877e6e6dcff3d7bb28591757","V108"},
      {"199bb51c3d31023ffb37542acc250af4bd66cc7059f9a221697ce9c6c5b27ab1","V106"},
      {"536d94f761d84fa7d8b616dbf5442b81a2d470f2cb7112cba213bc4fbd10add9","V105"}};
    for(unsigned i=0;i<sizeof known/sizeof known[0];i++)if(!strcmp(o->sha256,known[i].hash))o->stock=known[i].name;
    return 0;
}
static bool pinned(const uint8_t *d,size_t n,const char *expected){char h[65];sp_sha256(d,n,h);return !strcmp(h,expected);}
bool sp_stock_loader(const uint8_t *d,size_t n){return d&&n>=SP_BLOCK&&pinned(d,SP_BLOCK,SP_BETA03_LOADER_SHA256);}
/* A modified Beta03, as built by tools such as niklas389's es07fw.py. Only the
 * main program and the standby controller code may differ. The loader, header,
 * component table and component data stay byte-identical to stock, so the boot
 * decision and the factory fallback are unchanged and no other chip receives
 * unknown data. The loader does not check the staged CRC16 or the padding
 * after a shorter main stream, so unlike vendor files these may differ. */
static int validate_custom(const uint8_t *d,size_t n,sp_image *o,char *e,size_t z){
    const uint32_t start=0x30080,main=0x33880,end=0x124d11;
    if(n!=SP_BETA03_SIZE)return bad(e,z,"Custom firmware must keep the exact size of stock Beta03.");
    /* Every header field except the main CRC at 0x10014. */
    uint8_t header[0x7c];memcpy(header,d+0x10000,0x14);memcpy(header+0x14,d+0x10018,0x68);
    if(!pinned(header,sizeof header,SP_BETA03_HEADER_SHA256)||le32(d+0x311ca)!=end-start)return bad(e,z,"Custom firmware changes the Beta03 image header.");
    if(!pinned(d,SP_BLOCK,SP_BETA03_LOADER_SHA256))return bad(e,z,"Custom firmware changes the Beta03 boot loader.");
    if(!pinned(d+0x32080,124,SP_BETA03_TABLE_SHA256)||!pinned(d+end,n-4-end,SP_BETA03_COMPONENTS_SHA256))return bad(e,z,"Custom firmware changes components meant for other chips.");
    if(d[0x311c7]!=0xbe||d[0x311c8]!=0xad||d[0x311c9]!=0xde)return bad(e,z,"Custom firmware has no compressed main program.");
    if(sp_crc32(d+start,end-start)!=le32(d+0x10014)||sp_crc32(d,n))return bad(e,z,"Custom firmware CRC32 mismatch.");
    size_t used,expanded;
    if(raw_stream(d+main,end-6-main,&used,&expanded)||expanded!=0x250678||le32(d+end-6)!=expanded)return bad(e,z,"Custom firmware main program does not decompress to the Beta03 size.");
    for(size_t i=main+used;i<end-6;i++)if(d[i])return bad(e,z,"Custom firmware has data after its main program.");
    memset(o,0,sizeof *o);o->bytes=n;o->expanded_bytes=expanded;o->components=10;o->custom=true;sp_sha256(d,n,o->sha256);
    return 0;
}
int sp_validate_image(const uint8_t *d,size_t n,sp_image *o,char *e,size_t z){
    sp_image custom;char ignored[128]="";
    int vendor=validate_vendor(d,n,o,e,z);
    if(!vendor&&o->stock)return 0;
    if(!validate_custom(d,n,&custom,ignored,sizeof ignored)){*o=custom;e[0]=0;return 0;}
    /* A file of exactly this size is usually built on Beta03. Say what is
       wrong with it as a modified build too. */
    size_t used=vendor?strlen(e):0;
    if(vendor&&n==SP_BETA03_SIZE&&used<z)snprintf(e+used,z-used," As a modified Beta03: %s",ignored);
    return vendor;
}
/* A diagnostic observation only. An erased footer alone says nothing about
   the rest of FW2, and all-ones reads can also indicate a transport fault. */
bool sp_fw2_all_ff(const uint8_t *d,size_t n){
    if(!d||n!=SP_LIMIT-SP_BASE)return false;
    for(size_t i=0;i<n;i++)if(d[i]!=0xff)return false;
    return true;
}
/* ad-walker, ES07D03 issue #3. Check the reported whole-image pin only
   over the reported byte count, including the CRC trailer. Any difference
   in the actual factory format must fail closed, never expand the catalog. */
/* A blank slot, or a first update that stopped partway. Every byte must be
   able to become the target by clearing bits only, because this route never
   erases. Everything outside the target must still be blank. */
static bool fw2_accepts(const uint8_t *fw2,const uint8_t *target,size_t n){
    for(size_t i=0;i<SP_LIMIT-SP_BASE;i++){
        uint8_t want=i<n?target[i]:0xff;
        if((fw2[i]&want)!=want)return false;
    }
    return true;
}
int sp_validate_v107_pair(const uint8_t *snapshot,size_t bytes,const uint8_t *target,size_t n,char *e,size_t z){
    sp_image info;
    if(!snapshot||bytes!=SP_LIMIT||!target||n!=SP_BETA03_SIZE)
        return bad(e,z,"First update requires a complete 8 MiB snapshot and the original Beta03 image.");
    if(sp_validate_image(target,n,&info,e,z))return -1;
    if(!info.stock||strcmp(info.sha256,SP_BETA03_SHA256))
        return bad(e,z,"First update requires the exact stock Beta03 image.");
    if(!fw2_accepts(snapshot+SP_BASE,target,n))
        return bad(e,z,"FW2 contains data. First update cannot erase or repair a slot.");
    uint32_t start=le32(snapshot+0x10000),end=le32(snapshot+0x1000c);
    if(start!=0x30080||end<=start||end>=SP_V107_SIZE-4||
       le32(snapshot+0x10020)!=SP_V107_SIZE-4||
       sp_crc32(snapshot,SP_V107_SIZE)!=0||
       sp_crc32(snapshot+start,end-start)!=le32(snapshot+0x10014))
        return bad(e,z,"Factory V107 length, layout or CRC did not match.");
    char digest[65];sp_sha256(snapshot,SP_V107_SIZE,digest);
    if(strcmp(digest,SP_V107_SHA256))
        return bad(e,z,"Factory V107 SHA256 did not match the reported ES07D03 image.");
    if(memcmp(snapshot,target,SP_BLOCK))
        return bad(e,z,"The factory loader differs from the first 64 KiB of stock Beta03.");
    return 0;
}
int sp_validate_backup(const uint8_t *d,size_t n,sp_image *o,char *e,size_t z){
    if(n!=SP_LIMIT-SP_BASE)return bad(e,z,"Full FW2 backup must be exactly 4 MiB.");
    uint32_t footer=le32(d+0x10020);
    if(footer==UINT32_MAX&&sp_fw2_all_ff(d,n))return bad(e,z,"Invalid FW2 backup: contains only 0xFF. No restorable image.");
    if(footer>n-4||footer<0x33880)return bad(e,z,"Backup's embedded firmware footer is invalid.");
    if(sp_validate_image(d,(size_t)footer+4,o,e,z))return -1;
    /* Preserve the container length in bytes; SHA identifies the complete raw
       backup, including prior-package tails and opaque configuration data. */
    sp_sha256(d,n,o->sha256);return 0;
}
