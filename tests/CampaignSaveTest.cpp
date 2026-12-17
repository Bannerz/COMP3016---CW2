#include "GameSave.h"
#include "CampaignServices.h"
#include <cassert>
#include <iostream>

int main(int argc, char** argv) {
    if (argc!=2 || SDL_GetPathInfo(argv[1],nullptr)) return 1;
    const std::string path=argv[1];
    GameSave saved, loaded;
    for (int version=1;version<=4;++version) {
        std::string old="PLYMOUTH "+std::to_string(version)+" 0 0 0 0 0 0 1 1 150 3 1 0 0 0 0 0";
        if (version>=2) old+=" 1 0";
        if (version>=3) old+=" 1 0.7";
        if (version>=4) old+=" 0.3";
        assert(SDL_SaveFile(path.c_str(),old.c_str(),old.size()));
        assert(GameSave::read(path,loaded));
        assert(loaded.campaign.current==story::Watch);
        assert(loaded.shieldOwned==(version>=2) && loaded.armourOwned==(version>=3));
        if (version==4) assert(loaded.shieldCondition==0.3f);
    }
    std::string failed="PLYMOUTH 4 0 0 0 0 0 0 1 1 0 4 1 0 20 0 0 30 0 0 0 0 0";
    assert(SDL_SaveFile(path.c_str(),failed.data(),failed.size()));
    assert(GameSave::read(path,loaded) && loaded.questStage==1 && loaded.smithHealth>0);
    for (int version : {5,6}) {
        std::ostringstream old;
        old<<"PLYMOUTH "<<version<<" 0 0 0 0 0 0 1 1 150 0 0 0 0 0 0 0 0 0 0 0 0 "
           <<"0 0 27 4 0 0 0 0 0";
        for (int i=0;i<story::Count;++i) old<<" 0";
        if (version==6) old<<" 1";
        const auto legacy=old.str();
        assert(SDL_SaveFile(path.c_str(),legacy.data(),legacy.size()));
        assert(GameSave::read(path,loaded) && loaded.crouched==(version==6));
        assert(loaded.campaign.pennies==27 && loaded.campaign.bag.items[story::Bread]==4);
        assert(loaded.campaign.bag.wait[story::Grooming]==0);
    }
    // The old Watch steps after the strap shift by one, including an active fight.
    for (int index=0;index<=6;++index) {
        story::Campaign old;
        old.progress[story::Iron]=3;
        old.progress[story::Watch]=index;
        old.current=old.tracked=index==6 ? story::Colours : story::Watch;
        old.fighting=index==3;
        std::ostringstream data;
        data<<"PLYMOUTH 7 0 0 0 0 0 0 1 1 150 3 1 0 50 50 0 0 0 0 0 0 0 ";
        old.write(data);
        data<<"0\n";
        const auto bytes=data.str();
        assert(SDL_SaveFile(path.c_str(),bytes.data(),bytes.size()));
        assert(GameSave::read(path,loaded));
        assert(loaded.campaign.progress[story::Watch]==index+(index>=2));
        assert(loaded.campaign.watchAmbush()==(index==3));
        assert(loaded.campaign.fighting==(index==3));
    }
    // Version 8 ends after stance, without a map record.
    std::ostringstream v8;
    v8 << "PLYMOUTH 8 -560 10 -212 0 0 0 1 1 150 0 0 0 0 0 0 0 0 0 0 0 0 ";
    saved.campaign.write(v8);
    v8 << "0\n";
    const auto oldBytes = v8.str();
    assert(SDL_SaveFile(path.c_str(),oldBytes.data(),oldBytes.size()));
    assert(GameSave::read(path,loaded) && loaded.explored.destinations.none());

    // Include every edge and corner, where the old scale lost the player.
    for (int x=-1500;x<=1500;x+=25) for (int z=-1500;z<=1500;z+=25) {
        const auto uv=exploration::mapPosition(float(x),float(z));
        assert(uv[0]>=0 && uv[0]<=1 && uv[1]>=0 && uv[1]<=1);
        const auto pin=exploration::pinPosition(uv[0],uv[1]);
        assert(std::hypot(pin[0]-x,pin[1]-z)<.02f);
    }
    for (auto& stop : exploration::travelPoints) {
        const auto pin=exploration::pinPosition(stop.u,stop.v);
        assert(std::hypot(pin[0]-stop.x,pin[1]-stop.z)<2.f);
    }
    auto& map = saved.explored;
    using namespace exploration;
    assert(map.next(-1,1)==-1 && !map.known(-1));
    const auto& farmGate=travelPoints[brookfield];
    assert(!map.visit(farmGate.x+41,farmGate.z));
    assert(map.visit(farmGate.x+40,farmGate.z) && map.known(brookfield));
    assert(!map.visit(farmGate.x,farmGate.z));
    assert(map.next(brookfield,1)==brookfield);
    const auto& millGate=travelPoints[7];
    assert(map.visit(millGate.x,millGate.z));
    assert(map.next(-1,-1)==7 && map.next(7,1)==brookfield);
    assert(map.next(brookfield,-1)==7 && !map.known(northwood));
    assert(map.visited.count()>=2);
    assert(saved.write(path) && GameSave::read(path,loaded));
    assert(loaded.explored.destinations==map.destinations && loaded.explored.visited==map.visited);
    assert(!loaded.explored.known(northwood));
    std::ostringstream record;
    map.write(record);
    auto damaged=record.str();
    damaged[damaged.size()-2]='X';
    std::istringstream invalid(damaged);
    assert(!loaded.explored.read(invalid));
    for (const auto& point:travelPoints) map.visit(point.x,point.z);
    assert(map.destinations.all());
    map.visited.set();
    story::serve(saved.campaign,story::Stable);
    saved.campaign.bag.tick(599);
    saved.campaign.bag.items[story::SmokedFish]=3;
    saved.campaign.bag.items[story::Brooch]=1;
    saved.campaign.bag.remember(story::Brooch,1);
    assert(saved.write(path) && GameSave::read(path,loaded));
    story::serve(loaded.campaign,story::Stable);
    assert(loaded.campaign.pennies==1);
    loaded.campaign.bag.tick(1);
    story::serve(loaded.campaign,story::Stable);
    assert(loaded.campaign.pennies==2);
    assert(loaded.campaign.bag.recent[0].item==story::Brooch);
    // A v9 save ends immediately after the exploration record.
    std::ostringstream v9;
    v9<<"PLYMOUTH 9 -560 10 -212 0 0 0 1 1 150 0 0 0 0 0 0 0 0 0 0 0 0 ";
    saved.campaign.write(v9);
    v9<<"0\n";
    saved.explored.write(v9);
    const auto legacy9=v9.str();
    assert(SDL_SaveFile(path.c_str(),legacy9.data(),legacy9.size()));
    assert(GameSave::read(path,loaded) && loaded.played==0 && loaded.defeated==0);
    const auto checkpoint=GameSave::checkpoint(path);
    assert(checkpoint!=path && !SDL_GetPathInfo(checkpoint.c_str(),nullptr));
    saved.defeated=12;
    saved.earned=49;
    saved.played=950.5;
    assert(saved.write(checkpoint) && GameSave::read(checkpoint,loaded));
    assert(loaded.defeated==12 && loaded.earned==49 && loaded.played==950.5);
    assert(GameSave::read(path,loaded) && loaded.played==0);
    assert(SDL_RemovePath(checkpoint.c_str()));
    saved.campaign.fishOrder=true;
    int count=0;
    for (;;) {
        auto& c=saved.campaign;
        saved.questStage=c.progress[story::Iron];
        saved.swordBorrowed=saved.questStage>0;
        saved.shieldOwned=c.done(story::Watch);
        saved.armourOwned=c.done(story::Colours);
        if (c.objective() && c.objective()->enemies) {
            c.fighting=true;
            saved.banditHealth=c.opponents();
            saved.banditHealth[0]=17;
        } else saved.banditHealth={};
        saved.crouched=count%2!=0;
        assert(saved.write(path));
        assert(GameSave::read(path,loaded));
        assert(loaded.explored.destinations.all() && loaded.explored.visited.all());
        assert(loaded.campaign.bag.items==c.bag.items && loaded.campaign.bag.wait==c.bag.wait);
        assert(loaded.campaign.progress==c.progress && loaded.campaign.fighting==c.fighting);
        assert(loaded.campaign.fishOrder && loaded.crouched==saved.crouched);
        assert(loaded.banditHealth==saved.banditHealth && loaded.campaign.choices==c.choices);
        ++count;
        if (!c.objective()) break;
        saved=loaded;
        saved.campaign.advance(true);
    }
    assert(SDL_SaveFile(path.c_str(),"PLYMOUTH 5",10));
    assert(!GameSave::read(path,loaded));
    assert(SDL_RemovePath(path.c_str()));
    std::cout<<count<<" saves round-tripped\n";
}
