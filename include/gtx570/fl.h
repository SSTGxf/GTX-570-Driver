#pragma once
#include <cstdint>
namespace gtx570 {
enum class FeatureLevel : std::uint32_t {
    k11_0=0xb000, k11_1=0xb100, k12_0=0xc000, k12_1=0xc100
};
enum class FeatureSupport { kNative, kTranslated, kEmulated, kUnsupported };
enum class FeatureStatus { kUnsupported, kPlanned, kExperimental, kImplemented, kValidated };
inline constexpr FeatureLevel kHardwareFeatureLevel=FeatureLevel::k11_0;
// This is a research baseline, not an advertised runtime capability.
inline constexpr FeatureLevel kDefaultReportedFeatureLevel=kHardwareFeatureLevel;
enum class Feature {
    kTiledResources, kConservativeRaster, kRasterizerOrderedViews,
    kTypedUavR32G32Uint, kMeshShaders, kRayTracing, kVariableRateShading,
    kSamplerFeedback, kWaveOps, kShaderModel51, kShaderModel6, kVulkan
};
FeatureStatus feature_status(Feature feature);
FeatureSupport is_feature_supported(Feature feature);
const char* feature_note(Feature feature);
// No feature level can be advertised until a functional API backend exists.
bool can_advertise_feature_level(FeatureLevel level);
}
