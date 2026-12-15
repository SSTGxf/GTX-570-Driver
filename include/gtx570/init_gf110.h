#pragma once
/* Evidence state machine. It never authorizes register writes or a successful
 * StartDevice. Missing POST is not proof of an uninitialized GPU. */
typedef enum {
    FxInitBegin, FxInitIdentity, FxInitMemory, FxInitBoard, FxInitPost,
    FxInitWarmCandidate, FxInitPostUnavailable, FxInitBlocked, FxInitReset
} FX_INIT_STAGE;
enum { FxInitHasIdentity=1u, FxInitHasStockVram=2u, FxInitHasRoutes=4u, FxInitHasPost=8u };
typedef struct { FX_INIT_STAGE stage; unsigned evidence; } FX_INIT;
static __inline int fx_init_identity(FX_INIT *s,int ok) {
    if(!s || s->stage!=FxInitBegin)return 0;
    s->stage=ok?FxInitIdentity:FxInitBlocked;
    if(ok)s->evidence|=FxInitHasIdentity;
    return ok!=0;
}
static __inline int fx_init_memory(FX_INIT *s,int sampled,unsigned mib,unsigned partitions) {
    if(!s || s->stage!=FxInitIdentity)return 0;
    s->stage=FxInitMemory;
    if(sampled && mib==1280u && partitions==5u)s->evidence|=FxInitHasStockVram;
    return 1;
}
static __inline int fx_init_board(FX_INIT *s,unsigned routes) {
    if(!s || s->stage!=FxInitMemory)return 0;
    s->stage=FxInitBoard;
    if(routes)s->evidence|=FxInitHasRoutes;
    return 1;
}
static __inline int fx_init_post(FX_INIT *s,int acquired) {
    if(!s || s->stage!=FxInitBoard)return 0;
    s->stage=FxInitPost;
    if(acquired)s->evidence|=FxInitHasPost;
    return 1;
}
static __inline FX_INIT_STAGE fx_init_finish(FX_INIT *s,long reset) {
    if(!s)return FxInitBlocked;
    if(reset){s->evidence=0;s->stage=FxInitReset;return s->stage;}
    if(s->stage==FxInitPost)
        s->stage=(s->evidence&FxInitHasPost)?FxInitWarmCandidate:FxInitPostUnavailable;
    else if(s->stage!=FxInitWarmCandidate && s->stage!=FxInitPostUnavailable)
        s->stage=FxInitBlocked;
    return s->stage;
}
