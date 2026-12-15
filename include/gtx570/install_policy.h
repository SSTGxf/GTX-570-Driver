#pragma once
/* Shared installer recovery policy. A diagnostic never qualifies as a
 * functional installation, even if Windows accepts the device binding. */
enum FX_INSTALL_ACTION { FxInstallNoChange, FxInstallRestore, FxInstallManualRecovery };
static inline FX_INSTALL_ACTION fx_install_recovery(bool exactTarget,bool originalSelected,
    bool ferroxSelected,bool originalHealthy,bool rebootPending) {
    if(!exactTarget)return FxInstallManualRecovery;
    if(originalSelected)return originalHealthy && !rebootPending?FxInstallNoChange:FxInstallManualRecovery;
    return ferroxSelected?FxInstallRestore:FxInstallManualRecovery;
}
