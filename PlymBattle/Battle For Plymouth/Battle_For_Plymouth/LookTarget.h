#pragma once
#include <algorithm>
#include <cmath>

// Test the centre of the rendered view against standing actors before doing
// a single scenery raycast. Labels are borrowed until the end of this frame.
class LookTarget {
    float x, y, z, right, forward, slope, pitchCos, viewSlope, nearest = 12.f;
    const char* name = nullptr;
public:
    LookTarget(float x, float y, float z, float yaw, float pitch, float verticalSlope=.57735027f)
        : x(x), y(y), z(z), right(std::cos(yaw)), forward(std::sin(yaw)), slope(-std::tan(pitch)),
          pitchCos(std::cos(pitch)), viewSlope(verticalSlope) {
        nearest *= pitchCos;
    }

    // Normalised screen coordinates, measured from the top left.
    struct Marker { float u=0, v=0, opacity=0; };

    template<class Clear>
    Marker speakerMarker(float px, float py, float pz, float top, float aspect, const Clear& clear) const {
        const float dx=px-x, dy=py+top-y, dz=pz-z;
        const float distance=std::sqrt(dx*dx+dy*dy+dz*dz);
        if (distance>=60.f || aspect<=0) return {};

        // Match mapClipPosition in basic.vert, including the selected vertical FOV.
        const float ahead=dx*forward-dz*right;
        const float depth=(ahead+dy*slope)*pitchCos;
        if (depth<=.1f) return {};
        const float halfHeight=depth*viewSlope;
        const float u=.5f+.5f*(dx*right+dz*forward)/(aspect*halfHeight);
        const float v=.5f-.5f*(dy-ahead*slope)*pitchCos/halfHeight;
        if (u<0 || u>1 || v<0 || v>1) return {};
        // Test the face, so a wall hiding the NPC also hides the diamond.
        if (!clear(px,py+top-.2f,pz)) return {};
        return {u,v,std::min(1.f,(60.f-distance)/12.f)};
    }

    void consider(float px, float py, float pz, const char* label, float top = 1.89f) {
        const float dx = px-x, dz = pz-z;
        const float depth = dx*forward - dz*right;
        if (depth <= 0 || depth >= nearest) return;
        const float side = std::abs(dx*right + dz*forward);
        const float height = y + depth*slope - py;
        if (height < 0 || height > top) return;
        const float radius = height > top-.34f ? .21f : .32f;
        if (side > radius + .006f*depth) return;
        nearest = depth;
        name = label;
    }

    template<class Clear>
    const char* visible(const Clear& clear) const {
        if (!name || !clear(x+nearest*forward, y+nearest*slope, z-nearest*right)) return "";
        return name;
    }
};
