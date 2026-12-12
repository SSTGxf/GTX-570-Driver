#include "gtx570/fl.h"
namespace gtx570 {
FeatureStatus feature_status(Feature f) {
    switch(f) {
    case Feature::kConservativeRaster: case Feature::kRasterizerOrderedViews:
    case Feature::kTypedUavR32G32Uint: case Feature::kRayTracing:
    case Feature::kWaveOps: case Feature::kShaderModel51:
    case Feature::kShaderModel6: case Feature::kVulkan:
        return FeatureStatus::kPlanned;
    default: return FeatureStatus::kUnsupported;
    }
}
FeatureSupport is_feature_supported(Feature) {
    // No backend has passed hardware validation yet.
    return FeatureSupport::kUnsupported;
}
bool can_advertise_feature_level(FeatureLevel) { return false; }
const char* feature_note(Feature f) {
    switch(f) {
    case Feature::kShaderModel51: return "Planned DXBC resource binding legalization.";
    case Feature::kShaderModel6: return "Planned selective DXIL lowering.";
    case Feature::kVulkan: return "Planned independent ICD and SPIR-V frontend.";
    case Feature::kRayTracing: return "Planned compute BVH traversal; no DXR support yet.";
    default: return feature_status(f)==FeatureStatus::kPlanned ?
        "Planned; implementation and validation required." : "Unsupported.";
    }
}
}
