#pragma once
/* Caller serializes transitions. No operational state until scanout works. */
typedef enum {
    FxAdded, FxProbing, FxFailed, FxStopped, FxQuiesced, FxRemoved
} FX_PHASE;

typedef enum {
    FxBegin, FxFail, FxStop, FxSuspend, FxResume, FxRemove
} FX_EVENT;

static __inline int fx_transition(FX_PHASE *phase, FX_EVENT event)
{
    if (!phase || *phase < FxAdded || *phase >= FxRemoved) return 0;
    if (*phase == FxProbing && event != FxFail) return 0;
    switch (event) {
    case FxBegin:
        if (*phase != FxAdded && *phase != FxStopped && *phase != FxFailed) return 0;
        *phase = FxProbing;
        break;
    case FxFail:
        if (*phase != FxProbing) return 0;
        *phase = FxFailed;
        break;
    case FxStop:
        if (*phase != FxQuiesced) *phase = FxStopped;
        break;
    case FxSuspend:
        *phase = FxQuiesced;
        break;
    case FxResume:
        if (*phase != FxQuiesced) return 0;
        *phase = FxStopped;
        break;
    case FxRemove:
        *phase = FxRemoved;
        break;
    default: return 0;
    }
    return 1;
}
