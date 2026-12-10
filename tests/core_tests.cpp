#include "core/mesh.hpp"
#include "core/profile.hpp"
#include "core/gcode.hpp"
#include "core/project.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main() {
    using namespace ms;
    const auto dir=std::filesystem::temp_directory_path()/"maxslice_native_tests";
    std::filesystem::create_directories(dir);
    const auto stl=dir/"cube.stl";
    {
        std::ofstream f(stl);
        f<<"solid test\n"
         <<"facet normal 0 0 1\n outer loop\n vertex 0 0 0\n vertex 10 0 0\n vertex 0 10 0\n endloop\nendfacet\n"
         <<"facet normal 0 0 1\n outer loop\n vertex 10 0 0\n vertex 10 10 0\n vertex 0 10 0\n endloop\nendfacet\nendsolid test\n";
    }
    auto m=loadMesh(stl);assert(m.vertices.size()==6);assert(std::abs(m.localBounds.size().x-10)<0.001f);
    centerOnBed(m);auto b=m.worldBounds();assert(std::abs(b.center().x-150)<0.001f);assert(std::abs(b.center().y-125)<0.001f);assert(std::abs(b.min.z)<0.001f);
    MeshModel prism;
    prism.id=9001;prism.name="prism";prism.position={150,125,10};prism.rotation={23,17,31};
    const Vec3 p000{0,0,0},p100{10,0,0},p010{0,20,0},p110{10,20,0};
    const Vec3 p001{0,0,2},p101{10,0,2},p011{0,20,2},p111{10,20,2};
    auto addFace=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 d) {
        for(const auto& vertex:{a,b,c,a,c,d}) {
            prism.vertices.push_back(vertex);
            prism.localBounds.include(vertex);
        }
    };
    addFace(p000,p010,p110,p100);addFace(p001,p101,p111,p011);
    addFace(p000,p100,p101,p001);addFace(p010,p011,p111,p110);
    addFace(p000,p001,p011,p010);addFace(p100,p110,p111,p101);
    assert(orientForPrint(prism));
    const auto orientedBounds=prism.worldBounds();
    assert(std::abs(orientedBounds.min.z)<0.001f);
    assert(std::abs(orientedBounds.size().z-2.0f)<0.01f);
    std::vector<MeshModel> randomCopies{prism};
    assert(addRandomCopies(randomCopies,0,3)==3);
    assert(randomCopies.size()==4);assert(checkBuildVolume(randomCopies).empty());
    for(std::size_t i=0;i<randomCopies.size();i++) for(std::size_t j=i+1;j<randomCopies.size();j++) {
        const auto first=randomCopies[i].worldBounds(),second=randomCopies[j].worldBounds();
        assert(first.max.x+1.9f<=second.min.x||second.max.x+1.9f<=first.min.x||
               first.max.y+1.9f<=second.min.y||second.max.y+1.9f<=first.min.y);
    }
    std::vector<MeshModel> orientedCopies{prism};
    assert(addOrientedCopies(orientedCopies,0,3)==3);
    assert(orientedCopies.size()==4);assert(checkBuildVolume(orientedCopies).empty());
    for(std::size_t i=0;i<orientedCopies.size();i++) for(std::size_t j=i+1;j<orientedCopies.size();j++) {
        const auto first=orientedCopies[i].worldBounds(),second=orientedCopies[j].worldBounds();
        assert(first.max.x+1.9f<=second.min.x||second.max.x+1.9f<=first.min.x||
               first.max.y+1.9f<=second.min.y||second.max.y+1.9f<=first.min.y);
    }
    // Binary STL path: the importer reads fixed-size triangle records in chunks.
    const auto binaryStl=dir/"binary.stl";
    {std::ofstream f(binaryStl,std::ios::binary);char header[80]{};std::uint32_t count=1;f.write(header,80);f.write(reinterpret_cast<const char*>(&count),4);float record[12]={0,0,1,0,0,0,5,0,0,0,5,0};f.write(reinterpret_cast<const char*>(record),sizeof(record));std::uint16_t attr=0;f.write(reinterpret_cast<const char*>(&attr),2);}
    auto binary=loadMesh(binaryStl);assert(binary.vertices.size()==3);assert(std::abs(binary.localBounds.size().x-5)<0.001f);
    const auto obj=dir/"triangle.OBJ";
    {std::ofstream f(obj);f<<"v 0 0 0\nv 10 0 0\nv 10 10 0\nv 0 10 0\nf -4 -3 -2 -1\n";}
    auto importedObj=loadMesh(obj);assert(importedObj.vertices.size()==6);assert(importedObj.id!=0);assert(std::abs(importedObj.localBounds.size().x-10)<0.001f);
    // The cheap world-bounds path must agree with transformed mesh vertices.
    m.rotation={17.0f,31.0f,9.0f};auto fastBounds=m.worldBounds();Bounds scanned;for(const auto& v:m.transformedVertices())scanned.include(v);assert(std::abs(fastBounds.min.x-scanned.min.x)<0.001f);assert(std::abs(fastBounds.max.y-scanned.max.y)<0.001f);m.rotation={};centerOnBed(m);
    std::vector<MeshModel> plate{m};assert(checkBuildVolume(plate).empty());
    plate[0].position.x=400;assert(!checkBuildVolume(plate).empty());plate[0].position.x=m.position.x;
    std::vector<MeshModel> arranged{m,m};arrangeModels(arranged);assert(checkBuildVolume(arranged).empty());assert(arranged[1].worldBounds().min.x>arranged[0].worldBounds().max.x);const auto arrangedCenter=(arranged[0].worldBounds().center()+arranged[1].worldBounds().center())*0.5f;assert(std::abs(arrangedCenter.x-150.0f)<0.001f);assert(std::abs(arrangedCenter.y-125.0f)<0.001f);
    const auto merged=dir/"combined.stl";writeCombinedBinaryStl(plate,merged);assert(std::filesystem::file_size(merged)==84+2*50);
    PrintSettings ps;ps.nozzleTemperature=218;ps.firstLayerNozzleTemperature=222;ps.zOffset=0.15f;ps.adaptiveFeatureTuning=true;ps.overhangTemperatureOffset=-7;ps.bridgeFlowPercent=85;const auto cfg=buildPrusaSlicerConfig(ps);assert(cfg.find("bed_shape = 0x0,300x0,300x250,0x250")!=std::string::npos);assert(cfg.find("gcode_flavor = marlin")!=std::string::npos);assert(cfg.find("printer_model = X-MAX")!=std::string::npos);assert(cfg.find("extruder_offset = 0x0")!=std::string::npos);assert(cfg.find("machine_limits_usage = time_estimate_only")!=std::string::npos);assert(cfg.find("temperature = 218")!=std::string::npos);assert(cfg.find("z_offset = 0.150000")!=std::string::npos);assert(cfg.find("start_gcode = G28\\nG0 X298 Y7 Z50 F3600\\nM190 S[first_layer_bed_temperature]\\nM109 S[first_layer_temperature]\\nG92 E-19\\nG0 Y7 Z0.3 F3600\\nG1 X7 E0 F2400")!=std::string::npos);assert(cfg.find("[machine_width]")==std::string::npos);assert(cfg.find("G1 X153")==std::string::npos);assert(cfg.find("G1 X298 E9.5")==std::string::npos);assert(cfg.find("end_gcode = M104 S0\\nM140 S0\\n;Retract the filament\\nG92 E0\\nG1 E-3 F300\\nG28\\nM84")!=std::string::npos);assert(cfg.find("machine_max_feedrate_x = 200,200")!=std::string::npos);assert(cfg.find("machine_max_feedrate_y = 200,200")!=std::string::npos);assert(cfg.find("machine_max_feedrate_z = 15,15")!=std::string::npos);assert(cfg.find("machine_max_acceleration_x = 1200,1200")!=std::string::npos);assert(cfg.find("machine_max_acceleration_y = 1000,1000")!=std::string::npos);assert(cfg.find("machine_max_jerk_z = 0.4,0.4")!=std::string::npos);assert(cfg.find("machine_max_jerk_e = 5,5")!=std::string::npos);
    const auto proj=dir/"test.maxslice";project_io::save(proj,plate,ps);std::vector<MeshModel> loaded;PrintSettings loadedSettings;project_io::load(proj,loaded,loadedSettings);assert(loaded.size()==1);assert(loaded[0].source==m.source);assert(loadedSettings.nozzleTemperature==218);assert(std::abs(loadedSettings.zOffset-0.15f)<0.0001f);assert(loadedSettings.adaptiveFeatureTuning);assert(loadedSettings.overhangTemperatureOffset==-7);assert(loadedSettings.bridgeFlowPercent==85);
    const auto legacyV3Proj=dir/"legacy-v3.maxslice";{std::ofstream f(legacyV3Proj);f<<"MAXSLICE_NATIVE 3\n0 1 0.4 15 3 45 55 100 0 0 1 45 210 210 60 60 1 2 100 100 0 -5 -5 90 90\n0\n";}std::vector<MeshModel> legacyV3Models;PrintSettings legacyV3Settings;legacyV3Settings.zOffset=0.25f;project_io::load(legacyV3Proj,legacyV3Models,legacyV3Settings);assert(legacyV3Models.empty());assert(legacyV3Settings.zOffset==0.0f);
    const auto legacyProj=dir/"legacy.maxslice";{std::ofstream f(legacyProj);f<<"MAXSLICE_NATIVE 2\n1 1 0.4 15 3 45 55 100 0 0 1 45\n0\n";}std::vector<MeshModel> legacyModels;PrintSettings legacySettings;legacySettings.zOffset=0.25f;project_io::load(legacyProj,legacyModels,legacySettings);assert(legacyModels.empty());assert(legacySettings.nozzleTemperature==240);assert(legacySettings.bedTemperature==80);assert(legacySettings.zOffset==0.0f);
    const auto gc=dir/"test.gcode";{std::ofstream f(gc);f<<"M104 S205\nM82\nG1 X0 Y0 Z0.2 E0\nG1 X10 Y0 E1\nG1 X10 Y10 E2\nM104 S218\nG1 X20 Y10 F3000\n;LAYER:2\nG1 Z0.4 E2\n";}
    auto parsed=parseGCode(gc);assert(parsed.moves>=3);assert(parsed.segments.size()>=4);assert(parsed.layers==3);assert(parsed.maxZ>0.39f);assert(parsed.hasNozzleTemperature);assert(parsed.minNozzleTemperature==205);assert(parsed.maxNozzleTemperature==218);assert(parsed.segments[0].nozzleTemperature==205);assert(parsed.segments[3].nozzleTemperature==218);
    const auto nodeSource=dir/"feature-nodes.gcode";const std::string sourceGcode=";generated header\n;LAYER_CHANGE\n;Z:0.2\n;TYPE:Perimeter\nG1 X1\n;TYPE:Infill\nG1 X2\n;LAYER_CHANGE\n;Z:0.4\n;TYPE:Top solid infill\nG1 X3\n";{std::ofstream f(nodeSource,std::ios::binary);f<<sourceGcode;}auto nodes=buildGCodeNodeGraph(nodeSource);assert(nodes.size()==4);assert(nodes[0].title=="Print setup");assert(nodes[1].title=="Layer 0 - Perimeter");assert(nodes[2].title=="Layer 0 - Infill");assert(nodes[3].title=="Layer 1 - Top solid infill");std::string reconstructed;for(auto& node:nodes)reconstructed+=readGCodeNode(nodeSource,node);assert(reconstructed==sourceGcode);nodes[2].commands=";TYPE:Infill\nG1 X22\n";nodes[2].commandsLoaded=true;nodes[2].modified=true;const auto nodeEdited=dir/"feature-nodes-edited.gcode";writeGCodeNodeEdits(nodeSource,nodeEdited,nodes);{std::ifstream f(nodeEdited,std::ios::binary);const std::string edited((std::istreambuf_iterator<char>(f)),{});assert(edited==";generated header\n;LAYER_CHANGE\n;Z:0.2\n;TYPE:Perimeter\nG1 X1\n;TYPE:Infill\nG1 X22\n;LAYER_CHANGE\n;Z:0.4\n;TYPE:Top solid infill\nG1 X3\n");}
    const auto markerlessGc=dir/"markerless.gcode";const std::string markerlessSource="G28\r\n; printer setup\r\nG1 X1\r\n";{std::ofstream f(markerlessGc,std::ios::binary);f<<markerlessSource;}auto markerlessNodes=buildGCodeNodeGraph(markerlessGc);assert(markerlessNodes.size()==1);assert(markerlessNodes[0].title=="Print setup");assert(readGCodeNode(markerlessGc,markerlessNodes[0])==markerlessSource);
    const auto timedGc=dir/"timed.gcode";{std::ofstream f(timedGc);f<<"; estimated printing time (normal mode) = 1h 2m 3s\nG1 X10 F600\n";}auto timed=parseGCode(timedGc);assert(timed.hasEstimatedPrintTime);assert(!timed.isMotionTimeEstimate);assert(timed.estimatedPrintTimeSeconds==3723.0);
    const auto secondsGc=dir/"seconds.gcode";{std::ofstream f(secondsGc);f<<";TIME:3600\n";}const auto seconds=parseGCode(secondsGc);assert(seconds.hasEstimatedPrintTime);assert(seconds.estimatedPrintTimeSeconds==3600.0);
    const auto longGc=dir/"limited.gcode";{std::ofstream f(longGc);for(int x=1;x<=20;x++)f<<"G1 X"<<x<<" F600\n";}const auto limited=parseGCode(longGc,4);assert(limited.moves==20);assert(limited.segments.size()==4);assert(limited.segments.back().to.x==4);assert(limited.pathBounds.max.x==20);assert(limited.previewTruncated);
    const auto featureGc=dir/"features.gcode";{std::ofstream f(featureGc);f<<"G90\nM83\n;TYPE:External perimeter\nG1 X1 Y0 E1\n;TYPE:Top solid infill\nG1 X2 Y0 E1\n;TYPE:Bottom solid infill\nG1 X3 Y0 E1\nG1 X4 Y0\n";}
    auto features=parseGCode(featureGc);assert(features.segments.size()==4);assert(features.segments[0].feature==GCodeFeature::OuterWall);assert(features.segments[1].feature==GCodeFeature::TopSurface);assert(features.segments[2].feature==GCodeFeature::BottomSurface);assert(!features.segments[3].extrusion&&features.segments[3].feature==GCodeFeature::Travel);
    const auto adaptiveGc=dir/"adaptive.gcode";{std::ofstream f(adaptiveGc);f<<"M104 S218\n;TYPE:Overhang perimeter\nG1 X1 Y0 E1\n;TYPE:Bridge infill\nG1 X2 Y0 E2\n;TYPE:External perimeter\nG1 X3 Y0 E3\nM104 S0\n";}
    const auto adjustedGc=dir/"adaptive-adjusted.gcode";rewriteAdaptiveFeatureGCode(adaptiveGc,adjustedGc,ps);{std::ifstream f(adjustedGc);std::string adjusted((std::istreambuf_iterator<char>(f)),{});assert(adjusted.find("M104 S211")!=std::string::npos);assert(adjusted.find("M221 S90")!=std::string::npos);assert(adjusted.find("M104 S213")!=std::string::npos);assert(adjusted.find("M221 S85")!=std::string::npos);assert(adjusted.find("M221 S100")!=std::string::npos);const auto shutdown=adjusted.find("M104 S0\n");assert(shutdown!=std::string::npos);assert(adjusted.find("M104 S218\n",shutdown)==std::string::npos);}const auto adjustedPreview=parseGCode(adjustedGc);assert(adjustedPreview.hasNozzleTemperature);assert(adjustedPreview.minNozzleTemperature==211);assert(adjustedPreview.maxNozzleTemperature==218);assert(adjustedPreview.segments[0].nozzleTemperature==211);assert(adjustedPreview.segments[1].nozzleTemperature==213);assert(adjustedPreview.segments[2].nozzleTemperature==218);
    const auto relativeGc=dir/"relative.gcode";{std::ofstream f(relativeGc);f<<"G90\nM83\nG1 X1 E1\nG1 X2 E1\nG1 X3 E-0.5\nG1 X4 E0.25\nG92 E0\nG1 X5 E0.5 ; inline comment\nG91\nG1 X1 Z0.2 E0.25\n;LAYER_CHANGE\n";}auto relative=parseGCode(relativeGc);assert(std::abs(relative.filamentMm-3.0f)<0.001f);assert(relative.layers==1);assert(relative.maxZ>0.19f);
    std::filesystem::remove_all(dir);
    std::cout<<"MaxSlice Native core tests passed.\n";
    return 0;
}
