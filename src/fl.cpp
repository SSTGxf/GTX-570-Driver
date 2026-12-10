// gtx570/fl.cpp
//
// Feature level translation core for the GTX-570-Driver.
//
// The GTX 570 is a Fermi card. Its hardware feature level is 11.0 and
// its shader model is 5.0. The layer reports a higher feature level to
// the game and translates the calls down to what the card does. This
// file is the table that drives that translation. It is plain C++ with
// no Windows or D3D dependency.

#include "gtx570/fl.h"

#include <array>

namespace gtx570 {
namespace {

// The feature level the layer currently reports. Default is 12.0, the
// level most DX12 games check for. The hardware level stays 11.0.
FeatureLevel g_reported_level = kDefaultReportedFeatureLevel;

// One row of the feature level translation table: what the game asks
// for, what the hardware runs, and a note on how the translation works.
struct LevelRow {
    FeatureLevel requested;
    FeatureLevel hardware;
    const char* note;
};

// Every requested level maps to 11.0 in hardware. That is the whole
// point: the layer promises the level, then does the translation work
// so the game runs on the card it actually has.
constexpr std::array<LevelRow, 4> kLevelTable{{
    {FeatureLevel::k11_1, FeatureLevel::k11_0,
     "FL 11.1 features map to FL 11.0 equivalents, ROVs and logic ops "
     "are emulated with UAV interlocked operations."},
    {FeatureLevel::k11_2, FeatureLevel::k11_0,
     "FL 11.2 is not a standard D3D feature level, but some games check "
     "for it. It maps to FL 11.0 like the rest."},
    {FeatureLevel::k12_0, FeatureLevel::k11_0,
     "FL 12.0 maps to FL 11.0. Tiled resources, conservative raster, and "
     "ROVs are emulated or reported unsupported, see is_feature_supported."},
    {FeatureLevel::k12_1, FeatureLevel::k11_0,
     "FL 12.1 maps to FL 11.0. Variable rate shading and conservative "
     "raster tier 2 have no hardware equivalent and are unsupported."},
}};

// One row of the feature support table: a D3D12 feature, how it is
// provided, and a note. Be honest here. A feature marked Translated or
// Emulated must actually work, even if slowly. A feature marked
// Unsupported must be reported as such so the game can fall back.
struct FeatureRow {
    Feature feature;
    FeatureSupport support;
    const char* note;
};

constexpr std::array<FeatureRow, 9> kFeatureTable{{
    {Feature::kTiledResources, FeatureSupport::kUnsupported,
     "Tiled resources need FL 11.2 hardware. Fermi has no sparse "
     "texture support, and software sparse is not practical."},
    {Feature::kConservativeRaster, FeatureSupport::kEmulated,
     "Conservative rasterization is emulated by expanding geometry in "
     "the geometry shader. Slow, but it lets the game run."},
    {Feature::kRasterizerOrderedViews, FeatureSupport::kEmulated,
     "ROVs are emulated with UAV interlocked operations and explicit "
     "ordering. Slower than hardware ROVs."},
    {Feature::kTypedUavR32G32Uint, FeatureSupport::kTranslated,
     "Fermi rejects the R32G32_UINT typed texture UAV at creation. The "
     "layer rewrites a read-only RWTexture2D to a Texture2D SRV, or "
     "uses a RWByteAddressBuffer instead."},
    {Feature::kMeshShaders, FeatureSupport::kUnsupported,
     "Mesh shaders need SM 6.5 and FL 12.2. Meshlets are built on the "
     "CPU and the traditional pipeline is used instead."},
    {Feature::kRayTracing, FeatureSupport::kEmulated,
     "No hardware RT cores. Ray tracing is translated to compute "
     "dispatches on the CUDA cores. Slow, but the game launches."},
    {Feature::kVariableRateShading, FeatureSupport::kUnsupported,
     "Variable rate shading needs FL 12.1 hardware. The game should "
     "use dynamic resolution instead."},
    {Feature::kSamplerFeedback, FeatureSupport::kUnsupported,
     "Sampler feedback needs FL 12.2 hardware. No software equivalent "
     "at a usable speed."},
    {Feature::kWaveOps, FeatureSupport::kEmulated,
     "Wave and subgroup ops need SM 6.0. They are rewritten to shared "
     "memory plus group barriers. Slower, but functional."},
}};

} // namespace

FeatureLevel reported_feature_level() {
    return g_reported_level;
}

void set_reported_feature_level(FeatureLevel level) {
    g_reported_level = level;
}

FeatureLevel translate_feature_level(FeatureLevel requested) {
    // Every level maps to 11.0. Look it up in the table so the mapping
    // is explicit, and fall back to 11.0 for anything unlisted.
    for (const LevelRow& row : kLevelTable) {
        if (row.requested == requested) {
            return row.hardware;
        }
    }
    if (requested == FeatureLevel::k11_0) {
        return FeatureLevel::k11_0;
    }
    return FeatureLevel::k11_0;
}

FeatureSupport is_feature_supported(Feature feature) {
    for (const FeatureRow& row : kFeatureTable) {
        if (row.feature == feature) {
            return row.support;
        }
    }
    return FeatureSupport::kUnsupported;
}

const char* feature_note(Feature feature) {
    for (const FeatureRow& row : kFeatureTable) {
        if (row.feature == feature) {
            return row.note;
        }
    }
    return "Unknown feature. Not supported.";
}

} // namespace gtx570
