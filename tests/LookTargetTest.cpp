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
}
