#include "GameSave.h"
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
    std::ostringstream oldCampaign;
    oldCampaign<<"PLYMOUTH 5 0 0 0 0 0 0 1 1 150 0 0 0 0 0 0 0 0 0 0 0 0 ";
    saved.campaign.write(oldCampaign);
    const auto legacy=oldCampaign.str();
    assert(SDL_SaveFile(path.c_str(),legacy.data(),legacy.size()));
    assert(GameSave::read(path,loaded) && !loaded.crouched);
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
