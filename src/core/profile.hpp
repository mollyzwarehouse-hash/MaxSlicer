#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace ms {
struct PrintSettings {
    int materialIndex{0};
    int qualityIndex{1};
    float nozzle{0.4f};
    int nozzleTemperature{210};
    int firstLayerNozzleTemperature{210};
    int bedTemperature{60};
    int firstLayerBedTemperature{60};
    float zOffset{};
    float infill{15.0f};
    int walls{3};
    float wallSpeed{45.0f};
    float infillSpeed{55.0f};
    float travelSpeed{100.0f};
    float brim{0.0f};
    bool supports{false};
    bool supportsBuildPlateOnly{true};
    int supportAngle{45};
    bool coolingEnabled{true};
    int fanOffFirstLayers{2};
    int minFanSpeed{100};
    int maxFanSpeed{100};
    bool adaptiveFeatureTuning{false};
    int overhangTemperatureOffset{-5};
    int bridgeTemperatureOffset{-5};
    int overhangFlowPercent{90};
    int bridgeFlowPercent{90};
};
struct Material {
    const char* name;
    int nozzle, bed, firstNozzle, firstBed, fan;
    float maxVolumetric;
};
const std::vector<Material>& materials();
const std::vector<const char*>& qualityNames();
std::string buildPrusaSlicerConfig(const PrintSettings& settings);
void writePrusaSlicerConfig(const PrintSettings& settings, const std::filesystem::path& path);
void rewriteAdaptiveFeatureGCode(const std::filesystem::path& input,const std::filesystem::path& output,const PrintSettings& settings);
}
