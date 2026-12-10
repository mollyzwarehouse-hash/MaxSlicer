#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace ms {
struct Vec3 {
    float x{}, y{}, z{};
    Vec3 operator+(const Vec3& r) const { return {x+r.x, y+r.y, z+r.z}; }
    Vec3 operator-(const Vec3& r) const { return {x-r.x, y-r.y, z-r.z}; }
    Vec3 operator*(float s) const { return {x*s, y*s, z*s}; }
    Vec3& operator+=(const Vec3& r) { x+=r.x; y+=r.y; z+=r.z; return *this; }
};
inline float radians(float d) { return d * 0.01745329251994329577f; }
inline Vec3 rotateXYZ(Vec3 p, Vec3 degrees) {
    const float cx=std::cos(radians(degrees.x)), sx=std::sin(radians(degrees.x));
    const float cy=std::cos(radians(degrees.y)), sy=std::sin(radians(degrees.y));
    const float cz=std::cos(radians(degrees.z)), sz=std::sin(radians(degrees.z));
    p = {p.x, p.y*cx-p.z*sx, p.y*sx+p.z*cx};
    p = {p.x*cy+p.z*sy, p.y, -p.x*sy+p.z*cy};
    p = {p.x*cz-p.y*sz, p.x*sz+p.y*cz, p.z};
    return p;
}
struct Bounds {
    Vec3 min{ std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
    Vec3 max{ std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest() };
    bool valid{false};
    void include(const Vec3& p) {
        min.x=std::min(min.x,p.x); min.y=std::min(min.y,p.y); min.z=std::min(min.z,p.z);
        max.x=std::max(max.x,p.x); max.y=std::max(max.y,p.y); max.z=std::max(max.z,p.z); valid=true;
    }
    Vec3 size() const { return valid ? max-min : Vec3{}; }
    Vec3 center() const { return valid ? (min+max)*0.5f : Vec3{}; }
};
}
