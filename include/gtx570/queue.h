#pragma once
#include "pushbuffer.h"
#include "fences.h"
#define FX_QUEUE_DEPTH 16u
#define FX_JOB_WORDS 256u
/* Offline command policy. Rules are supplied by the trusted host for
 * synthetic tests only. No production GF110 method allowlist exists yet.
 * All words are copied into queue-owned memory after validation. */
typedef struct {unsigned sub, method, mask, value;} FX_METHOD_RULE;
typedef struct {
    unsigned long long fence, deadline;
    unsigned count, words[FX_JOB_WORDS];
} FX_JOB;
typedef struct {
    FX_FENCES fences;
    FX_JOB jobs[FX_QUEUE_DEPTH];
    unsigned head,count;
    unsigned long long lastTick;
} FX_QUEUE;
static __inline int fx_allowed_packet(const unsigned *w,unsigned n,
    const FX_METHOD_RULE *rules,unsigned ruleCount)
{
    unsigned pos=0;
    if(!rules || !ruleCount || ruleCount>128 || n>FX_JOB_WORDS || !fx_push_shape(w,n)) return 0;
    while(pos<n) {
        unsigned h=w[pos++],count=(h>>16)&0x1fff,kind=h>>29;
        unsigned sub=(h>>13)&7,method=(h&0xfff)*4u,i;
        for(i=0;i<count;++i) {
            unsigned j, found=0;
            unsigned m=method+4u*(kind==FxInc?i:kind==FxIncOnce && i?1u:0u);
            for(j=0;j<ruleCount;++j)
                if(rules[j].sub==sub && rules[j].method==m &&
                   (w[pos]&rules[j].mask)==rules[j].value) {found=1;break;}
            if(!found) return 0;
            ++pos;
        }
    }
    return 1;
}
static __inline int fx_queue_submit(FX_QUEUE *q,const unsigned *words,unsigned count,
    const FX_METHOD_RULE *rules,unsigned ruleCount,unsigned long long now,
    unsigned long long timeout,unsigned long long *id)
{
    unsigned slot,i;
    FX_JOB *job;
    if(!q || !id || q->head>=FX_QUEUE_DEPTH || q->count>=FX_QUEUE_DEPTH ||
        q->fences.quarantined || now<q->lastTick || !timeout ||
        now>~0ull-timeout || !fx_allowed_packet(words,count,rules,ruleCount)) return 0;
    slot=(q->head+q->count)%FX_QUEUE_DEPTH; job=&q->jobs[slot];
    if(!fx_fence_issue(&q->fences,id)) return 0;
    job->fence=*id;job->deadline=now+timeout;job->count=count;
    for(i=0;i<count;++i) job->words[i]=words[i];
    ++q->count;q->lastTick=now;return 1;
}
/* Only trusted, in-order completion can retire a queued job. */
static __inline int fx_queue_complete(FX_QUEUE *q,unsigned long long id)
{
    if(!q || !q->count || q->head>=FX_QUEUE_DEPTH ||
       q->jobs[q->head].fence!=id || !fx_fence_complete(&q->fences,id)) return 0;
    q->head=(q->head+1)%FX_QUEUE_DEPTH;--q->count;return 1;
}
/* Monotonic clock in caller-defined units. Timeout quarantines the entire
 * queue. Do not free queued jobs or backing allocations on a timeout. */
static __inline int fx_queue_poll(FX_QUEUE *q,unsigned long long now)
{
    unsigned i;
    if(!q || q->head>=FX_QUEUE_DEPTH || q->count>FX_QUEUE_DEPTH) return 0;
    if(now<q->lastTick || q->fences.quarantined) {q->fences.quarantined=1;return 0;}
    q->lastTick=now;
    for(i=0;i<q->count;++i) if(now>=q->jobs[(q->head+i)%FX_QUEUE_DEPTH].deadline) {
        q->fences.quarantined=1;return 0;
    }
    return 1;
}
