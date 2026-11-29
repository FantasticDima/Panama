/* throwaway: dump EOCD + central directory of a zip */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd16(const uint8_t *p){return (uint16_t)(p[0]|(p[1]<<8));}
static uint32_t rd32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}

int main(int argc,char**argv){
    FILE*f=fopen(argv[1],"rb");
    if(!f){perror("open");return 1;}
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    uint8_t*buf=malloc(sz); fread(buf,1,sz,f); fclose(f);
    printf("size=%ld\n",sz);
    long eocd=-1;
    for(long i=sz-22;i>=0;i--){ if(rd32(buf+i)==0x06054b50u){eocd=i;break;} }
    printf("eocd=%ld\n",eocd);
    if(eocd<0)return 1;
    unsigned entries=rd16(buf+eocd+10);
    uint32_t cdsz=rd32(buf+eocd+12), cdoff=rd32(buf+eocd+16);
    printf("entries=%u cdsz=%u cdoff=%u\n",entries,cdsz,cdoff);
    size_t pos=cdoff;
    for(unsigned n=0;n<entries;n++){
        if(rd32(buf+pos)!=0x02014b50u){printf("  bad sig at %zu: %08x\n",pos,rd32(buf+pos));break;}
        unsigned nl=rd16(buf+pos+28);
        printf("  [%u] method=%u comp=%u uncomp=%u nl=%u name=%.*s\n",
            n, rd16(buf+pos+10), rd32(buf+pos+20), rd32(buf+pos+24), nl, (int)nl, buf+pos+46);
        pos+=46+nl+rd16(buf+pos+30)+rd16(buf+pos+32);
    }
    free(buf);
    return 0;
}
