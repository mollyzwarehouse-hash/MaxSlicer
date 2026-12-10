#include "mesh.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <random>
#include <sstream>
#include <stdexcept>
#include <tuple>
#ifdef MAXSLICE_WITH_3MF
#include <miniz.h>
#include <miniz_zip.h>
#include <tinyxml2.h>
#endif

namespace ms {
namespace {
std::atomic_uint64_t nextId{1};
std::string lower(std::string s) { std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));}); return s; }
void addTriangle(MeshModel& m, Vec3 a, Vec3 b, Vec3 c) { m.vertices.push_back(a); m.vertices.push_back(b); m.vertices.push_back(c); m.localBounds.include(a); m.localBounds.include(b); m.localBounds.include(c); }
MeshModel loadStl(const std::filesystem::path& path) {
    MeshModel m; m.name=path.stem().string(); m.source=path;
    std::ifstream f(path,std::ios::binary); if(!f) throw std::runtime_error("Could not open STL file.");
    f.seekg(0,std::ios::end); const auto length=static_cast<std::uint64_t>(f.tellg()); f.seekg(0);
    char header[80]{}; f.read(header,80); std::uint32_t count=0; f.read(reinterpret_cast<char*>(&count),4);
    const bool binary = f && length == 84ull + 50ull*count;
    f.clear(); f.seekg(0);
    if(binary) {
        // Read triangle records in large chunks instead of issuing two tiny reads
        // per triangle. This matters for the multi-million-face meshes common in slicing.
        constexpr std::size_t recordBytes=50;
        constexpr std::size_t recordsPerChunk=32*1024;
        std::vector<unsigned char> chunk(recordsPerChunk*recordBytes);
        f.seekg(84);
        std::uint32_t remaining=count;
        while(remaining>0) {
            const std::size_t records=std::min<std::size_t>(remaining,recordsPerChunk);
            const std::size_t bytes=records*recordBytes;
            f.read(reinterpret_cast<char*>(chunk.data()),static_cast<std::streamsize>(bytes));
            if(static_cast<std::size_t>(f.gcount())!=bytes) throw std::runtime_error("STL ended unexpectedly.");
            for(std::size_t i=0;i<records;i++) {
                // A binary STL facet is exactly 50 bytes:
                // 12-byte normal, 36-byte (three float3) vertex payload, 2-byte attribute.
                // Copy ONLY the 36-byte vertex payload. Copying 48 bytes here used to
                // consume the attribute and bytes from the next facet's normal, then
                // treated those bytes as a third vertex. That made every face fan back
                // toward the origin and produced the long, exploding spikes in the viewport.
                float vertices[9]{};
                const auto* record = chunk.data() + i * recordBytes;
                std::memcpy(vertices, record + 12, sizeof(vertices));
                addTriangle(m,
                    {vertices[0], vertices[1], vertices[2]},
                    {vertices[3], vertices[4], vertices[5]},
                    {vertices[6], vertices[7], vertices[8]});
            }
            remaining-=static_cast<std::uint32_t>(records);
        }
    } else {
        f.close(); std::ifstream text(path); std::string word; std::vector<Vec3> tri;
        while(text>>word) if(lower(word)=="vertex") { Vec3 v; if(!(text>>v.x>>v.y>>v.z)) throw std::runtime_error("Invalid ASCII STL vertex."); tri.push_back(v); if(tri.size()==3){addTriangle(m,tri[0],tri[1],tri[2]);tri.clear();} }
    }
    if(m.vertices.empty()) throw std::runtime_error("STL contains no triangles.");
    return m;
}
int objIndex(const std::string& token, int count) {
    const auto slash=token.find('/'); const auto raw=token.substr(0,slash); if(raw.empty()) return -1;
    const int n=std::stoi(raw); return n>0 ? n-1 : count+n;
}
MeshModel loadObj(const std::filesystem::path& path) {
    MeshModel m; m.name=path.stem().string(); m.source=path;
    std::ifstream f(path); if(!f) throw std::runtime_error("Could not open OBJ file.");
    std::vector<Vec3> vertices; std::string line;
    while(std::getline(f,line)) {
        std::istringstream ss(line); std::string type; ss>>type;
        if(type=="v") { Vec3 v; if(ss>>v.x>>v.y>>v.z) vertices.push_back(v); }
        else if(type=="f") {
            std::vector<int> face; std::string tok; while(ss>>tok) { int idx=objIndex(tok,static_cast<int>(vertices.size())); if(idx<0||idx>=static_cast<int>(vertices.size())) throw std::runtime_error("OBJ face references an invalid vertex."); face.push_back(idx); }
            for(std::size_t i=1;i+1<face.size();i++) addTriangle(m,vertices[face[0]],vertices[face[i]],vertices[face[i+1]]);
        }
    }
    if(m.vertices.empty()) throw std::runtime_error("OBJ contains no faces.");
    return m;
}
#ifdef MAXSLICE_WITH_3MF
MeshModel load3mf(const std::filesystem::path& path) {
    mz_zip_archive zip{}; if(!mz_zip_reader_init_file(&zip,path.string().c_str(),0)) throw std::runtime_error("Could not open 3MF ZIP container.");
    size_t size=0; void* data=mz_zip_reader_extract_file_to_heap(&zip,"3D/3dmodel.model",&size,0); mz_zip_reader_end(&zip);
    if(!data) throw std::runtime_error("3MF does not contain 3D/3dmodel.model.");
    tinyxml2::XMLDocument doc; auto result=doc.Parse(static_cast<const char*>(data),size); mz_free(data);
    if(result!=tinyxml2::XML_SUCCESS) throw std::runtime_error("3MF model XML is invalid.");
    auto* root=doc.FirstChildElement("model"); if(!root) throw std::runtime_error("3MF model root is missing.");
    auto* resources=root->FirstChildElement("resources"); if(!resources) throw std::runtime_error("3MF resources are missing.");
    float unitScale=1.0f;
    if(const char* unit=root->Attribute("unit")) {
        const std::string u=lower(unit);
        if(u=="micron") unitScale=0.001f;
        else if(u=="millimeter") unitScale=1.0f;
        else if(u=="centimeter") unitScale=10.0f;
        else if(u=="inch") unitScale=25.4f;
        else if(u=="foot") unitScale=304.8f;
        else if(u=="meter") unitScale=1000.0f;
        else throw std::runtime_error("3MF uses an unsupported measurement unit.");
    }

    tinyxml2::XMLElement* object=nullptr;
    for(auto* candidate=resources->FirstChildElement("object");candidate;candidate=candidate->NextSiblingElement("object")) {
        if(candidate->FirstChildElement("mesh")) {
            object=candidate;
            break;
        }
    }
    if(!object) throw std::runtime_error("3MF contains no directly embedded mesh object.");
    auto* mesh=object->FirstChildElement("mesh");
    auto* meshVertices=mesh->FirstChildElement("vertices");
    auto* triangles=mesh->FirstChildElement("triangles");
    if(!meshVertices||!triangles) throw std::runtime_error("3MF mesh data is incomplete.");

    std::vector<Vec3> vertices;
    for(auto* vertex=meshVertices->FirstChildElement("vertex");vertex;vertex=vertex->NextSiblingElement("vertex")) {
        float x{},y{},z{};
        if(vertex->QueryFloatAttribute("x",&x)!=tinyxml2::XML_SUCCESS ||
           vertex->QueryFloatAttribute("y",&y)!=tinyxml2::XML_SUCCESS ||
           vertex->QueryFloatAttribute("z",&z)!=tinyxml2::XML_SUCCESS)
            throw std::runtime_error("3MF contains an invalid vertex.");
        vertices.push_back({x*unitScale,y*unitScale,z*unitScale});
    }

    MeshModel model;
    model.name=path.stem().string();
    model.source=path;
    for(auto* triangle=triangles->FirstChildElement("triangle");triangle;triangle=triangle->NextSiblingElement("triangle")) {
        unsigned int a{},b{},c{};
        if(triangle->QueryUnsignedAttribute("v1",&a)!=tinyxml2::XML_SUCCESS ||
           triangle->QueryUnsignedAttribute("v2",&b)!=tinyxml2::XML_SUCCESS ||
           triangle->QueryUnsignedAttribute("v3",&c)!=tinyxml2::XML_SUCCESS ||
           a>=vertices.size() || b>=vertices.size() || c>=vertices.size())
            throw std::runtime_error("3MF triangle references an invalid vertex.");
        addTriangle(model,vertices[a],vertices[b],vertices[c]);
    }
    if(model.vertices.empty()) throw std::runtime_error("3MF mesh contains no triangles.");
    return model;
}
#endif

Vec3 transformVertex(const MeshModel& model,const Vec3& vertex) {
    Vec3 transformed{vertex.x*model.scale.x,vertex.y*model.scale.y,vertex.z*model.scale.z};
    transformed=rotateXYZ(transformed,model.rotation);
    return transformed+model.position;
}
using RotationMatrix=std::array<std::array<float,3>,3>;
RotationMatrix multiply(const RotationMatrix& a,const RotationMatrix& b) {
    RotationMatrix result{};
    for(std::size_t row=0;row<3;row++) for(std::size_t column=0;column<3;column++)
        for(std::size_t k=0;k<3;k++) result[row][column]+=a[row][k]*b[k][column];
    return result;
}
RotationMatrix rotationMatrix(Vec3 degrees) {
    const float cx=std::cos(radians(degrees.x)),sx=std::sin(radians(degrees.x));
    const float cy=std::cos(radians(degrees.y)),sy=std::sin(radians(degrees.y));
    const float cz=std::cos(radians(degrees.z)),sz=std::sin(radians(degrees.z));
    const RotationMatrix rx{{{1,0,0},{0,cx,sx},{0,-sx,cx}}};
    const RotationMatrix ry{{{cy,0,-sy},{0,1,0},{sy,0,cy}}};
    const RotationMatrix rz{{{cz,sz,0},{-sz,cz,0},{0,0,1}}};
    return multiply(multiply(rx,ry),rz);
}
Vec3 transformDirection(const Vec3& direction,const RotationMatrix& rotation) {
    return {
        direction.x*rotation[0][0]+direction.y*rotation[1][0]+direction.z*rotation[2][0],
        direction.x*rotation[0][1]+direction.y*rotation[1][1]+direction.z*rotation[2][1],
        direction.x*rotation[0][2]+direction.y*rotation[1][2]+direction.z*rotation[2][2]
    };
}
float vectorLength(const Vec3& value) {
    return std::sqrt(value.x*value.x+value.y*value.y+value.z*value.z);
}
Vec3 normalized(const Vec3& value) {
    const float length=vectorLength(value);
    return length>1.0e-8f?value*(1.0f/length):Vec3{};
}
RotationMatrix alignDirection(const Vec3& source,const Vec3& target) {
    const Vec3 axisVector{
        source.y*target.z-source.z*target.y,
        source.z*target.x-source.x*target.z,
        source.x*target.y-source.y*target.x
    };
    const float sine=vectorLength(axisVector);
    const float cosine=std::clamp(source.x*target.x+source.y*target.y+source.z*target.z,-1.0f,1.0f);
    if(sine<1.0e-6f) {
        if(cosine>0.0f) return {{{1,0,0},{0,1,0},{0,0,1}}};
        Vec3 axis{source.y,-source.x,0.0f};
        if(vectorLength(axis)<1.0e-6f) axis={0.0f,source.z,-source.y};
        axis=normalized(axis);
        const float x=axis.x,y=axis.y,z=axis.z;
        return {{{2*x*x-1,2*x*y,2*x*z},
                 {2*x*y,2*y*y-1,2*y*z},
                 {2*x*z,2*y*z,2*z*z-1}}};
    }
    const Vec3 axis=axisVector*(1.0f/sine);
    const float x=axis.x,y=axis.y,z=axis.z;
    const float oneMinusCosine=1.0f-cosine;
    return {{{cosine+oneMinusCosine*x*x,oneMinusCosine*x*y+sine*z,oneMinusCosine*x*z-sine*y},
             {oneMinusCosine*x*y-sine*z,cosine+oneMinusCosine*y*y,oneMinusCosine*y*z+sine*x},
             {oneMinusCosine*x*z+sine*y,oneMinusCosine*y*z-sine*x,cosine+oneMinusCosine*z*z}}};
}
Vec3 eulerAngles(const RotationMatrix& rotation) {
    const float y=std::asin(std::clamp(-rotation[0][2],-1.0f,1.0f));
    const float cosineY=std::cos(y);
    float x{},z{};
    if(std::abs(cosineY)>1.0e-5f) {
        x=std::atan2(rotation[1][2],rotation[2][2]);
        z=std::atan2(rotation[0][1],rotation[0][0]);
    } else {
        z=std::atan2(-rotation[1][0],rotation[1][1]);
    }
    constexpr float degreesPerRadian=57.29577951308232f;
    return {x*degreesPerRadian,y*degreesPerRadian,z*degreesPerRadian};
}
Bounds boundsAtOrigin(const MeshModel& model) {
    MeshModel zeroPosition=model;
    zeroPosition.position={};
    return zeroPosition.worldBounds();
}
bool overlaps(const Bounds& a,const Bounds& b,float gap) {
    return a.min.x<b.max.x+gap&&a.max.x+gap>b.min.x&&
           a.min.y<b.max.y+gap&&a.max.y+gap>b.min.y;
}
bool placeAt(MeshModel& model,const std::vector<MeshModel>& models,float minX,float minY,std::uint64_t ignoreId) {
    const Bounds originBounds=boundsAtOrigin(model);
    if(!originBounds.valid) return false;
    model.position={minX-originBounds.min.x,minY-originBounds.min.y,-originBounds.min.z};
    const Bounds candidate=model.worldBounds();
    if(candidate.min.x<-0.001f||candidate.min.y<-0.001f||candidate.max.x>300.001f||candidate.max.y>250.001f) return false;
    for(const auto& other:models) {
        if(!other.visible||other.id==ignoreId) continue;
        const Bounds otherBounds=other.worldBounds();
        if(otherBounds.valid&&overlaps(candidate,otherBounds,2.0f)) return false;
    }
    return true;
}
bool placeDeterministically(MeshModel& model,const std::vector<MeshModel>& models,std::uint64_t ignoreId) {
    const Bounds bounds=boundsAtOrigin(model);
    if(!bounds.valid) return false;
    const float width=bounds.size().x,depth=bounds.size().y;
    if(width>300.0f||depth>250.0f) return false;
    constexpr float searchStep=5.0f;
    for(float y=0.0f;y<=250.0f-depth;y+=searchStep)
        for(float x=0.0f;x<=300.0f-width;x+=searchStep)
            if(placeAt(model,models,x,y,ignoreId)) return true;
    return false;
}
MeshModel makeCopy(const MeshModel& source,int copyNumber) {
    MeshModel copy=source;
    copy.id=nextId.fetch_add(1,std::memory_order_relaxed);
    copy.name=source.name+" copy "+std::to_string(copyNumber);
    copy.selected=false;
    return copy;
}
}

std::vector<Vec3> MeshModel::transformedVertices() const {
    std::vector<Vec3> result;
    result.reserve(vertices.size());
    for(const auto& vertex:vertices) result.push_back(transformVertex(*this,vertex));
    return result;
}

Bounds MeshModel::worldBounds() const {
    Bounds bounds;
    if(!localBounds.valid) return bounds;
    for(int x=0;x<2;x++) for(int y=0;y<2;y++) for(int z=0;z<2;z++) {
        const Vec3 corner{
            x ? localBounds.max.x : localBounds.min.x,
            y ? localBounds.max.y : localBounds.min.y,
            z ? localBounds.max.z : localBounds.min.z
        };
        bounds.include(transformVertex(*this,corner));
    }
    return bounds;
}

MeshModel loadMesh(const std::filesystem::path& path) {
    const auto extension=lower(path.extension().string());
    MeshModel model;
    if(extension==".stl") model=loadStl(path);
    else if(extension==".obj") model=loadObj(path);
#ifdef MAXSLICE_WITH_3MF
    else if(extension==".3mf") model=load3mf(path);
#endif
    else throw std::runtime_error("Unsupported model format. Choose an STL, OBJ, or supported 3MF file.");
    model.id=nextId.fetch_add(1,std::memory_order_relaxed);
    return model;
}

void writeCombinedBinaryStl(const std::vector<MeshModel>& models,const std::filesystem::path& path) {
    std::uint64_t faceCount=0;
    for(const auto& model:models) if(model.visible) faceCount+=model.vertices.size()/3;
    if(faceCount>std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error("Combined STL exceeds the binary STL triangle limit.");

    std::ofstream file(path,std::ios::binary);
    if(!file) throw std::runtime_error("Could not create combined STL file.");
    char header[80]="MaxSlice Native combined model";
    const auto count=static_cast<std::uint32_t>(faceCount);
    file.write(header,sizeof(header));
    file.write(reinterpret_cast<const char*>(&count),sizeof(count));
    for(const auto& model:models) {
        if(!model.visible) continue;
        for(std::size_t i=0;i+2<model.vertices.size();i+=3) {
            const Vec3 a=transformVertex(model,model.vertices[i]);
            const Vec3 b=transformVertex(model,model.vertices[i+1]);
            const Vec3 c=transformVertex(model,model.vertices[i+2]);
            Vec3 normal=(b-a);
            const Vec3 edge=c-a;
            normal={normal.y*edge.z-normal.z*edge.y,normal.z*edge.x-normal.x*edge.z,normal.x*edge.y-normal.y*edge.x};
            const float length=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);
            if(length>0.0f) normal=normal*(1.0f/length);
            const float record[12]={normal.x,normal.y,normal.z,a.x,a.y,a.z,b.x,b.y,b.z,c.x,c.y,c.z};
            const std::uint16_t attribute=0;
            file.write(reinterpret_cast<const char*>(record),sizeof(record));
            file.write(reinterpret_cast<const char*>(&attribute),sizeof(attribute));
        }
    }
    if(!file) throw std::runtime_error("Could not finish writing combined STL file.");
}

std::vector<std::string> checkBuildVolume(const std::vector<MeshModel>& models) {
    constexpr float bedWidth=300.0f,bedDepth=250.0f,buildHeight=300.0f;
    std::vector<std::string> problems;
    for(const auto& model:models) {
        if(!model.visible) continue;
        const Bounds bounds=model.worldBounds();
        if(!bounds.valid) {
            problems.push_back(model.name+" has no valid geometry.");
            continue;
        }
        if(bounds.min.x<0.0f || bounds.max.x>bedWidth ||
           bounds.min.y<0.0f || bounds.max.y>bedDepth ||
           bounds.min.z<0.0f || bounds.max.z>buildHeight)
            problems.push_back(model.name+" is outside the 300 x 250 x 300 mm build volume.");
    }
    return problems;
}

void dropToBed(MeshModel& model) {
    const Bounds bounds=model.worldBounds();
    if(bounds.valid) model.position.z-=bounds.min.z;
}

void centerOnBed(MeshModel& model) {
    const Bounds bounds=model.worldBounds();
    if(!bounds.valid) return;
    model.position.x+=150.0f-bounds.center().x;
    model.position.y+=125.0f-bounds.center().y;
    model.position.z-=bounds.min.z;
}

void arrangeModels(std::vector<MeshModel>& models) {
    constexpr float bedWidth=300.0f,gap=5.0f;
    float x=0.0f,y=0.0f,rowHeight=0.0f;
    for(auto& model:models) {
        centerOnBed(model);
        const Bounds bounds=model.worldBounds();
        if(!bounds.valid) continue;
        const float width=bounds.size().x,depth=bounds.size().y;
        if(x>0.0f && x+width>bedWidth) {
            x=0.0f;
            y+=rowHeight+gap;
            rowHeight=0.0f;
        }
        model.position.x+=x-bounds.min.x;
        model.position.y+=y-bounds.min.y;
        x+=width+gap;
        rowHeight=std::max(rowHeight,depth);
    }
    Bounds groupBounds;
    for(const auto& model:models) {
        const Bounds bounds=model.worldBounds();
        if(bounds.valid) {
            groupBounds.include(bounds.min);
            groupBounds.include(bounds.max);
        }
    }
    if(groupBounds.valid) {
        const Vec3 offset{150.0f-groupBounds.center().x,125.0f-groupBounds.center().y,-groupBounds.min.z};
        for(auto& model:models) model.position+=offset;
    }
}
bool orientForPrint(MeshModel& model) {
    if(model.vertices.size()<3) return false;
    struct FaceArea {
        Vec3 weightedNormal{};
        float area{};
    };
    std::map<std::tuple<int,int,int>,FaceArea> faceAreas;
    for(std::size_t i=0;i+2<model.vertices.size();i+=3) {
        const Vec3 a{model.vertices[i].x*model.scale.x,model.vertices[i].y*model.scale.y,model.vertices[i].z*model.scale.z};
        const Vec3 b{model.vertices[i+1].x*model.scale.x,model.vertices[i+1].y*model.scale.y,model.vertices[i+1].z*model.scale.z};
        const Vec3 c{model.vertices[i+2].x*model.scale.x,model.vertices[i+2].y*model.scale.y,model.vertices[i+2].z*model.scale.z};
        const Vec3 ab=b-a,ac=c-a;
        const Vec3 crossProduct{ab.y*ac.z-ab.z*ac.y,ab.z*ac.x-ab.x*ac.z,ab.x*ac.y-ab.y*ac.x};
        const float area=vectorLength(crossProduct)*0.5f;
        if(area<=1.0e-8f) continue;
        Vec3 normal=normalized(crossProduct);
        if(normal.x<-1.0e-5f||(std::abs(normal.x)<=1.0e-5f&&normal.y<-1.0e-5f)||
           (std::abs(normal.x)<=1.0e-5f&&std::abs(normal.y)<=1.0e-5f&&normal.z<0.0f))
            normal=normal*(-1.0f);
        const auto key=std::make_tuple(
            static_cast<int>(std::lround(normal.x*20.0f)),
            static_cast<int>(std::lround(normal.y*20.0f)),
            static_cast<int>(std::lround(normal.z*20.0f)));
        auto& face=faceAreas[key];
        face.weightedNormal+=normal*area;
        face.area+=area;
    }
    if(faceAreas.empty()) return false;
    const FaceArea* largestFace=nullptr;
    for(const auto& [key,face]:faceAreas) {
        (void)key;
        if(!largestFace||face.area>largestFace->area) largestFace=&face;
    }
    if(!largestFace) return false;
    const Vec3 localNormal=normalized(largestFace->weightedNormal);
    if(vectorLength(localNormal)<0.5f) return false;

    const RotationMatrix currentRotation=rotationMatrix(model.rotation);
    const Vec3 worldNormal=normalized(transformDirection(localNormal,currentRotation));
    const RotationMatrix alignment=alignDirection(worldNormal,{0.0f,0.0f,-1.0f});
    const RotationMatrix result=multiply(currentRotation,alignment);
    const Bounds previousBounds=model.worldBounds();
    model.rotation=eulerAngles(result);
    const Bounds orientedBounds=model.worldBounds();
    if(!previousBounds.valid||!orientedBounds.valid) return false;
    model.position.x+=previousBounds.center().x-orientedBounds.center().x;
    model.position.y+=previousBounds.center().y-orientedBounds.center().y;
    model.position.z+=previousBounds.center().z-orientedBounds.center().z;
    dropToBed(model);
    return true;
}

std::size_t addRandomCopies(std::vector<MeshModel>& models,std::size_t sourceIndex,int copyCount) {
    if(sourceIndex>=models.size()||copyCount<=0) return 0;
    const MeshModel source=models[sourceIndex];
    std::random_device randomDevice;
    std::mt19937 generator(randomDevice());
    std::uniform_real_distribution<float> rotationDistribution(0.0f,360.0f);
    std::size_t created=0;
    for(int copyNumber=1;copyNumber<=copyCount;copyNumber++) {
        MeshModel copy=makeCopy(source,copyNumber);
        copy.rotation.z=std::fmod(copy.rotation.z+rotationDistribution(generator),360.0f);
        const Bounds originBounds=boundsAtOrigin(copy);
        if(!originBounds.valid) break;
        const float width=originBounds.size().x,depth=originBounds.size().y;
        if(width>300.0f||depth>250.0f) break;
        std::uniform_real_distribution<float> xDistribution(0.0f,300.0f-width);
        std::uniform_real_distribution<float> yDistribution(0.0f,250.0f-depth);
        bool placed=false;
        for(int attempt=0;attempt<300&&!placed;attempt++)
            placed=placeAt(copy,models,xDistribution(generator),yDistribution(generator),0);
        if(!placed) break;
        models.push_back(std::move(copy));
        ++created;
    }
    if(created>0) {
        for(auto& model:models) model.selected=false;
        models.back().selected=true;
    }
    return created;
}

std::size_t addOrientedCopies(std::vector<MeshModel>& models,std::size_t sourceIndex,int copyCount) {
    if(sourceIndex>=models.size()||copyCount<0) return 0;
    MeshModel source=models[sourceIndex];
    if(!orientForPrint(source)) return 0;
    if(!placeDeterministically(source,models,source.id)) return 0;
    models[sourceIndex]=source;
    std::size_t created=0;
    for(int copyNumber=1;copyNumber<=copyCount;copyNumber++) {
        MeshModel copy=makeCopy(source,copyNumber);
        if(!placeDeterministically(copy,models,0)) break;
        models.push_back(std::move(copy));
        ++created;
    }
    for(auto& model:models) model.selected=false;
    models[sourceIndex].selected=created==0;
    if(created>0) models.back().selected=true;
    return created;
}
}