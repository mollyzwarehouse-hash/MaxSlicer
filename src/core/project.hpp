#pragma once
#include "mesh.hpp"
#include "profile.hpp"
#include <filesystem>
#include <vector>

namespace ms::project_io {
void save(const std::filesystem::path& path,const std::vector<MeshModel>& models,const PrintSettings& settings);
void load(const std::filesystem::path& path,std::vector<MeshModel>& models,PrintSettings& settings);
}
