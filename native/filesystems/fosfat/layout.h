/* SPDX-License-Identifier: GPL-3.0-or-later
 * FOS hard disk profile. See Epsitec EDISK (1994-11-07), HACHE,
 * iniMAP, FREE?, useFREE and Smaky Info, Organisation d'une disquette.
 * BL, BD and SYS_FREE are the native structures. All run addresses
 * in memory include the boot area. On-disk addresses exclude it.
 */
enum {BOOT=32, BUCKETS=31, LIST=62, FREE_BD=64, FREE_MAP=65,
      FILES=4*BUCKETS-2, NAME_LIMIT=16,
      /* Keep the original start of the data area for existing disks. */
      DESCRIPTION_BLOCKS=1280, SPANS_PER_BLOCK=42};
typedef struct {unsigned at,n;} Run;
typedef struct {
    char name[17];unsigned len,size,count,slot,desc;
    uint8_t stamp[6];
    Run *run;
    unsigned capacity;
} File;
typedef struct {
    unsigned end,first,mapblocks,free;
    File file[FILES];
} State;
typedef struct {uintptr_t id;unsigned done,n;struct Move {unsigned file,start,count,gap,size,move;} move[FILES];} Plan;
typedef struct Move Move;
static unsigned blocks(unsigned n){return (n+B-1)/B;}
static void p16(uint8_t *p,unsigned x){p[0]=(uint8_t)(x>>8);p[1]=(uint8_t)x;}
static void p32(uint8_t *p,unsigned x){p16(p,x>>16);p16(p+2,x);}
static void *reserve(const Volume *v,size_t n){return v->host.allocate(v->host.context,n);}
static void release(const Volume *v,void *p){if(p)v->host.release(v->host.context,p);}
static int barrier(const Volume *v){return v->host.flush(v->host.context)?IFS_FS_IO_ERROR:0;}
static int transfer(const Volume *v,unsigned absolute,const uint8_t *p,unsigned n,int verify)
{
    if(v->host.cancelled&&v->host.cancelled(v->host.context))return IFS_FS_BUSY;
    uint64_t at=(uint64_t)absolute*B;
    int rc=verify?0:ifs_fs_host_write_bytes_v2(&v->host,at,p,n);
    uint8_t got[4096];
    while(n&&!rc){
        unsigned part=n>sizeof(got)?sizeof(got):n;
        rc=ifs_fs_host_read_bytes_v2(&v->host,at,got,part);
        if(!rc&&!same(p,got,part))rc=verify?IFS_FS_CORRUPT:IFS_FS_IO_ERROR;
        at+=part;p+=part;n-=part;
    }
    return rc;
}
static int legal(const char *s,unsigned n)
{
    if(!n||n>NAME_LIMIT||(n==1&&s[0]=='.')||(n==2&&same(s,"..",2))||
       (n==8&&(eq(s,"SYS_FREE",8)||eq(s,"SYS_LIST",8)))||
       (n==7&&eq(s,"SYS_DIR",7)))return 0;
    for(unsigned i=0;i<n;i++)if(s[i]<32||s[i]>126||s[i]=='/'||s[i]==92||s[i]==':')return 0;
    return 1;
}
static uint8_t bcd(unsigned n){return (uint8_t)((n/10)*16+n%10);}
static void date_stamp(const Volume *v,uint8_t *p)
{
    if(!v->host.realtime_ns){zero(p,6);return;}
    uint64_t t=v->host.realtime_ns(v->host.context)/1000000000u;
    unsigned d=(unsigned)(t/86400),y=1970,m=1;
    for(;y<=2069;y++){
        unsigned days=365+!(y%4);
        if(d<days)break;
        d-=days;
    }
    if(y>2069){zero(p,6);return;}
    static const uint8_t months[]={31,28,31,30,31,30,31,31,30,31,30,31};
    for(;m<12;m++){
        unsigned days=months[m-1]+(m==2&&!(y%4));
        if(d<days)break;
        d-=days;
    }
    p[0]=bcd(d+1);p[1]=bcd(m);p[2]=bcd(y%100);
    p[3]=bcd((unsigned)(t/3600%24));p[4]=bcd((unsigned)(t/60%60));p[5]=bcd((unsigned)(t%60));
}
static void geometry(const Volume *v,State *s)
{
    s->end=v->blocks+BOOT;
    s->mapblocks=blocks(10+(v->blocks+7)/8);
    s->first=BOOT+FREE_MAP+s->mapblocks+DESCRIPTION_BLOCKS;
}
static void release_runs(const Volume *v,State *s)
{
    for(unsigned j=0;j<FILES;j++)release(v,s->file[j].run);
}
static void discard(const Volume *v,State *s)
{
    if(s){release_runs(v,s);release(v,s);}
}
static int equal_file(const File *a,const File *b)
{
    return a->len==b->len&&a->size==b->size&&a->slot==b->slot&&a->desc==b->desc&&
           a->count==b->count&&same(a->name,b->name,a->len)&&same(a->stamp,b->stamp,6)&&
           (!a->count||same(a->run,b->run,a->count*sizeof(Run)));
}
static int equal_state(const State *a,const State *b)
{
    if(a->end!=b->end||a->first!=b->first||a->mapblocks!=b->mapblocks||a->free!=b->free)return 0;
    for(unsigned i=0;i<FILES;i++)if(!equal_file(a->file+i,b->file+i))return 0;
    return 1;
}
static int add_run(const Volume *v,File *f,unsigned at,unsigned n)
{
    if(!n)return 0;
    if(f->count){
        Run *r=f->run+f->count-1;
        if(r->at+r->n==at){r->n+=n;return 0;}
    }
    if(f->count==f->capacity){
        unsigned cap=f->capacity?2*f->capacity:4;
        if(cap>DESCRIPTION_BLOCKS*SPANS_PER_BLOCK)cap=DESCRIPTION_BLOCKS*SPANS_PER_BLOCK;
        if(cap==f->capacity)return IFS_FS_NO_SPACE;
        Run *r=reserve(v,cap*sizeof(*r));
        if(!r)return IFS_FS_NO_MEMORY;
        if(f->count)copy(r,f->run,f->count*sizeof(*r));
        release(v,f->run);f->run=r;f->capacity=cap;
    }
    f->run[f->count++]=(Run){at,n};return 0;
}
static unsigned descriptors(const File *f)
{
    unsigned n=0;for(unsigned j=0;j<f->count;j++)n+=(f->run[j].n+254)/255;
    return (n+41)/42;
}
static int records(const Volume *v,const File *f,int verify)
{
    unsigned count=descriptors(f),index=0,done=0,total=0;
    if(count>DESCRIPTION_BLOCKS)return IFS_FS_NO_SPACE;
    if(!count)return f->size||f->desc?IFS_FS_CORRUPT:0;
    for(unsigned j=0;j<count;j++){
        uint8_t p[B]={0};
        unsigned b=f->desc+j,n=0;
        if(j+1<count)p32(p,b+1);
        if(j)p32(p+4,b-1);
        p32(p+250,total);copy(p+178,f->name,f->len);
        while(index<f->count&&n<42){
            Run r=f->run[index];
            unsigned span=r.n-done;
            if(span>255)span=255;
            p32(p+10+n*4,r.at+done-BOOT);p[194+n]=(uint8_t)span;
            total+=span;done+=span;n++;
            if(done==r.n){done=0;index++;}
        }
        p16(p+8,n);p16(p+240,j+1<count?B:((f->size-1)%B)+1);
        p32(p+246,v->chk);
        int rc=transfer(v,BOOT+b,p,B,verify);if(rc)return rc;
    }
    return total==blocks(f->size)?0:IFS_FS_CORRUPT;
}
static int system_records(const Volume *v,const State *s,int verify)
{
    uint8_t p[B]={0};unsigned n=0;
    while(n<16&&v->label[n])n++;
    copy(p+44,v->label,n);p32(p+60,v->chk);
    int rc=transfer(v,BOOT,p,B,verify);if(rc)return rc;
    zero(p,B);p16(p+8,1);p32(p+10,2);p[194]=LIST;
    p16(p+240,B);p16(p+242,BUCKETS);p16(p+244,BUCKETS);p32(p+246,v->chk);
    rc=transfer(v,BOOT+1,p,B,verify);if(rc)return rc;
    zero(p,B);unsigned used=0;n=0;
    while(used<s->mapblocks){
        unsigned span=s->mapblocks-used;if(span>255)span=255;
        if(n>=42)return IFS_FS_NO_SPACE;
        p32(p+10+n*4,FREE_MAP+used);p[194+n]=(uint8_t)span;
        used+=span;n++;
    }
    p16(p+8,n);p16(p+240,B);p32(p+246,v->chk);
    return transfer(v,BOOT+FREE_BD,p,B,verify);
}
static unsigned bucket(const char *s,unsigned n){return sum_name(s,n)%BUCKETS;}
static int catalogue(const Volume *v,const State *s,unsigned group,int busy,int verify)
{
    uint8_t p[B]={0};p32(p+244,v->chk);p32(p+248,UINT32_MAX);
    if(group==bucket("SYS_LIST",8)){
        copy(p,"SYS_LIST",8);p[16]=0x81;p32(p+18,0x143e);p32(p+50,1);
    }
    if(group==bucket("SYS_FREE",8)){
        copy(p,"SYS_FREE",8);p[16]=0x81;p[17]=busy?255:0;
        p32(p+18,0x3e);p32(p+50,FREE_BD);
    }
    for(unsigned i=0;i<FILES;i++){
        const File *f=s->file+i;
        if(!f->len||f->slot/4!=group)continue;
        uint8_t *e=p+(f->slot%4)*60;
        if(e[0]||bucket(f->name,f->len)!=group)return IFS_FS_CORRUPT;
        copy(e,f->name,f->len);e[16]=1;p32(e+18,0x27ff);
        p32(e+22,blocks(f->size));p16(e+26,f->size%B);
        for(unsigned j=0;j<3;j++)copy(e+28+j*6,f->stamp,6);
        p32(e+50,f->desc);p32(e+54,f->size);
    }
    return transfer(v,BOOT+2+group,p,B,verify);
}
static int claim(uint8_t *map,unsigned b,unsigned n)
{
    if(!n)return 0;
    while(n&&(b%8)){if(!mark(map,b))return IFS_FS_CORRUPT;b++;n--;}
    while(n>=8){if(map[b/8])return IFS_FS_CORRUPT;map[b/8]=255;b+=8;n-=8;}
    while(n--){if(!mark(map,b++))return IFS_FS_CORRUPT;}
    return 0;
}
static int bitmap(const Volume *v,State *s,uint8_t *p)
{
    zero(p,s->mapblocks*B);p32(p,v->blocks);p+=10;
    unsigned reserved=FREE_MAP+s->mapblocks;
    int rc=claim(p,0,reserved);if(rc)return rc;
    s->free=v->blocks-reserved;
    for(unsigned i=0;i<FILES;i++){
        const File *f=s->file+i;if(!f->len)continue;
        unsigned n=descriptors(f),count=0;
        if(n>DESCRIPTION_BLOCKS||(n&&(f->desc<reserved||f->desc>s->first-BOOT-n)))return IFS_FS_CORRUPT;
        rc=claim(p,f->desc,n);if(rc)return rc;
        for(unsigned j=0;j<f->count;j++){
            Run r=f->run[j];
            if(!r.n||r.at<s->first||r.at>=s->end||r.n>s->end-r.at)return IFS_FS_CORRUPT;
            rc=claim(p,r.at-BOOT,r.n);if(rc)return rc;
            count+=r.n;
        }
        if(count!=blocks(f->size))return IFS_FS_CORRUPT;
        s->free-=n+count;
    }
    return 0;
}
