#include "gtx570/fl.h"
#include <initializer_list>
int main() {
    using namespace gtx570;
    for(auto f : {Feature::kRayTracing, Feature::kShaderModel51, Feature::kShaderModel6, Feature::kVulkan}) {
        if(feature_status(f)!=FeatureStatus::kPlanned || is_feature_supported(f)!=FeatureSupport::kUnsupported) return 1;
    }
    for(auto l : {FeatureLevel::k11_0, FeatureLevel::k11_1, FeatureLevel::k12_0, FeatureLevel::k12_1})
        if(can_advertise_feature_level(l)) return 2;
    return 0;
}
