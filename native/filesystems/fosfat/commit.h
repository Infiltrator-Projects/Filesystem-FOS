/* SPDX-License-Identifier: GPL-3.0-or-later */
static int collect(const Volume *v,uint32_t start,uint32_t n,uint32_t length,void *ctx)
{(void)length;(void)v;return add_run(ctx,BOOT+start,n);}
static int inspect(Volume *v,State *s,unsigned *dirty)
{
    zero(s,sizeof(*s));geometry(v,s);
    int rc=system_records(v,s,1);if(rc)return rc;
    uint8_t p[B];unsigned files=0;
    *dirty=0;
    for(unsigned i=0;i<LIST;i++){
        rc=rd(v,2+i,p);if(rc)return rc;
        if(i==bucket("SYS_FREE",8)){
            if(p[17]!=0&&p[17]!=255)return IFS_FS_CORRUPT;
            *dirty=p[17]==255;
        }
        for(unsigned j=0;j<4;j++){
            const uint8_t *e=p+60*j;
            if(!e[0]||e[16]==0x81)continue;
            if(files==FILES)return IFS_FS_UNSUPPORTED;
            File *f=s->file+files;
            rc=name(e,f->name,&f->len);if(rc)return rc;
            if(!legal(f->name,f->len)||e[16]!=1||be32(e+54)>MAX_DATA*B)return IFS_FS_UNSUPPORTED;
            for(unsigned k=0;k<files;k++)if(s->file[k].len==f->len&&
                eq(s->file[k].name,f->name,f->len))return IFS_FS_CORRUPT;
            f->desc=be32(e+50);f->size=be32(e+54);f->slot=i*4+j;
            copy(f->stamp,e+28,6);
            Node node={.id=f->desc,.bytes=f->size,.blocks=be32(e+22),.type=IFS_FS_ENTRY_FILE};
            copy(node.rawname,f->name,f->len);
            uint32_t n=0;uint64_t size=0;
            rc=walk(v,&node,collect,f,&n,&size);if(rc)return rc;
            rc=records(v,f,1);if(rc)return rc;
            files++;
        }
        rc=catalogue(v,s,i,*dirty,1);if(rc)return rc;
    }
    uint8_t *map=reserve(v,s->mapblocks*B);if(!map)return IFS_FS_NO_MEMORY;
    rc=bitmap(v,s,map);
    if(!rc&&!*dirty)rc=transfer(v,BOOT+FREE_MAP,map,s->mapblocks*B,1);
    release(v,map);return rc;
}
static int check_impl(Volume *v,uint32_t flags,uint64_t *errors)
{
    if(flags||!errors)return IFS_FS_INVALID;
    *errors=0;
    if(!v->state)return IFS_FS_UNSUPPORTED;
    int rc=drain(v);if(rc)return rc;
    State *s=reserve(v,sizeof(*s));if(!s)return IFS_FS_NO_MEMORY;
    unsigned dirty=0;
    rc=inspect(v,s,&dirty);
    /* Compare the mounted view by slot as directory order can change. */
    State *old=v->state;
    if(!rc&&(dirty||old->free!=s->free))rc=IFS_FS_CORRUPT;
    for(unsigned i=0;!rc&&i<FILES;i++){
        const File *a=old->file+i;if(!a->len)continue;
        unsigned j=0;
        while(j<FILES&&(!s->file[j].len||s->file[j].slot!=a->slot))j++;
        if(j==FILES||!same(a,s->file+j,sizeof(*a)))rc=IFS_FS_CORRUPT;
    }
    if(rc==IFS_FS_CORRUPT)*errors=1;
    release(v,s);return rc;
}
static int commit_state(Volume *v,State *s)
{
    const State *old=v->state;
    unsigned changed=FILES;
    for(unsigned i=0;i<FILES;i++)if(!same(old->file+i,s->file+i,sizeof(File))){
        if(changed!=FILES)return IFS_FS_CORRUPT;
        changed=i;
    }
    if(changed==FILES)return 0;
    File *f=s->file+changed;const File *prev=old->file+changed;
    f->desc=0;
    unsigned n=descriptors(f);
    if(n>BD_LIMIT)return IFS_FS_NO_SPACE;
    if(n){
        for(unsigned d=FREE_MAP+s->mapblocks;d+n<=s->first-BOOT;d++){
            unsigned j=0;
            for(;j<FILES;j++){
                const File *a=old->file+j;
                if(a->desc&&d<a->desc+descriptors(a)&&a->desc<d+n)break;
            }
            if(j==FILES){f->desc=d;break;}
        }
        if(!f->desc)return IFS_FS_NO_SPACE;
    }
    uint8_t *map=reserve(v,s->mapblocks*B);if(!map)return IFS_FS_NO_MEMORY;
    int rc=bitmap(v,s,map);
    if(!rc)rc=records(v,f,0);
    if(!rc){v->dirty=2;rc=barrier(v);}
    /* Mark SYS_FREE open before switching catalogue references, as
     * in EDISK useFREE. No inactive ownership bits are trusted on replay. */
    unsigned free_group=bucket("SYS_FREE",8);
    if(!rc)rc=catalogue(v,old,free_group,1,0);
    if(!rc)rc=barrier(v);
    if(!rc&&f->len)rc=catalogue(v,s,f->slot/4,1,0);
    if(!rc&&prev->len&&(!f->len||prev->slot/4!=f->slot/4))
        rc=catalogue(v,s,prev->slot/4,1,0);
    if(!rc)rc=barrier(v);
    if(!rc)rc=transfer(v,BOOT+FREE_MAP,map,s->mapblocks*B,0);
    if(!rc)rc=barrier(v);
    if(!rc)rc=catalogue(v,s,free_group,0,0);
    if(!rc)rc=barrier(v);
    if(!rc)v->dirty=0;
    release(v,map);return rc;
}
static int recover_impl(Volume *v,uint32_t flags,uint64_t *count)
{
    if(!count||flags)return IFS_FS_INVALID;
    *count=0;
    if(!v->state||(v->host.capabilities&IFS_FS_HOST_READ_ONLY))return IFS_FS_ACCESS;
    if(v->plan||v->dirty==2)return IFS_FS_BUSY;
    if(!v->dirty)return drain(v);
    State *s=reserve(v,sizeof(*s));if(!s)return IFS_FS_NO_MEMORY;
    unsigned dirty=0;
    int rc=inspect(v,s,&dirty);
    if(!rc&&(!dirty||!same(v->state,s,sizeof(*s))))rc=IFS_FS_CORRUPT;
    uint8_t *p=NULL;
    if(!rc){p=reserve(v,s->mapblocks*B);if(!p)rc=IFS_FS_NO_MEMORY;}
    if(!rc)rc=bitmap(v,s,p);
    if(!rc)rc=transfer(v,BOOT+FREE_MAP,p,s->mapblocks*B,0);
    if(!rc)rc=barrier(v);
    if(!rc)rc=catalogue(v,s,bucket("SYS_FREE",8),0,0);
    if(!rc)rc=barrier(v);
    release(v,p);release(v,s);
    if(!rc){v->dirty=0;uint64_t errors;rc=check_impl(v,0,&errors);}
    if(!rc)*count=1;
    return rc;
}
