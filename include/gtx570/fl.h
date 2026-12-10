// gtx570/fl.h
//
// Feature level translation interface for the GTX-570-Driver.
//
// The layer reports a higher DirectX feature level than the GTX 570
// hardware supports (FL 11.0), and translates the calls the game makes
// down to what the card actually does. The hardware does not report the
// feature level, the driver and registry keys do, so the layer can
// spoof it and do the translation in software.
//
// This header is plain C++ and has no Windows or D3D dependency, so the
// translation core can be unit tested on any platform. The values match
// the D3D_FEATURE_LEVEL enum.

#pragma once

#include <cstdint>

namespace gtx570 {

// Feature levels, with the same numeric values as D3D_FEATURE_LEVEL.
// 11_2 is not a standard D3D feature level, but some games check for it,
// so the layer can report it and translate it down to 11.0 like the rest.
enum class FeatureLevel : std::uint32_t {
    k11_0 = 0xb000,
    k11_1 = 0xb100,
    k11_2 = 0xb200,
    k12_0 = 0xc000,
    k12_1 = 0xc100,
};

// How a D3D12 feature is provided to the game.
enum class FeatureSupport {
    kNative,      // The hardware supports it directly.
    kTranslated,  // The layer rewrites it to an FL 11.0 equivalent.
    kEmulated,    // The layer provides it in software (slow, but it works).
    kUnsupported, // Cannot be provided. The game must fall back or it fails.
};

// The hardware feature level of the GTX 570. This never changes.
inline constexpr FeatureLevel kHardwareFeatureLevel = FeatureLevel::k11_0;

// The feature level the layer reports to the game by default.
inline constexpr FeatureLevel kDefaultReportedFeatureLevel = FeatureLevel::k12_0;

// Returns the feature level the layer currently reports to the game.
FeatureLevel reported_feature_level();

// Sets the feature level the layer reports to the game. Use this to
// match what a specific game checks for. The hardware level stays 11.0.
void set_reported_feature_level(FeatureLevel level);

// Maps a requested D3D12 feature level to the D3D11 feature level the
// hardware actually runs. Every level maps to 11.0, because that is all
// the 570 has. The mapping is what makes the spoof honest: the layer
// promises the level, then does the translation work.
FeatureLevel translate_feature_level(FeatureLevel requested);

// A D3D12 feature the game may ask about, by name. Keep this list to the
// features the layer has an answer for; anything else is unsupported.
enum class Feature {
    kTiledResources,        // D3D12 tiled resources.
    kConservativeRaster,    // Conservative rasterization.
    kRasterizerOrderedViews,// Rasterizer ordered views.
    kTypedUavR32G32Uint,   // R32G32_UINT typed texture UAV (Fermi rejects).
    kMeshShaders,           // Mesh shaders.
    kRayTracing,            // Hardware ray tracing (DXR).
    kVariableRateShading,   // Variable rate shading.
    kSamplerFeedback,       // Sampler feedback.
    kWaveOps,               // Wave / subgroup operations.
};

// Returns how a feature is provided to the game.
FeatureSupport is_feature_supported(Feature feature);

// A short human readable note explaining how the feature is provided,
// or why it is not. The returned pointer is to static storage.
const char* feature_note(Feature feature);

} // namespace gtx570
