#pragma once
#include "math.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ms {
struct MeshModel {
    std::uint64_t id{};
    std::string name;
    std::filesystem::path source;
    std::vector<Vec3> vertices;       // Triangle soup; three vertices per face.
    Vec3 position{};                  // X/Y are bed coordinates; Z is height.
    Vec3 rotation{};                  // Degrees.
    Vec3 scale{1,1,1};
    bool visible{true};
    bool selected{false};
    Bounds localBounds;
    Bounds worldBounds() const;
    std::vector<Vec3> transformedVertices() const;
};

MeshModel loadMesh(const std::filesystem::path& path);
void writeCombinedBinaryStl(const std::vector<MeshModel>& models, const std::filesystem::path& path);
std::vector<std::string> checkBuildVolume(const std::vector<MeshModel>& models);
void centerOnBed(MeshModel& model);
void dropToBed(MeshModel& model);
void arrangeModels(std::vector<MeshModel>& models);
bool orientForPrint(MeshModel& model);
std::size_t addRandomCopies(std::vector<MeshModel>& models,std::size_t sourceIndex,int copyCount);
std::size_t addOrientedCopies(std::vector<MeshModel>& models,std::size_t sourceIndex,int copyCount);
}
