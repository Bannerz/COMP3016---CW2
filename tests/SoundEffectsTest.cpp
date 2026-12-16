#include "SoundEffects.h"
#include <cassert>

int main()
{
    assert(floorMaterial("Plymouth | sawn oak boards") == StepSurface::Wood);
    assert(floorMaterial("Timber | dark weathered oak") == StepSurface::Wood);
    assert(floorMaterial("Nave | worn blue-grey flagstone") == StepSurface::Stone);
    assert(floorMaterial("Stream bank | gravel and wet earth") == StepSurface::Gravel);
    assert(floorMaterial("Floor rug") == StepSurface::Indoor);
    assert(floorMaterial("Tree leaves") == StepSurface::Unknown);
    assert(soundProximity(0, 10) == 1 && soundProximity(5, 10) == .5f && soundProximity(11, 10) == 0);
    auto count = [](float speed, int fps, bool crouch = false) {
        Footfalls steps;
        int total = 0;
        for (int i = 0; i < fps * 10; ++i) total += steps.advance(speed, 1.f / fps, crouch);
        return total;
    };
    assert(count(0, 60) == 0);
    assert(count(4, 30) == count(4, 144));
    assert(count(1.65f, 60, true) < count(4, 60));
    assert(count(10, 60) > count(4, 60));
}
