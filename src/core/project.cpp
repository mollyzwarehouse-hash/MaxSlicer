#include "project.hpp"
#include <algorithm>
#include <iomanip>
#include <fstream>
#include <stdexcept>

namespace ms::project_io {
void save(const std::filesystem::path& path,const std::vector<MeshModel>& models,const PrintSettings& s) {
    std::ofstream f(path); if(!f)throw std::runtime_error("Could not create project file.");
    f<<"MAXSLICE_NATIVE 6\n"<<s.materialIndex<<' '<<s.qualityIndex<<' '<<s.nozzle<<' '<<s.infill<<' '<<s.walls<<' '<<s.wallSpeed<<' '<<s.infillSpeed<<' '<<s.travelSpeed<<' '<<s.brim<<' '<<s.supports<<' '<<s.supportsBuildPlateOnly<<' '<<s.supportAngle<<' '
     <<s.nozzleTemperature<<' '<<s.firstLayerNozzleTemperature<<' '<<s.bedTemperature<<' '<<s.firstLayerBedTemperature<<' '
     <<s.coolingEnabled<<' '<<s.fanOffFirstLayers<<' '<<s.minFanSpeed<<' '<<s.maxFanSpeed<<' '
     <<s.adaptiveFeatureTuning<<' '<<s.overhangTemperatureOffset<<' '<<s.bridgeTemperatureOffset<<' '
     <<s.overhangFlowPercent<<' '<<s.bridgeFlowPercent<<' '<<s.zOffset<<'\n';
    f<<models.size()<<'\n'<<std::setprecision(9);
    for(const auto& m:models) {
        const auto u8=m.source.u8string();const std::string sourceUtf8(reinterpret_cast<const char*>(u8.data()),u8.size());
        f<<std::quoted(sourceUtf8)<<' '<<std::quoted(m.name)<<' '
        <<m.position.x<<' '<<m.position.y<<' '<<m.position.z<<' '
        <<m.rotation.x<<' '<<m.rotation.y<<' '<<m.rotation.z<<' '
        <<m.scale.x<<' '<<m.scale.y<<' '<<m.scale.z<<' '<<m.visible<<'\n';
    }
    if(!f)throw std::runtime_error("Could not finish writing project file.");
}
void load(const std::filesystem::path& path,std::vector<MeshModel>& models,PrintSettings& s) {
    std::ifstream f(path); if(!f)throw std::runtime_error("Could not open project file.");
    std::string magic; int version{}; f>>magic>>version; if(magic!="MAXSLICE_NATIVE"||(version<2||version>6))throw std::runtime_error("Unsupported MaxSlice project version.");
    f>>s.materialIndex>>s.qualityIndex>>s.nozzle>>s.infill>>s.walls>>s.wallSpeed>>s.infillSpeed>>s.travelSpeed>>s.brim>>s.supports>>s.supportsBuildPlateOnly>>s.supportAngle;
    if(version>=3) {
        f>>s.nozzleTemperature>>s.firstLayerNozzleTemperature>>s.bedTemperature>>s.firstLayerBedTemperature
         >>s.coolingEnabled>>s.fanOffFirstLayers>>s.minFanSpeed>>s.maxFanSpeed
         >>s.adaptiveFeatureTuning>>s.overhangTemperatureOffset>>s.bridgeTemperatureOffset
         >>s.overhangFlowPercent>>s.bridgeFlowPercent;
    } else {
        const auto& material=materials().at(std::clamp(s.materialIndex,0,static_cast<int>(materials().size()-1)));
        s.nozzleTemperature=material.nozzle;
        s.firstLayerNozzleTemperature=material.firstNozzle;
        s.bedTemperature=material.bed;
        s.firstLayerBedTemperature=material.firstBed;
        s.minFanSpeed=material.fan;
    }
    if(version>=4) f>>s.zOffset;
    else s.zOffset=0.0f;
    if(version==5) {
        std::size_t nodeCount{};
        f>>nodeCount;
        if(!f||nodeCount>128) throw std::runtime_error("Project contains an invalid number of G-code nodes.");
        for(std::size_t i=0;i<nodeCount;i++) {
            int id{};
            bool afterPrint{};
            float x{},y{};
            std::string title,commands;
            f>>id>>afterPrint>>x>>y>>std::quoted(title)>>std::quoted(commands);
            if(!f||title.size()>64||commands.size()>8192)
                throw std::runtime_error("Invalid G-code node data in project file.");
        }
    }
    if(!f) throw std::runtime_error("Invalid print settings in project file.");
    std::size_t count{}; f>>count; if(count>10000)throw std::runtime_error("Project contains too many model entries.");
    std::vector<MeshModel> loaded; loaded.reserve(count);
    for(std::size_t i=0;i<count;i++) {
        std::string source,name; f>>std::quoted(source)>>std::quoted(name); if(!f)throw std::runtime_error("Invalid model entry in project file.");
        auto m=loadMesh(std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(source.data()),source.size()))); m.name=name;
        f>>m.position.x>>m.position.y>>m.position.z>>m.rotation.x>>m.rotation.y>>m.rotation.z>>m.scale.x>>m.scale.y>>m.scale.z>>m.visible;
        if(!f)throw std::runtime_error("Invalid transform in project file.");
        loaded.push_back(std::move(m));
    }
    models=std::move(loaded);
}
}
