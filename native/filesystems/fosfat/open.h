/* SPDX-License-Identifier: GPL-3.0-or-later */
static int occupied(void){for(unsigned i=0;i<SLOTS;i++)if(slots[i].token)return 1;return 0;}
static int format_impl(const IfsFsHostRuntimeV2 *h,uint32_t variant,const char *label,uint32_t flags)
{
    if(!ifs_fs_host_v2_valid(h))return IFS_FS_INVALID;
    if(h->capabilities&IFS_FS_HOST_READ_ONLY)return IFS_FS_ACCESS;
    if(occupied())return IFS_FS_BUSY;
    if(flags||variant!=2||h->volume_bytes<(16u<<20)||h->volume_bytes>(UINT64_C(2)<<30)||
       h->logical_sector_bytes>4096||h->volume_bytes%4096)return IFS_FS_UNSUPPORTED;
    Volume v={.boot=BOOT,.variant=2,.indexed=BUCKETS,.blocks=(unsigned)(h->volume_bytes/B)-BOOT};
    size_t n=h->structure_bytes;if(n>sizeof(v.host))n=sizeof(v.host);
    copy(&v.host,h,n);v.host.structure_bytes=(uint32_t)n;
    if(label)for(unsigned i=0;label[i];i++){
        if(i>=16||label[i]<32||label[i]>126||label[i]==':')return IFS_FS_INVALID;
        v.label[i]=label[i];
    }
    int rc=ifs_fs_host_random_bytes_v2(h,&v.chk,sizeof(v.chk));if(rc)return rc;
    if(!v.chk)return IFS_FS_IO_ERROR;
    State s={0};geometry(&v,&s);
    uint8_t *map=reserve(&v,s.mapblocks*B);if(!map)return IFS_FS_NO_MEMORY;
    rc=bitmap(&v,&s,map);
    uint8_t empty[4096]={0};
    if(!rc)rc=transfer(&v,BOOT,empty,4096,0);
    if(!rc)rc=barrier(&v);
    if(!rc)rc=transfer(&v,0,empty,4096,0);
    if(!rc)rc=transfer(&v,16,empty,4096,0);
    if(!rc)rc=transfer(&v,BOOT+FREE_MAP,map,s.mapblocks*B,0);
    for(unsigned j=0;j<LIST&&!rc;j++)rc=catalogue(&v,&s,j,0,0);
    if(!rc)rc=barrier(&v);
    if(!rc)rc=system_records(&v,&s,0);
    if(!rc)rc=barrier(&v);
    release(&v,map);
    unsigned dirty=0;
    if(!rc)rc=inspect(&v,&s,&dirty);
    release_runs(&v,&s);
    return rc?rc:dirty?IFS_FS_CORRUPT:0;
}
static int profile(IfsFsFormatProfileV2 *p)
{
    if(!p||p->structure_bytes<sizeof(*p))return IFS_FS_INVALID;
    *p=(IfsFsFormatProfileV2){.structure_bytes=sizeof(*p),
        .flags=IFS_FS_FORMAT_REQUIRE_CHECK|IFS_FS_FORMAT_ACCEPTS_LABEL,
        .format_variant=2,.probe_variant=2,.layout=IFS_FS_LAYOUT_MULTI_EXTENT,
        .minimum_bytes=16u<<20,.recommended_bytes=256u<<20,.maximum_bytes=UINT64_C(2)<<30,
        .exact_block_bytes=2*B};
    return 0;
}
static const IfsFsFormatProfileOpsV2 format_ops={
    .header={2,sizeof(format_ops),IFS_FS_GROUP_FORMAT_PROFILE,0,IFS_FS_FORMAT_PROFILE_DEFAULT},
    .get_default=profile};
static int prepare_mount(Volume *v)
{
    int writer=!(v->host.capabilities&IFS_FS_HOST_READ_ONLY);
    if(v->boot!=BOOT||v->indexed!=BUCKETS||v->host.volume_bytes<(16u<<20)||
       v->host.volume_bytes>(UINT64_C(2)<<30)||v->host.volume_bytes%4096||
       v->host.logical_sector_bytes>4096)return writer?IFS_FS_ACCESS:0;
    uint8_t z[B];int rc=rd(v,0,z);if(rc)return rc;
    if(be32(z+60)!=v->chk)return writer?IFS_FS_ACCESS:0;
    State *s=reserve(v,sizeof(State));if(!s)return IFS_FS_NO_MEMORY;
    rc=inspect(v,s,&v->dirty);
    if(rc)discard(v,s);else v->state=s;
    return rc;
}
static void close_data(Volume *v)
{discard(v,v->state);release(v,v->plan);release(v,v->cache);}
#define SESSION_CALL(fn,args,call) static int fn args{ \
    if(!enter())return IFS_FS_BUSY; \
    Volume *v=mounted(h);return leave(v?(call):IFS_FS_INVALID);}
SESSION_CALL(check_volume,(void*h,uint32_t flags,uint64_t*n),check_impl(v,flags,n))
