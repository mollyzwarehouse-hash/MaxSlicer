#pragma once
#include "math.hpp"
#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

namespace ms {
enum class GCodeFeature : std::size_t {
    Other,
    OuterWall,
    InnerWall,
    Infill,
    SolidInfill,
    TopSurface,
    BottomSurface,
    Support,
    Bridge,
    Travel,
    Count
};
struct GCodeSegment { Vec3 from,to; bool extrusion{}; float layerZ{}; GCodeFeature feature{GCodeFeature::Other}; float nozzleTemperature{}; };
struct GCodeInfo {
    std::vector<GCodeSegment> segments;
    Bounds pathBounds;
    int layers{};
    float filamentMm{};
    float maxZ{};
    float minNozzleTemperature{};
    float maxNozzleTemperature{};
    bool hasNozzleTemperature{};
    bool previewTruncated{};
    double estimatedPrintTimeSeconds{};
    double motionTimeSeconds{};
    bool hasEstimatedPrintTime{};
    bool isMotionTimeEstimate{};
    std::uint64_t moves{};
};
struct GCodeNode {
    int id{};
    std::string title;
    std::string commands;
    std::uint64_t sourceOffset{};
    std::uint64_t sourceLength{};
    int layer{-1};
    float x{};
    float y{};
    bool commandsLoaded{};
    bool modified{};
};
inline constexpr std::uint64_t MaxEditableGCodeNodeBytes=1024*1024;
GCodeInfo parseGCode(const std::filesystem::path& path, std::size_t maxSegments=1'500'000);
std::vector<GCodeNode> buildGCodeNodeGraph(const std::filesystem::path& path);
std::string readGCodeNode(const std::filesystem::path& path,GCodeNode& node);
void writeGCodeNodeEdits(const std::filesystem::path& source,const std::filesystem::path& destination,
                         const std::vector<GCodeNode>& nodes);
}
