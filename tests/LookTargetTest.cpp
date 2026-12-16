#include "LookTarget.h"
#include <cassert>
#include <string>

int main() {
    const auto clear = [](float,float,float) { return true; };
    LookTarget view(0,1.6f,0,0,0);
    view.consider(0,0,3,"Behind");
    view.consider(0,0,-14,"Distant");
    view.consider(1,0,-4,"Beside");
    view.consider(0,3,-4,"Upstairs");
    assert(std::string(view.visible(clear)).empty());
    view.consider(0,0,-6,"Town guard");
    view.consider(.1f,0,-3,"Will");
    view.consider(0,0,-4,"Joan");
    assert(std::string(view.visible(clear))=="Will");
    int casts=0;
    assert(std::string(view.visible([&](float x,float y,float z){
        ++casts;
        assert(x==0 && y==1.6f && z==-3);
        return false;
    })).empty());
    assert(casts==1);

    LookTarget turned(2,2,1,1.5707963f,.25f);
    turned.consider(6,0,1,"Nell");
    assert(std::string(turned.visible(clear))=="Nell");
    LookTarget seated(0,1.6f,0,0,0);
    seated.consider(0,0,-2,"Kit",1.04f);
    assert(std::string(seated.visible(clear)).empty());
    LookTarget down(0,1.6f,0,0,.35f);
    down.consider(0,0,-2,"Kit",1.04f);
    assert(std::string(down.visible(clear))=="Kit");
    LookTarget low(0,1,0,0,-.2f);
    low.consider(0,0,-2,"Kit");
    assert(std::string(low.visible(clear))=="Kit");

    // Projection matches a 60-degree vertical field of view and top-left UI origin.
    const auto ahead=view.speakerMarker(0,0,-10,1.89f,2,clear);
    assert(ahead.u==.5f && ahead.opacity==1 && ahead.v<.5f);
    LookTarget wide(0,1.6f,0,0,0,1.f);
    const auto wideMarker=wide.speakerMarker(5,0,-10,1.6f,2,clear);
    assert(wideMarker.u==.625f && wideMarker.v==.5f);
    const auto beside=view.speakerMarker(5,0,-10,1.6f,2,clear);
    assert(std::abs(beside.u-.716506f)<.00001f && beside.v==.5f);
    const auto turnedMarker=turned.speakerMarker(6,0,1,2-4*std::tan(.25f),1,clear);
    assert(std::abs(turnedMarker.u-.5f)<.00001f && std::abs(turnedMarker.v-.5f)<.00001f);
    assert(view.speakerMarker(0,0,-10,1.04f,2,clear).v>ahead.v);
    const auto distant=view.speakerMarker(0,0,-54,1.6f,1,clear);
    assert(distant.opacity==.5f);
    casts=0;
    const auto wall=[&](float,float y,float) {
        ++casts;
        assert(std::abs(y-1.69f)<.0001f);
        return false;
    };
    assert(!view.speakerMarker(0,0,5,1.89f,1,wall).opacity);
    assert(!view.speakerMarker(0,0,-61,1.89f,1,wall).opacity);
    assert(!view.speakerMarker(10,0,-3,1.89f,1,wall).opacity);
    assert(casts==0);
    assert(!view.speakerMarker(0,0,-5,1.89f,1,wall).opacity && casts==1);
}
