#include "profile.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <map>
#include <sstream>
#include <string>

namespace ms {
const std::vector<Material>& materials() {
    static const std::vector<Material> data={
        {"PLA",210,60,210,60,100,12}, {"PETG",240,80,245,80,45,8},
        {"ABS",250,100,255,100,10,8}, {"ASA",255,100,260,100,10,8},
        {"TPU",225,50,225,50,50,3}, {"PC",270,100,275,100,20,6},
        {"ASA-CF",265,100,270,100,15,6}
    }; return data;
}
const std::vector<const char*>& qualityNames() {
    static const std::vector<const char*> q={"Draft / 0.28 mm","Standard / 0.20 mm","Fine / 0.12 mm"}; return q;
}
std::string buildPrusaSlicerConfig(const PrintSettings& s) {
    const auto& m=materials().at(std::clamp(s.materialIndex,0,static_cast<int>(materials().size()-1)));
    const int q=std::clamp(s.qualityIndex,0,2); const float layer=q==0?0.28f:(q==1?0.20f:0.12f);
    const float first=q==0?0.28f:(q==1?0.24f:0.20f); const int top=q==2?5:(q==1?4:3);
    auto n=[](float v){ return std::to_string(v); };
    const std::string start=R"(G28\nG0 X298 Y7 Z50 F3600\nM190 S[first_layer_bed_temperature]\nM109 S[first_layer_temperature]\nG92 E-19\nG0 Y7 Z0.3 F3600\nG1 X7 E0 F2400)";
    const std::string end=R"(M104 S0\nM140 S0\n;Retract the filament\nG92 E0\nG1 E-3 F300\nG28\nM84)";
    std::map<std::string,std::string> v={
        {"printer_technology","FFF"},{"printer_model","X-MAX"},{"printer_variant",n(s.nozzle)},
        {"printer_notes","QIDI X-MAX Original; 300 x 250 x 300 mm; single extruder; 1.75 mm filament; Marlin G-code."},
        {"gcode_flavor","marlin"},{"bed_shape","0x0,300x0,300x250,0x250"},
        {"max_print_height","300"},{"nozzle_diameter",n(s.nozzle)},{"filament_diameter","1.75"},
        {"extruder_offset","0x0"},{"use_relative_e_distances","0"},{"use_volumetric_e","0"},{"single_extruder_multi_material","0"},
        {"start_gcode",start},{"end_gcode",end},{"z_offset",n(s.zOffset)},{"machine_limits_usage","time_estimate_only"},
        {"machine_max_feedrate_x","200,200"},{"machine_max_feedrate_y","200,200"},{"machine_max_feedrate_z","15,15"},
        {"machine_max_feedrate_e","50,50"},{"machine_max_acceleration_x","1200,1200"},{"machine_max_acceleration_y","1000,1000"},
        {"machine_max_acceleration_z","100,100"},{"machine_max_acceleration_e","5000,5000"},
        {"machine_max_acceleration_extruding","800,800"},{"machine_max_acceleration_retracting","1000,1000"},
        {"machine_max_acceleration_travel","1000,1000"},{"machine_max_jerk_x","10,10"},{"machine_max_jerk_y","10,10"},
        {"machine_max_jerk_z","0.4,0.4"},{"machine_max_jerk_e","5,5"},{"retract_length","2"},
        {"retract_speed","35"},{"deretract_speed","30"},{"filament_type",m.name},
        {"temperature",std::to_string(s.nozzleTemperature)},{"first_layer_temperature",std::to_string(s.firstLayerNozzleTemperature)},
        {"bed_temperature",std::to_string(s.bedTemperature)},{"first_layer_bed_temperature",std::to_string(s.firstLayerBedTemperature)},
        {"extrusion_multiplier","1"},{"filament_max_volumetric_speed",n(m.maxVolumetric)},
        {"cooling",s.coolingEnabled?"1":"0"},{"fan_always_on",s.coolingEnabled?"1":"0"},
        {"disable_fan_first_layers",std::to_string(s.fanOffFirstLayers)},
        {"min_fan_speed",std::to_string(s.coolingEnabled?s.minFanSpeed:0)},
        {"max_fan_speed",std::to_string(s.coolingEnabled?s.maxFanSpeed:0)},
        {"layer_height",n(layer)},{"first_layer_height",n(first)},{"perimeters",std::to_string(s.walls)},
        {"top_solid_layers",std::to_string(top)},{"bottom_solid_layers",std::to_string(top)},
        {"fill_density",n(s.infill)+"%"},{"fill_pattern","gyroid"},{"external_perimeter_speed","30"},
        {"perimeter_speed",n(s.wallSpeed)},{"infill_speed",n(s.infillSpeed)},{"solid_infill_speed","45"},
        {"top_solid_infill_speed","30"},{"travel_speed",n(s.travelSpeed)},{"first_layer_speed","20"},
        {"overhangs","1"},{"support_material",s.supports?"1":"0"},{"support_material_auto","1"},
        {"support_material_threshold",std::to_string(s.supportAngle)},{"support_material_style","snug"},
        {"support_material_buildplate_only",s.supportsBuildPlateOnly?"1":"0"},
        {"support_material_contact_distance","0.2"},{"brim_width",n(s.brim)},{"skirts","1"},
        {"skirt_distance","4"},{"skirt_height","1"},{"avoid_crossing_perimeters","0"},
        {"seam_position","aligned"},{"elefant_foot_compensation","0.15"}
    };
    std::string out="# MaxSlice Native - QIDI X-MAX Original profile\n# 300 x 250 x 300 mm; single nozzle; Marlin G-code\n";
    for(const auto& [key,value]:v) out+=key+" = "+value+"\n";
    return out;
}
void writePrusaSlicerConfig(const PrintSettings& s,const std::filesystem::path& p) {
    std::ofstream f(p,std::ios::binary); if(!f)throw std::runtime_error("Cannot write printer profile: "+p.string());
    const auto data=buildPrusaSlicerConfig(s); f.write(data.data(),static_cast<std::streamsize>(data.size()));
    if(!f)throw std::runtime_error("Failed to finish writing printer profile.");
}

void rewriteAdaptiveFeatureGCode(const std::filesystem::path& input,const std::filesystem::path& output,const PrintSettings& settings) {
    std::ifstream source(input);
    if(!source) throw std::runtime_error("Cannot read G-code for adaptive feature adjustments: "+input.string());
    std::ofstream adjusted(output,std::ios::binary|std::ios::trunc);
    if(!adjusted) throw std::runtime_error("Cannot create adjusted G-code file: "+output.string());
    int baseTemperature=std::clamp(settings.firstLayerNozzleTemperature,150,300);
    int currentTemperature=baseTemperature;
    int currentFlow=100;
    int featureTemperatureOffset=0;
    bool nozzleShutdown=false;
    std::string line;
    while(std::getline(source,line)) {
        std::string command=line;
        std::transform(command.begin(),command.end(),command.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
        std::istringstream commandStream(command);
        std::string commandName,parameter;
        commandStream>>commandName;
        int requestedTemperature=-1;
        if(commandName=="M104"||commandName=="M109") {
            while(commandStream>>parameter) {
                if(parameter.size()>1&&parameter[0]=='S') {
                    std::istringstream value(parameter.substr(1));
                    if(value>>requestedTemperature) break;
                }
            }
        }
        if(requestedTemperature==0) {
            if(currentFlow!=100) {
                adjusted<<"M221 S100\n";
                currentFlow=100;
            }
            nozzleShutdown=true;
        }
        adjusted<<line<<'\n';
        if(requestedTemperature>0) {
            baseTemperature=std::clamp(requestedTemperature,150,300);
            currentTemperature=requestedTemperature;
            if(featureTemperatureOffset!=0) {
                currentTemperature=std::clamp(baseTemperature+featureTemperatureOffset,150,300);
                adjusted<<"M104 S"<<currentTemperature<<'\n';
            }
        }
        if(line.rfind(";TYPE:",0)==0) {
            std::string type=line.substr(6);
            std::transform(type.begin(),type.end(),type.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            const bool bridge=type.find("bridge")!=std::string::npos;
            const bool overhang=type.find("overhang")!=std::string::npos;
            featureTemperatureOffset=bridge?settings.bridgeTemperatureOffset:(overhang?settings.overhangTemperatureOffset:0);
            const int temperature=std::clamp(baseTemperature+featureTemperatureOffset,150,300);
            const int flow=std::clamp(bridge?settings.bridgeFlowPercent:(overhang?settings.overhangFlowPercent:100),50,120);
            if(temperature!=currentTemperature) {
                adjusted<<"M104 S"<<temperature<<'\n';
                currentTemperature=temperature;
            }
            if(flow!=currentFlow) {
                adjusted<<"M221 S"<<flow<<'\n';
                currentFlow=flow;
            }
        }
    }
    if(!source.eof()) throw std::runtime_error("Failed while reading G-code for adaptive feature adjustments.");
    if(!nozzleShutdown&&currentTemperature!=baseTemperature) adjusted<<"M104 S"<<baseTemperature<<'\n';
    if(currentFlow!=100) adjusted<<"M221 S100\n";
    if(!adjusted) throw std::runtime_error("Failed to write adjusted G-code file.");
}
}
