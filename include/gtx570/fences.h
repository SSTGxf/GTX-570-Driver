#pragma once
/* Host-side monotonically increasing sequence model. Caller serializes.
 * Hardware fence wrapping, interrupts, DMA lifetime, and cancellation
 * must be implemented before any native submission. */
typedef struct {
    unsigned long long issued, completed;
    int quarantined;
} FX_FENCES;
static __inline int fx_fence_issue(FX_FENCES *q,unsigned long long *id)
{
    if(!q || !id || q->quarantined || q->issued==~0ull ||
       q->completed>q->issued) return 0;
    *id=++q->issued;return 1;
}
static __inline int fx_fence_complete(FX_FENCES *q,unsigned long long id)
{
    if(!q || q->quarantined || id<q->completed || id>q->issued) return 0;
    q->completed=id;return 1;
}
static __inline int fx_fence_done(const FX_FENCES *q,unsigned long long id)
{
    return q && !q->quarantined && id && id<=q->completed && q->completed<=q->issued;
}
