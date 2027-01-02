/* SPDX-License-Identifier: GPL-3.0-or-later
 * Native Smaky FOS reader. On-disk field definitions and FOSBOOT detection
 * derived from the retained Fosfat libfosfat/fosfat.c format reference:
 * Copyright (C) 2006-2010,2023,2025-2026 Mathieu Schroeter.
 * Thanks to Pierre Arnaud and Epsitec SA for the format documentation.
 * The new engine performs bounded Common V2 I/O only; it does not call
 * libfosfat, a host filesystem, an external tool or a private ABI.
 */
#include <infiltratr/filesystem_module_v2.h>
#include "filesystem_partition_provider_v2.h"
#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>
enum {B=256,MAX_NAME=16,SLOTS=8,MAX_BLOCKS=64*1024*1024,MAX_CHAIN=4096,MAX_ENTRIES=262144};
typedef struct {IfsFsHostRuntimeV2 host;uint32_t boot,blocks,variant,chk,indexed;char label[17];uintptr_t token;
    void *state,*plan;unsigned dirty,buffered,file_id;uint8_t *cache;} Volume;
typedef struct {uint32_t id,type,bytes,flags,blocks;char rawname[17];} Node;
typedef struct {Node node;uint32_t length;char name[MAX_NAME+1];} Entry;
static Volume slots[SLOTS];static uintptr_t generation;
static atomic_flag gate=ATOMIC_FLAG_INIT;
static int enter(void){return !atomic_flag_test_and_set_explicit(&gate,memory_order_acquire);}
static int leave(int r){atomic_flag_clear_explicit(&gate,memory_order_release);return r;}
static void copy(void*d,const void*s,size_t n){uint8_t*a=d;const uint8_t*b=s;while(n--)*a++=*b++;}
static void zero(void*d,size_t n){uint8_t*a=d;while(n--)*a++=0;}
static int same(const void*a,const void*b,size_t n){const uint8_t*p=a,*q=b;while(n--)if(*p++!=*q++)return 0;return 1;}
static uint32_t be16(const uint8_t*p){return (uint32_t)p[0]<<8|p[1];}
static uint32_t be32(const uint8_t*p){return be16(p)<<16|be16(p+2);}
static unsigned lower(unsigned c){return c>='A'&&c<='Z'?c+32:c;}
static int eq(const char*a,const char*b,uint32_t n){while(n--)if(lower((uint8_t)*a++)!=lower((uint8_t)*b++))return 0;return 1;}
static int rd(const Volume*v,uint32_t b,uint8_t*p)
{
    if(b>=v->blocks)return IFS_FS_CORRUPT;
    if(v->host.cancelled&&v->host.cancelled(v->host.context))return IFS_FS_BUSY;
    return ifs_fs_host_read_bytes_v2(&v->host,(uint64_t)(v->boot+b)*B,p,B);
}
static void dispose(Volume*v){zero(v,sizeof(*v));}
static int name(const uint8_t*p,char*out,uint32_t*n)
{
    *n=0;
    while(*n<MAX_NAME&&p[*n]){
        unsigned c=p[*n];
        if(c<32||c>=127||c=='/'||c==92)return IFS_FS_UNSUPPORTED;
        out[*n]=(char)c;++*n;
    }
    out[*n]=0;return *n?IFS_FS_OK:IFS_FS_CORRUPT;
}
static int mark(uint8_t*seen,uint32_t b)
{
    unsigned bit=1u<<(b%8);
    if(seen[b/8]&bit)return 0;
    seen[b/8]|=(uint8_t)bit;return 1;
}
typedef int (*Extent)(const Volume*,uint32_t,uint32_t,uint32_t,void*);
/* Each description owns up to 42 contiguous runs. Validate the entire
 * chain, previous/next links, physical bounds, repeated data or metadata
 * blocks, and logical offsets before a read can report success. */
static int walk(const Volume*v,const Node*n,Extent cb,void*ctx,uint32_t*blocks,uint64_t*bytes)
{
    size_t cap=(v->blocks+7u)/8u;
    uint8_t*seen=v->host.allocate(v->host.context,cap);
    if(!seen)return IFS_FS_NO_MEMORY;
    zero(seen,cap);
    uint32_t id=n->id,prev=0,count=0,total=0;
    uint64_t length=0;int rc=IFS_FS_OK;
    while(id){
        if(id>=v->blocks||id<1||!mark(seen,id)){rc=IFS_FS_CORRUPT;break;}
        if(++count>MAX_CHAIN){rc=IFS_FS_UNSUPPORTED;break;}
        uint8_t p[B];rc=rd(v,id,p);if(rc)break;
        uint32_t next=be32(p),nr=be16(p+8),last=be16(p+240);
        if(be32(p+246)!=v->chk||be32(p+4)!=prev||nr>42||
           be32(p+250)!=total||last>B||(!nr&&(next||n->bytes))||
           (nr&&n->type==IFS_FS_ENTRY_FILE&&(!last||(next&&last!=B)))){
            rc=IFS_FS_CORRUPT;break;
        }
        if(count==1&&n->id!=1){
            char desc[17];uint32_t size;
            rc=name(p+178,desc,&size);if(rc)break;
            uint32_t actual=0;while(n->rawname[actual])++actual;
            if(actual!=size||!eq(desc,n->rawname,size)){rc=IFS_FS_CORRUPT;break;}
        }
        for(uint32_t i=0;i<nr;++i){
            uint32_t start=be32(p+10+4*i),run=p[194+i];
            if(start<2||start>=v->blocks||!run||run>v->blocks-start||
               run>UINT32_MAX-total){rc=IFS_FS_CORRUPT;break;}
            for(uint32_t j=0;j<run;++j)if(!mark(seen,start+j)){rc=IFS_FS_CORRUPT;break;}
            if(rc)break;
            uint32_t size=run*B;
            if(n->type==IFS_FS_ENTRY_FILE&&i+1==nr)size-=B-last;
            if(cb){rc=cb(v,start,run,size,ctx);if(rc)break;}
            total+=run;length+=size;
        }
        if(rc)break;
        prev=id;id=next;
    }
    v->host.release(v->host.context,seen);
    if(rc)return rc;
    if(n->type==IFS_FS_ENTRY_FILE&&(length!=n->bytes||total!=n->blocks))return IFS_FS_CORRUPT;
    *blocks=total;*bytes=length;return IFS_FS_OK;
}
typedef struct {const Node*dir;const char*name;uint32_t length,index,count,found,prev,next,indexed;Entry entry;} Search;
static int bl(const Volume*v,uint32_t start,uint32_t run,uint32_t size,void*ctx)
{
    (void)size;Search*s=ctx;
    for(uint32_t i=0;i<run;++i){
        uint32_t id=start+i;uint8_t p[B];int rc=rd(v,id,p);if(rc)return rc;
        if(be32(p+244)!=v->chk)return IFS_FS_CORRUPT;
        /* Indexed catalogues use group positions and -1 as the
         * no-predecessor sentinel. They are not physical lists. */
        if(s->indexed){
            uint32_t next=be32(p+240),prev=be32(p+248);
            if(next>=v->blocks||(prev!=UINT32_MAX&&prev>=v->blocks))return IFS_FS_CORRUPT;
        }else if(be32(p+248)!=s->prev||(s->prev&&s->next!=id))return IFS_FS_CORRUPT;
        s->prev=id;s->next=be32(p+240);
        for(unsigned j=0;j<4;++j){
            const uint8_t*e=p+60*j;uint32_t flags=be32(e+18);
            if(!e[0]||!(flags&3)||(e[16]&0xf8))continue;
            Entry x={0};rc=name(e,x.node.rawname,&x.length);if(rc)return rc;
            copy(x.name,x.node.rawname,x.length+1);
            if(!v->state)for(uint32_t k=0;k<x.length;++k)x.name[k]=(char)lower((uint8_t)x.name[k]);
            x.node.id=be32(e+50);x.node.bytes=be32(e+54);x.node.blocks=be32(e+22);x.node.flags=flags;
            x.node.type=flags&0x1000?IFS_FS_ENTRY_DIRECTORY:flags&0x1000000?IFS_FS_ENTRY_LINK:IFS_FS_ENTRY_FILE;
            if((!x.node.id&&(x.node.bytes||x.node.blocks||x.node.type!=IFS_FS_ENTRY_FILE))||x.node.id>=v->blocks||x.node.id==s->dir->id)return IFS_FS_CORRUPT;
            if(x.node.type==IFS_FS_ENTRY_DIRECTORY&&x.length>4&&eq(x.name+x.length-4,".dir",4)){
                x.length-=4;x.name[x.length]=0;
            }
            if((x.length==1&&x.name[0]=='.')||(x.length==2&&same(x.name,"..",2)))return IFS_FS_CORRUPT;
            if(s->name?(x.length==s->length&&eq(x.name,s->name,x.length)):s->index==s->count){
                if(s->found++)return IFS_FS_CORRUPT;
                s->entry=x;
            }
            if(++s->count>MAX_ENTRIES)return IFS_FS_UNSUPPORTED;
        }
    }
    return IFS_FS_OK;
}
static int child(const Volume*v,const Node*dir,const char*name_,uint32_t len,uint32_t index,Entry*out)
{
    if(dir->type!=IFS_FS_ENTRY_DIRECTORY)return IFS_FS_NOT_FOUND;
    if(dir->flags&0x20000)return IFS_FS_UNSUPPORTED;
    Search s={.dir=dir,.name=name_,.length=len,.index=index};
    uint8_t d[B];int rc=rd(v,dir->id,d);if(rc)return rc;
    s.indexed=be16(d+242);
    uint32_t blocks;uint64_t bytes;rc=walk(v,dir,bl,&s,&blocks,&bytes);
    if(rc)return rc;
    if(!s.indexed&&s.next)return IFS_FS_CORRUPT;
    if(!s.found)return name_?IFS_FS_NOT_FOUND:IFS_FS_END;
    /* The native link record embeds a platform-specific device prefix.
     * Expose its type but do not manufacture a portable link target. */
    *out=s.entry;return IFS_FS_OK;
}
typedef struct {uint64_t logical,at,end,covered;uint8_t*out;} Read;
static int data(const Volume*v,uint32_t start,uint32_t run,uint32_t size,void*ctx)
{
    (void)run;Read*r=ctx;
    uint64_t begin=r->logical,end=begin+size;
    uint64_t lo=begin>r->at?begin:r->at,hi=end<r->end?end:r->end;
    if(lo<hi){
        if(lo!=r->covered)return IFS_FS_CORRUPT;
        int rc=ifs_fs_host_read_bytes_v2(&v->host,(uint64_t)(v->boot+start)*B+lo-begin,
               r->out+(size_t)(lo-r->at),(uint32_t)(hi-lo));if(rc)return rc;
        r->covered=hi;
    }
    r->logical=end;return IFS_FS_OK;
}
static int file_read(const Volume*v,const Node*n,uint64_t at,void*out,uint32_t len)
{
    if((!out&&len)||at>n->bytes||len>n->bytes-at)return IFS_FS_INVALID;
    if(n->type!=IFS_FS_ENTRY_FILE||(n->flags&0x20000))return IFS_FS_UNSUPPORTED;
    Read r={.at=at,.end=at+len,.covered=at,.out=out};
    uint32_t blocks;uint64_t bytes;int rc=walk(v,n,data,&r,&blocks,&bytes);
    return rc?rc:r.covered==r.end?IFS_FS_OK:IFS_FS_CORRUPT;
}
static int root(const Volume*v,Node*n)
{
    (void)v;*n=(Node){.id=1,.type=IFS_FS_ENTRY_DIRECTORY};return IFS_FS_OK;
}
static unsigned sum_name(const char *s,unsigned n)
{
    unsigned sum=0;
    for(unsigned i=0;i<n;i++)sum+=s[i]>='a'&&s[i]<='z'?(unsigned)(s[i]-32):(uint8_t)s[i];
    return sum;
}
static int candidate(const Volume*host,uint32_t boot,Volume*out)
{
    Volume v=*host;v.boot=boot;v.variant=boot==16?1:2;
    uint64_t total=v.host.volume_bytes/B;
    if(total<=boot+2)return IFS_FS_NOT_FOUND;
    if(total-boot>MAX_BLOCKS)return IFS_FS_UNSUPPORTED;
    v.blocks=(uint32_t)(total-boot);
    uint8_t p[B],q[B],z[B];int rc=rd(&v,1,p);if(rc)return rc;
    /* FOS has no universal magic. Require the SYS_LIST description
     * name, its fixed first list block, and matching nonzero check ID. */
    v.indexed=be16(p+242);
    if(be32(p+10)!=2||!be16(p+8)||be16(p+8)>42||
       (v.indexed?(!p[194]||!be16(p+244)||v.indexed>be16(p+244)):
       (!eq((const char*)p+178,"sys_list",8)||p[186])))
        return IFS_FS_NOT_FOUND;
    v.chk=be32(p+246);if(!v.chk)return IFS_FS_CORRUPT;
    rc=rd(&v,2,q);if(rc)return rc;
    rc=rd(&v,0,z);if(rc)return rc;
    if(be32(q+244)!=v.chk||(!v.indexed&&be32(z+60)!=v.chk)||z[236])return IFS_FS_CORRUPT;
    if(v.indexed){
        /* The descriptor can have a blank name and block zero can
         * contain just a device name. Prove the SYS_LIST self-link. */
        unsigned b=2+sum_name("SYS_LIST",8)%v.indexed;
        if(b>=2u+p[194])return IFS_FS_UNSUPPORTED;
        rc=rd(&v,b,q);if(rc)return rc;
        unsigned found=0;
        for(unsigned i=0;i<4;i++){
            const uint8_t *e=q+60*i;
            if(eq((const char*)e,"SYS_LIST",8)&&!e[8]&&e[16]==0x81&&
               (be32(e+18)&0x1000)&&be32(e+50)==1)found++;
        }
        if(found!=1||be32(q+244)!=v.chk)return IFS_FS_CORRUPT;
    }
    if(z[44]!=255&&(!v.indexed||z[44]!=':')){
        for(unsigned i=0;i<16&&z[44+i];++i){
            if(z[44+i]<32||z[44+i]>=127)return IFS_FS_UNSUPPORTED;
            v.label[i]=(char)z[44+i];
        }
    }
    Node n;root(&v,&n);Entry e;rc=child(&v,&n,NULL,0,UINT32_MAX,&e);
    if(rc!=IFS_FS_END)return rc?rc:IFS_FS_CORRUPT;
    *out=v;return IFS_FS_OK;
}
static int discover(const IfsFsHostRuntimeV2*h,Volume*out)
{
    if(!ifs_fs_host_v2_valid(h))return IFS_FS_INVALID;
    Volume host={0},a,b;
    size_t n=h->structure_bytes;if(n>sizeof host.host)n=sizeof host.host;
    copy(&host.host,h,n);host.host.structure_bytes=(uint32_t)n;
    int x=candidate(&host,16,&a),y=candidate(&host,32,&b);
    if(!x&&!y)return IFS_FS_CORRUPT;
    if(x==IFS_FS_IO_ERROR||y==IFS_FS_IO_ERROR)return IFS_FS_IO_ERROR;
    if(x==IFS_FS_NO_MEMORY||y==IFS_FS_NO_MEMORY)return IFS_FS_NO_MEMORY;
    if(x==IFS_FS_BUSY||y==IFS_FS_BUSY)return IFS_FS_BUSY;
    if(!x){*out=a;return IFS_FS_OK;}if(!y){*out=b;return IFS_FS_OK;}
    return x!=IFS_FS_NOT_FOUND?x:y;
}
static Volume *mounted(void *p)
{if(p)for(unsigned i=0;i<SLOTS;++i)if(slots[i].token==(uintptr_t)p)return &slots[i];return NULL;}
static int drain(Volume *v);
#include "layout.h"
#include "commit.h"
#include "open.h"
#include "update.h"
#include "relocate.h"
static void info(const Volume *v,IfsFsVolumeInfoV2 *o)
{*o=(IfsFsVolumeInfoV2){.structure_bytes=sizeof(*o),.variant=v->variant,.max_name_bytes=MAX_NAME,
.block_bytes=v->state?2*B:B,.total_bytes=v->host.volume_bytes,.free_bytes=v->state?(uint64_t)((State*)v->state)->free*B:0};}
static int probe_impl(const IfsFsHostRuntimeV2 *h,uint32_t *variant)
{if(!variant)return IFS_FS_INVALID;Volume v={0};int rc=discover(h,&v);if(!rc)*variant=v.variant;dispose(&v);return rc;}
static int mount_impl(const IfsFsHostRuntimeV2 *h,void **out,IfsFsVolumeInfoV2 *o)
{
    if(!out||!o||o->structure_bytes<sizeof(*o))return IFS_FS_INVALID;
    *out=NULL;if(!ifs_fs_host_v2_valid(h))return IFS_FS_INVALID;
    int writer=!(h->capabilities&IFS_FS_HOST_READ_ONLY);
    for(unsigned j=0;j<SLOTS;j++)if(slots[j].token&&
       (writer||!(slots[j].host.capabilities&IFS_FS_HOST_READ_ONLY)))return IFS_FS_BUSY;
    unsigned i=0;while(i<SLOTS&&slots[i].token)++i;
    if(i==SLOTS||generation==UINTPTR_MAX)return IFS_FS_BUSY;
    int rc=discover(h,&slots[i]);if(rc)return rc;
    rc=prepare_mount(&slots[i]);if(rc){dispose(&slots[i]);return rc;}
    slots[i].token=++generation;*out=(void *)slots[i].token;info(&slots[i],o);return IFS_FS_OK;
}
static int unmount_impl(void *p)
{Volume *v=mounted(p);if(!v)return IFS_FS_INVALID;int rc=drain(v);close_data(v);dispose(v);return rc;}
static int resolve(const Volume *v,const char *path,Entry *out)
{
    if(!path||*path!='/')return IFS_FS_INVALID;
    Entry e={.length=1,.name="/"};int rc=root(v,&e.node);if(rc)return rc;
    ++path;
    for(unsigned depth=0;*path;++depth){
        if(depth>=256)return IFS_FS_INVALID;
        uint32_t n=0;while(n<=MAX_NAME&&path[n]&&path[n]!='/')++n;
        if(!n||n>MAX_NAME||(n==1&&path[0]=='.')||(n==2&&same(path,"..",2)))return IFS_FS_INVALID;
        Node dir=e.node;rc=child(v,&dir,path,n,0,&e);if(rc)return rc;
        path+=n;if(*path=='/'){++path;if(!*path)return IFS_FS_INVALID;}
    }
    *out=e;return IFS_FS_OK;
}
static int emit(const Entry *e,IfsFsEntryV2 *o)
{
    if(!o||o->structure_bytes<sizeof(*o)||!o->name)return IFS_FS_INVALID;
    if(o->name_capacity<=e->length)return IFS_FS_NO_SPACE;
    char *name=o->name;uint32_t cap=o->name_capacity;
    *o=(IfsFsEntryV2){.structure_bytes=sizeof(*o),.type=e->node.type,.size_bytes=e->node.bytes,
      .name=name,.name_capacity=cap,.name_bytes=e->length};
    copy(name,e->name,e->length+1);return IFS_FS_OK;
}
static int stat_impl(void *p,const char *path,IfsFsEntryV2 *o)
{Volume *v=mounted(p);if(!v)return IFS_FS_INVALID;int flush=drain(v);if(flush)return flush;Entry e;int rc=resolve(v,path,&e);return rc?rc:emit(&e,o);}
static int list_impl(void *p,const char *path,uint32_t i,IfsFsEntryV2 *o)
{Volume *v=mounted(p);if(!v)return IFS_FS_INVALID;int flush=drain(v);if(flush)return flush;Entry dir,e;int rc=resolve(v,path,&dir);if(!rc)rc=child(v,&dir.node,NULL,0,i,&e);return rc?rc:emit(&e,o);}
static int read_impl(void *p,const char *path,uint64_t at,void *out,uint32_t n)
{Volume *v=mounted(p);if(!v)return IFS_FS_INVALID;int flush=drain(v);if(flush)return flush;Entry e;int rc=resolve(v,path,&e);if(rc)return rc;if(v->state&&e.node.type==IFS_FS_ENTRY_FILE){
    unsigned len;int i=lookup(v->state,path,&len);if(i<0)return IFS_FS_NOT_FOUND;
    const File *f=((const State *)v->state)->file+i;
    if((!out&&n)||at>f->size||n>f->size-at)return IFS_FS_INVALID;
    return payload(v,f,(unsigned)at,out,n);
}return e.node.type==IFS_FS_ENTRY_FILE?file_read(v,&e.node,at,out,n):IFS_FS_UNSUPPORTED;}

static int label_impl(void*p,char*out,uint32_t cap,uint32_t*n)
{
    if(!n)return IFS_FS_INVALID;
    *n=0;Volume*v=mounted(p);if(!v||!out)return IFS_FS_INVALID;
    uint32_t len=0;while(v->label[len])++len;
    if(cap<=len)return IFS_FS_NO_SPACE;
    copy(out,v->label,len+1);*n=len;return IFS_FS_OK;
}
#define WRAP(name,args,call) static int name args{if(!enter())return IFS_FS_BUSY;return leave(call);}
WRAP(probe,(const IfsFsHostRuntimeV2*h,uint32_t*v),probe_impl(h,v))
WRAP(mount,(const IfsFsHostRuntimeV2*h,void**p,IfsFsVolumeInfoV2*o),mount_impl(h,p,o))
WRAP(unmount,(void*p),unmount_impl(p))
WRAP(stat_path,(void*p,const char*s,IfsFsEntryV2*o),stat_impl(p,s,o))
WRAP(list_path,(void*p,const char*s,uint32_t i,IfsFsEntryV2*o),list_impl(p,s,i,o))
WRAP(read_path,(void*p,const char*s,uint64_t a,void*b,uint32_t n),read_impl(p,s,a,b,n))
WRAP(label_path,(void*p,char*s,uint32_t c,uint32_t*n),label_impl(p,s,c,n))
WRAP(format_volume,(const IfsFsHostRuntimeV2*h,uint32_t f,const char*l,uint32_t flags),format_impl(h,f,l,flags))
static int query_impl(Volume *v,IfsFsVolumeInfoV2 *o)
{
    if(!o||o->structure_bytes<sizeof(*o))return IFS_FS_INVALID;
    int rc=drain(v);if(!rc)info(v,o);return rc;
}
SESSION_CALL(mounted_query,(void*h,IfsFsVolumeInfoV2*o),query_impl(v,o))
#include "filesystem_identity_v2.h"

/* Find the fixed SYS_LIST description on either Smaky boot layout without
 * walking its allocation chain. */
static int identify_format_v2(const IfsFsHostRuntimeV2 *h)
{
    static const uint64_t offsets[] = { 4352u, 8448u };
    uint8_t b[250];
    for (unsigned i = 0; i < sizeof offsets / sizeof offsets[0]; ++i) {
        int rc = ifs_id_read(h, offsets[i], b, sizeof b);
        if (rc == IFS_FS_NOT_FOUND) continue;
        if (rc) return rc;
        if (ifs_id_be32(b+10) == 2u && ifs_id_be16(b+8) && ifs_id_be16(b+8) <= 42u &&
            (ifs_id_be16(b+242) ? (b[194] && ifs_id_be16(b+242) <= ifs_id_be16(b+244)) :
             (ifs_id_bytes(b+178, "sys_list", 8) && !b[186]))) return IFS_FS_OK;
    }
    return IFS_FS_NOT_FOUND;
}

static const IfsFsIdentityCoreV2 core={
    {
        .header={2,sizeof(core),IFS_FS_GROUP_CORE,0,IFS_FS_CORE_ALL},
        .probe=probe,.mount=mount,.unmount=unmount,.stat=stat_path,.directory_entry=list_path,.read=read_path,
        .create=create_file,.write=write_file,.truncate=truncate_file,.remove=remove_file,.rename=rename_file
    },
    IFS_FS_IDENTITY_TAG_V2, identify_format_v2
};
static const IfsFsVolumeOpsV2 volume={
    .header={2,sizeof(volume),IFS_FS_GROUP_VOLUME,0,IFS_FS_VOLUME_LABEL_GET|IFS_FS_VOLUME_QUERY|
        IFS_FS_VOLUME_FORMAT|IFS_FS_VOLUME_CHECK|IFS_FS_VOLUME_REPAIR|IFS_FS_VOLUME_SYNC},
    .query=mounted_query,.label=label_path,.format=format_volume,.check=check_volume,.repair=recover_volume,.sync=sync_volume};
static const IfsFsGroupHeaderV2*group(uint32_t id,uint32_t lo,uint32_t hi)
{
    if(lo>2||hi<2)return NULL;
    if(id==IFS_FS_GROUP_CORE)return &core.base.header;
    if(id==IFS_FS_GROUP_VOLUME)return &volume.header;
    if(id==IFS_FS_GROUP_FORMAT_PROFILE)return &format_ops.header;
    if(id==IFS_FS_GROUP_DEFRAG)return &defrag_ops.header;
    return id==IFS_FS_GROUP_ALLOCATION?&allocation_ops.header:NULL;
}
static const IfsPartitionModuleV2 api = {
    {.abi_version=2,.structure_bytes=sizeof(IfsPartitionModuleV2),.format_id="fosfat",
    .runtime_profiles = IFS_FS_PROFILE_HOSTED | IFS_FS_PROFILE_FREESTANDING | IFS_FS_PROFILE_FIRMWARE,
.group_mask=IFS_FS_GROUP_BIT(IFS_FS_GROUP_CORE)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_VOLUME)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_FORMAT_PROFILE)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_DEFRAG)|IFS_FS_GROUP_BIT(IFS_FS_GROUP_ALLOCATION),.query_group=group},
    IFS_PARTITION_PROVIDER_V2
};
__attribute__((visibility("default")))const IfsFsModuleApiV2*infiltrator_filesystem_api_v2(void){return &api.base;}
