#pragma once
#include "blocktype.h"
#include <algorithm>
#include <cmath>

// Small CPU-only models shared by mesh generation, selection, and the outline.
namespace RedstoneShape {
using Vec = std::array<float, 3>;
inline Vec add(Vec a, Vec b) { return {{a[0]+b[0], a[1]+b[1], a[2]+b[2]}}; }
inline Vec mul(Vec a, float s) { return {{a[0]*s, a[1]*s, a[2]*s}}; }
inline Vec cross(Vec a, Vec b) {
    return {{a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}};
}
inline Vec unit(Vec a) {
    return mul(a, 1.f/std::sqrt(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]));
}
struct Frame {
    Vec origin{{0,0,0}}, x{{1,0,0}}, y{{0,1,0}}, z{{0,0,1}};
    Vec vector(Vec p) const { return add(add(mul(x,p[0]),mul(y,p[1])),mul(z,p[2])); }
    Vec point(Vec p) const { return add(origin,vector(p)); }
};
enum Material { BASE, HANDLE, TORCH_STEM, TORCH_HEAD };
struct Part { Frame frame; Vec lo, hi; Material material; };
struct Shape { std::array<Part,2> parts{}; int count = 0; };
struct Bounds { Vec lo{{0,0,0}}, hi{{1,1,1}}; };

inline Shape model(BlockType type) {
    Shape result;
    const auto normal = REDSTONE_MOUNT_NORMALS[componentMount(type)];
    const Vec n{{float(normal[0]),float(normal[1]),float(normal[2])}};
    Frame f;
    if (isRedstoneLever(type)) {
        f.origin = add(Vec{{.5f,.5f,.5f}},mul(n,-.5f));
        f.y = n;
        f.z = normal[1] == 0 ? Vec{{0,-1,0}} : Vec{{0,0,float(normal[1])}};
        f.x = cross(f.y,f.z);
        result.parts[0] = {f,{{-.1875f,.01f,-.25f}},{{.1875f,.125f,.25f}},BASE};
        Frame handle = f;
        handle.origin = f.point({{0,.125f,0}});
        const float angle = componentPowered(type) ? .65f : -.65f;
        handle.y = f.vector({{0,std::cos(angle),std::sin(angle)}});
        handle.z = f.vector({{0,-std::sin(angle),std::cos(angle)}});
        result.parts[1] = {handle,{{-.0625f,0,-.0625f}},{{.0625f,.5f,.0625f}},HANDLE};
        result.count = 2;
    } else if (isRedstoneTorch(type)) {
        f.origin = {{.5f,.01f,.5f}};
        if (normal[1] == 0) {
            f.origin = add(add(Vec{{.5f,.5f,.5f}},mul(n,-.4375f)),Vec{{0,-.3f,0}});
            f.y = unit(add(Vec{{0,.8660254f,0}},mul(n,.5f)));
            f.x = unit(cross(f.y,Vec{{0,0,1}}));
            f.z = cross(f.x,f.y);
        }
        result.parts[0] = {f,{{-.0625f,0,-.0625f}},{{.0625f,.5f,.0625f}},TORCH_STEM};
        result.parts[1] = {f,{{-.09375f,.5f,-.09375f}},{{.09375f,.625f,.09375f}},TORCH_HEAD};
        result.count = 2;
    }
    return result;
}
inline Bounds bounds(BlockType type) {
    if (isRedstoneWire(type)) return {{{0,0,0}},{{1,REDSTONE_WIRE_HIT_HEIGHT,1}}};
    if (!isMountedRedstone(type)) return {};
    const Shape shape = model(type);
    Bounds result{{{1,1,1}},{{0,0,0}}};
    for (int part = 0; part < shape.count; ++part) {
        const Part &p = shape.parts[part];
        for (int corner = 0; corner < 8; ++corner) {
            const Vec local{{corner&1 ? p.hi[0] : p.lo[0],
                             corner&2 ? p.hi[1] : p.lo[1],
                             corner&4 ? p.hi[2] : p.lo[2]}};
            const Vec v = p.frame.point(local);
            for (int axis = 0; axis < 3; ++axis) {
                result.lo[axis] = std::min(result.lo[axis],v[axis]);
                result.hi[axis] = std::max(result.hi[axis],v[axis]);
            }
        }
    }
    return result;
}
}