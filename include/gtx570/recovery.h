#pragma once
/* Monotonic recovery latch. Reset callback may only request quarantine;
 * it cannot perform passive-level cleanup or claim a real GPU reset.
 * A new adapter instance is required before access can be retried. */
static __inline int fx_recovery_allows_access(long requested)
{
    return requested == 0;
}
