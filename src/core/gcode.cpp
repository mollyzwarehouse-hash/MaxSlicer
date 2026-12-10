#include "gcode.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace ms {
namespace {
GCodeFeature parseFeature(std::string value) {
    std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(value.find("support")!=std::string::npos) return GCodeFeature::Support;
    if(value.find("bridge")!=std::string::npos) return GCodeFeature::Bridge;
    if(value.find("top")!=std::string::npos) return GCodeFeature::TopSurface;
    if(value.find("bottom")!=std::string::npos) return GCodeFeature::BottomSurface;
    if(value.find("solid infill")!=std::string::npos) return GCodeFeature::SolidInfill;
    if(value.find("infill")!=std::string::npos) return GCodeFeature::Infill;
    if(value.find("external perimeter")!=std::string::npos || value.find("outer wall")!=std::string::npos) return GCodeFeature::OuterWall;
    if(value.find("perimeter")!=std::string::npos || value.find("wall")!=std::string::npos) return GCodeFeature::InnerWall;
    return GCodeFeature::Other;
}
bool parseEstimatedTime(const std::string& line,double& seconds) {
    if(line.rfind(";TIME:",0)==0) {
        try {
            seconds=std::stod(line.substr(6));
            return seconds>=0.0;
        } catch(...) {
            return false;
        }
    }
    const auto marker=line.find("; estimated printing time");
    if(marker==std::string::npos) return false;
    const auto equals=line.find('=',marker);
    if(equals==std::string::npos) return false;
    std::istringstream stream(line.substr(equals+1));
    double amount=0.0,total=0.0;
    char unit{};
    bool found=false;
    while(stream>>amount>>unit) {
        switch(unit) {
            case 'd': total+=amount*86400.0;break;
            case 'h': total+=amount*3600.0;break;
            case 'm': total+=amount*60.0;break;
            case 's': total+=amount;break;
            default: return false;
        }
        found=true;
    }
    if(!found) return false;
    seconds=total;
    return true;
}
}
GCodeInfo parseGCode(const std::filesystem::path& path,std::size_t maxSegments) {
    std::ifstream f(path);
    if(!f) throw std::runtime_error("Could not read G-code file: "+path.string());

    GCodeInfo info;
    Vec3 pos{};
    float e=0.0f;
    bool absoluteXYZ=true;
    bool absoluteE=true;
    bool hasLayerComments=false;
    int explicitLayerCount=0;
    float lastObservedZ=0.0f;
    int observedLayerCount=0;
    GCodeFeature currentFeature=GCodeFeature::Other;
    float nozzleTemperature=0.0f;
    float feedrate=0.0f;
    std::string line;

    while(std::getline(f,line)) {
        double estimatedSeconds=0.0;
        if(parseEstimatedTime(line,estimatedSeconds)) {
            info.estimatedPrintTimeSeconds=estimatedSeconds;
            info.hasEstimatedPrintTime=true;
            info.isMotionTimeEstimate=false;
            continue;
        }
        if(line.rfind(";TYPE:",0)==0) {
            currentFeature=parseFeature(line.substr(6));
            continue;
        }
        // PrusaSlicer and many Marlin-derived slicers emit one of these markers.
        if(line.rfind(";LAYER:",0)==0) {
            hasLayerComments=true;
            try {
                const int layer=std::stoi(line.substr(7));
                explicitLayerCount=std::max(explicitLayerCount,layer+1);
            } catch(...) {}
            continue;
        }
        if(line.rfind(";LAYER_CHANGE",0)==0) {
            hasLayerComments=true;
            ++explicitLayerCount;
            continue;
        }
        if(line.empty()||line[0]==';'||line[0]=='(') continue;

        // Strip inline comments before tokenizing command arguments.
        if(const auto comment=line.find(';');comment!=std::string::npos) line.resize(comment);
        std::istringstream ss(line);
        std::string cmd;
        ss>>cmd;
        if(cmd.empty()) continue;

        if(cmd=="G90") { absoluteXYZ=true; continue; }
        if(cmd=="G91") { absoluteXYZ=false; continue; }
        if(cmd=="M82") { absoluteE=true; continue; }
        if(cmd=="M83") { absoluteE=false; continue; }
        if(cmd=="M104"||cmd=="M109") {
            std::string token;
            while(ss>>token) {
                if(token.size()<2||token[0]!='S') continue;
                try {
                    nozzleTemperature=std::stof(token.substr(1));
                    if(nozzleTemperature>0.0f) {
                        if(!info.hasNozzleTemperature) {
                            info.minNozzleTemperature=nozzleTemperature;
                            info.maxNozzleTemperature=nozzleTemperature;
                            info.hasNozzleTemperature=true;
                        } else {
                            info.minNozzleTemperature=std::min(info.minNozzleTemperature,nozzleTemperature);
                            info.maxNozzleTemperature=std::max(info.maxNozzleTemperature,nozzleTemperature);
                        }
                    }
                } catch(...) {}
                break;
            }
            continue;
        }

        if(cmd=="G92") {
            // Reset the current coordinate system; common after E retractions and
            // at layer boundaries in Marlin-compatible output.
            std::string tok;
            while(ss>>tok) {
                if(tok.size()<2) continue;
                try {
                    const float value=std::stof(tok.substr(1));
                    switch(tok[0]) {
                        case 'X': pos.x=value; break;
                        case 'Y': pos.y=value; break;
                        case 'Z': pos.z=value; break;
                        case 'E': e=value; break;
                        default: break;
                    }
                } catch(...) {}
            }
            info.maxZ=std::max(info.maxZ,pos.z);
            continue;
        }

        if(cmd!="G0"&&cmd!="G00"&&cmd!="G1"&&cmd!="G01") continue;
        Vec3 next=pos;
        float nextE=e;
        bool hasE=false;
        std::string tok;
        while(ss>>tok) {
            if(tok.size()<2) continue;
            try {
                const float value=std::stof(tok.substr(1));
                switch(tok[0]) {
                    case 'X': next.x=absoluteXYZ?value:pos.x+value; break;
                    case 'Y': next.y=absoluteXYZ?value:pos.y+value; break;
                    case 'Z': next.z=absoluteXYZ?value:pos.z+value; break;
                    case 'E': nextE=absoluteE?value:e+value;hasE=true;break;
                    case 'F': feedrate=value;break;
                    default: break;
                }
            } catch(...) {}
        }

        const bool moved=(pos.x!=next.x||pos.y!=next.y||pos.z!=next.z);
        const float extrusionDelta=nextE-e;
        const bool extruding=hasE&&extrusionDelta>0.00001f;
        if(moved&&feedrate>0.0f) {
            const float dx=next.x-pos.x,dy=next.y-pos.y,dz=next.z-pos.z;
            info.motionTimeSeconds+=std::sqrt(dx*dx+dy*dy+dz*dz)*60.0/feedrate;
        }
        if(extruding) info.filamentMm+=extrusionDelta;
        if(hasE) e=nextE;
        if(moved) {
            ++info.moves;
            info.pathBounds.include(pos);
            info.pathBounds.include(next);
            if(info.segments.size()<maxSegments)
                info.segments.push_back({pos,next,extruding,next.z,extruding?currentFeature:GCodeFeature::Travel,nozzleTemperature});
            else info.previewTruncated=true;
        }
        if(next.z>lastObservedZ+0.001f) {
            lastObservedZ=next.z;
            ++observedLayerCount;
        }
        pos=next;
        info.maxZ=std::max(info.maxZ,pos.z);
    }

    info.layers=hasLayerComments?explicitLayerCount:observedLayerCount;
    if(info.layers==0&&info.maxZ>0.0f) info.layers=1;
    if(!info.hasEstimatedPrintTime&&info.motionTimeSeconds>0.0) {
        info.estimatedPrintTimeSeconds=info.motionTimeSeconds;
        info.hasEstimatedPrintTime=true;
        info.isMotionTimeEstimate=true;
    }
    return info;
}

std::vector<GCodeNode> buildGCodeNodeGraph(const std::filesystem::path& path) {
    std::error_code error;
    const auto fileSize=std::filesystem::file_size(path,error);
    if(error) throw std::runtime_error("Could not inspect sliced G-code file: "+path.string());
    std::ifstream input(path,std::ios::binary);
    if(!input) throw std::runtime_error("Could not read sliced G-code file: "+path.string());

    std::vector<GCodeNode> nodes;
    std::uint64_t chunkStart=0;
    std::string chunkTitle="Print setup",line;
    int layer=-1;
    bool featureActive=false,pendingLayer=false;
    std::map<int,std::size_t> layerNodeCounts;
    auto appendNode=[&](const std::string& title,std::uint64_t start,std::uint64_t end,int nodeLayer) {
        if(end<=start) return;
        if(nodes.size()>=10000) throw std::runtime_error("The sliced file has too many feature sections for the node editor.");
        GCodeNode node;
        node.id=static_cast<int>(nodes.size());
        node.title=title;
        node.sourceOffset=start;
        node.sourceLength=end-start;
        node.layer=nodeLayer;
        node.x=50.0f+static_cast<float>(layerNodeCounts[nodeLayer]++)*280.0f;
        node.y=100.0f;
        nodes.push_back(std::move(node));
    };
    while(true) {
        const auto start=input.tellg();
        if(start<0||!std::getline(input,line)) break;
        const auto lineStart=static_cast<std::uint64_t>(start);
        if(line.rfind(";LAYER_CHANGE",0)==0) {
            if(featureActive) {
                appendNode(chunkTitle,chunkStart,lineStart,layer);
                chunkStart=lineStart;
                featureActive=false;
            } else if(!pendingLayer) {
                appendNode("Print setup",chunkStart,lineStart,-1);
                chunkStart=lineStart;
            }
            layer=layer<0?0:layer+1;
            pendingLayer=true;
            continue;
        }
        if(line.rfind(";LAYER:",0)==0) {
            if(featureActive) {
                appendNode(chunkTitle,chunkStart,lineStart,layer);
                chunkStart=lineStart;
                featureActive=false;
            } else if(!pendingLayer) {
                appendNode("Print setup",chunkStart,lineStart,-1);
                chunkStart=lineStart;
            }
            try { layer=std::stoi(line.substr(7)); } catch(...) {}
            pendingLayer=true;
            continue;
        }
        if(line.rfind(";TYPE:",0)==0) {
            if(featureActive) {
                appendNode(chunkTitle,chunkStart,lineStart,layer);
                chunkStart=lineStart;
            } else if(!pendingLayer) {
                appendNode("Print setup",chunkStart,lineStart,-1);
                chunkStart=lineStart;
            }
            std::string feature=line.substr(6);
            const auto first=feature.find_first_not_of(" \t\r");
            const auto last=feature.find_last_not_of(" \t\r");
            if(first==std::string::npos) feature="Other";
            else feature=feature.substr(first,last-first+1);
            chunkTitle="Layer "+std::to_string(std::max(layer,0))+" - "+feature;
            featureActive=true;
            pendingLayer=false;
        }
    }
    if(input.bad()) throw std::runtime_error("Failed while reading sliced G-code for the node editor.");
    appendNode(featureActive?chunkTitle:"Print setup",chunkStart,fileSize,
               featureActive||pendingLayer?layer:-1);
    return nodes;
}

std::string readGCodeNode(const std::filesystem::path& path,GCodeNode& node) {
    if(node.commandsLoaded) return node.commands;
    if(node.sourceLength>MaxEditableGCodeNodeBytes)
        throw std::runtime_error("This feature section is larger than the 1 MiB editor limit and cannot be loaded safely.");
    std::ifstream input(path,std::ios::binary);
    if(!input) throw std::runtime_error("Could not read sliced G-code file: "+path.string());
    if(node.sourceOffset>static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max()))
        throw std::runtime_error("G-code node offset exceeds the local file API limit.");
    input.seekg(static_cast<std::streamoff>(node.sourceOffset),std::ios::beg);
    if(!input) throw std::runtime_error("Could not seek to the selected feature section.");
    std::string commands(static_cast<std::size_t>(node.sourceLength),'\0');
    input.read(commands.data(),static_cast<std::streamsize>(commands.size()));
    if(input.gcount()!=static_cast<std::streamsize>(commands.size()))
        throw std::runtime_error("Could not read the complete selected feature section.");
    node.commands=std::move(commands);
    node.commandsLoaded=true;
    return node.commands;
}

void writeGCodeNodeEdits(const std::filesystem::path& source,const std::filesystem::path& destination,
                         const std::vector<GCodeNode>& nodes) {
    std::error_code error;
    const auto fileSize=std::filesystem::file_size(source,error);
    if(error) throw std::runtime_error("Could not inspect sliced G-code file: "+source.string());
    std::ifstream input(source,std::ios::binary);
    if(!input) throw std::runtime_error("Could not read sliced G-code file: "+source.string());
    std::ofstream output(destination,std::ios::binary|std::ios::trunc);
    if(!output) throw std::runtime_error("Could not create edited G-code temporary file: "+destination.string());
    std::array<char,65536> buffer{};
    std::uint64_t offset=0;
    for(const auto& node:nodes) {
        if(node.sourceOffset!=offset||node.sourceLength>fileSize-offset)
            throw std::runtime_error("The feature graph no longer matches the original sliced G-code file.");
        if(node.modified) {
            if(node.commands.size()>MaxEditableGCodeNodeBytes)
                throw std::runtime_error("Edited feature section exceeds the 1 MiB editor limit.");
            output.write(node.commands.data(),static_cast<std::streamsize>(node.commands.size()));
        } else {
            input.clear();
            input.seekg(static_cast<std::streamoff>(offset),std::ios::beg);
            std::uint64_t remaining=node.sourceLength;
            while(remaining>0) {
                const auto amount=static_cast<std::streamsize>(std::min<std::uint64_t>(remaining,buffer.size()));
                input.read(buffer.data(),amount);
                if(input.gcount()!=amount) throw std::runtime_error("Could not copy an untouched feature section.");
                output.write(buffer.data(),amount);
                remaining-=static_cast<std::uint64_t>(amount);
            }
        }
        offset+=node.sourceLength;
    }
    if(offset!=fileSize) throw std::runtime_error("The feature graph does not cover the complete sliced G-code file.");
    output.flush();
    if(!output) throw std::runtime_error("Failed to finish writing edited G-code.");
}
}
