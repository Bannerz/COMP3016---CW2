// Headless PhysX test. Run from the repository root and link without MapPreview.cpp.
#define GLEW_STATIC
#include "MapDoors.h"
#include <cassert>
#include <map>
static std::map<std::string,float> positions;
bool MapPreview::hasDoor(const std::string&) const {return true;}
void MapPreview::setDoorAngle(const std::string& name,const aiVector3D&,float angle) {positions[name]=angle;}
int main(){
 PlayerPhysics player;
 assert(player.start("assets/world/terrain.bin","assets/world/colliders.bin","assets/world/interiors.bin"));
 MapPreview map;
 MapDoors doors;
 doors.load("assets/world/world.json",map,player);
 auto stand=[&](float x,float z){
    float y;
    assert(player.sampleStandingGround(x,z,y));
    assert(player.trySetFeet({x,y+.12f,z},.65f));
 };
 stand(225.5f,550);
 assert(doors.inRange(player));
 assert(doors.toggleNearest(map,player));
 auto step=[&](int ticks){for(int i=0;i<ticks;++i) doors.update(.02f,map,player);};
 step(400);
 assert(positions.size()==2);
 for(auto& door:positions) assert(std::abs(door.second)>1.f);
 stand(239,550);
 step(200);
 for(auto& door:positions) assert(std::abs(door.second)>1.f);
 step(150);
 for(auto& door:positions) assert(door.second==0);
 puts("Castle gate proximity and auto-close passed");
}
