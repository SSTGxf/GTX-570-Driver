#pragma once
/* Explicit, independently verified prerequisites for starting a real display
 * adapter. This is a policy gate, not proof that hardware is operational. */
enum {
    FxGateIdentity=1u<<0, FxGatePost=1u<<1, FxGateRoute=1u<<2,
    FxGateTiming=1u<<3, FxGateVidPn=1u<<4, FxGatePresent=1u<<5,
    FxGatePower=1u<<6, FxGateReset=1u<<7, FxGateLab=1u<<8
};
#define FX_DISPLAY_REQUIRED 0x1ffu
static __inline unsigned fx_display_missing(unsigned verified)
{
    return FX_DISPLAY_REQUIRED & ~verified;
}
static __inline int fx_display_ready(unsigned verified, long reset)
{
    return reset==0 && !fx_display_missing(verified);
}
