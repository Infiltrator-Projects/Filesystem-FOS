/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <infiltratr/filesystem_module_v2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/random.h>
#include <sys/wait.h>
#include <time.h>
typedef struct {int fd;uint32_t sector;uint64_t bytes;unsigned writes,fail_flush;} Media;
static int rd(void *ctx,uint64_t at,void *p,uint32_t n)
{
    Media *m=ctx;
    if(at%m->sector || n%m->sector || n>m->sector || at>m->bytes || n>m->bytes-at)return -1;
    return pread(m->fd,p,n,(off_t)at)==(ssize_t)n?0:-1;
}
static void *getmem(void *c,size_t n){(void)c;return malloc(n);}
static void putmem(void *c,void *p){(void)c;free(p);}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FOS original image line %d: %s\\n",__LINE__,#x);return 1;}}while(0)
int main(int argc,char **argv)
{
    CHECK(argc==4);
    void *lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);CHECK(lib);
    IfsFsModuleApiEntryV2 get=NULL;
    *(void **)(&get)=dlsym(lib,IFS_FS_COMMON_EXPORT_V2);CHECK(get);
    const IfsFsCoreOpsV2 *core=(const void*)ifs_fs_group_v2(get(),IFS_FS_GROUP_CORE);CHECK(core);
    for(unsigned i=0;i<2;i++){
        Media m={.fd=open(argv[i+2],O_RDONLY),.sector=512};
        CHECK(m.fd>=0);m.bytes=(uint64_t)lseek(m.fd,0,SEEK_END);
        IfsFsHostRuntimeV2 h={.abi_version=2,.structure_bytes=sizeof(h),
            .capabilities=IFS_FS_HOST_READ_ONLY,.volume_bytes=m.bytes,.logical_sector_bytes=512,
            .physical_sector_bytes=512,.maximum_transfer_bytes=512,.context=&m,.read_at=rd,
            .allocate=getmem,.release=putmem};
        IfsFsVolumeInfoV2 info={.structure_bytes=sizeof(info)};void *v=NULL;
        uint32_t variant=0;CHECK(!core->probe(&h,&variant)&&variant==i+1);
        CHECK(!core->mount(&h,&v,&info));
        const char *path=i?"/toto/benoit.image":"/400_PC.EFS";
        char name[32];IfsFsEntryV2 e={.structure_bytes=sizeof(e),.name=name,.name_capacity=32};
        uint8_t got[30000],expected[30000];unsigned n=i?12100:28718;
        CHECK(!core->stat(v,path,&e)&&e.size_bytes==n);
        CHECK(pread(m.fd,expected,n,(i?32+444:16+68)*256)==(ssize_t)n);
        CHECK(!core->read(v,path,0,got,n)&&!memcmp(got,expected,n));
        CHECK(!core->stat(v,i?"/toto/film.code":"/sma_print.info",&e)&&e.size_bytes==0);
        CHECK(!core->unmount(v));close(m.fd);
    }
    dlclose(lib);puts("Original Smaky 400 floppy and HF24 hard disk byte comparisons PASS");return 0;
}
