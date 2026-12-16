#pragma once
#include "Campaign.h"
#include "MapPreview.h"
#include "PlayerPhysics.h"

namespace story {
// Use the objective's actual site for the prop, the prompt and the compass.
// Ranges are inclusive. Leave evidence in place when it still makes sense.
struct QuestClue {
    Id quest;
    int step;
    const char* model;
    const char* prompt;
    int through;
    const char* trail = nullptr;
    float spacing = 1.f;
};

class QuestScenery {
    inline static constexpr QuestClue clues[] = {
        {Colours,2,"Stores","Inspect stores",4},
        {Colours,3,"Post","Check patrol post",4},
        {Bells,1,"ParishChest","Check broken lock",5},
        {Bells,2,"Wax","Examine wax seal",5,"Print",.72f},
        {Mill,1,"Sack","Inspect torn sack",6},
        {Mill,2,"Shoe","Examine shoe and rope",6,"Flour",.74f},
        {Mill,5,"Boards","Clear mill race",5},
        {Stranger,2,"Silver","Inspect silver",3},
        {Stranger,4,"Letters","Take letters",4},
        {Sails,3,"Print","Inspect tracks",5},
        {Sails,4,"Roll","Take pay roll",4,"Print",.83f},
        {Battle,3,"Boards","Free household",3},
        {Ashes,3,"Boards","Repair stall",3},
        {Refuge,1,"Bedding","Prepare refuge",1},
        {Sheep,1,"Wool","Check wool",2},
        {Sheep,2,"Ewe","Gather ewes",2,"Hoof",.63f},
        {Grave,1,"Grave","Examine grave",3},
        {Measure,1,"Sack","Weigh sack",1},
        {Fortune,1,"Parcel","Recover parcel",1},
        {Wind,2,"Parcel","Fit sailcloth",2},
        {Silver,0,"Map","Read torn map",0},
        {Silver,1,"Map","Match map pieces",1,"Post",14.f},
        {Silver,2,"Crown","Dig under stone",2,"Post",6.f},
        {Horse,1,"Mare","Offer oats",1,"Hoof",1.1f}
    };
    struct Group {
        MapPreview::PropGroup placements;
        bool loaded=false, visible=false;
    };
    std::array<Group,std::size(clues)> groups{};

    static void place(const QuestClue& clue, MapPreview& map, const PlayerPhysics& player) {
        const auto& steps=book[clue.quest].steps;
        const Point site=steps[clue.step].place;
        std::vector<aiMatrix4x4> instances;
        const auto add=[&](Point p,float angle,bool flat=false) {
            float y;
            if (!player.sampleStandingGround(p.x,p.z,y)) return;
            aiMatrix4x4 translate,turn,slope;
            if (flat) {
                float east,south;
                if (player.sampleStandingGround(p.x+.18f,p.z,east) && std::abs(east-y)<.075f)
                    slope.b1=(east-y)/.18f;
                if (player.sampleStandingGround(p.x,p.z+.18f,south) && std::abs(south-y)<.075f)
                    slope.b3=(south-y)/.18f;
            }
            aiMatrix4x4::Translation({p.x,y+(flat ? .016f : .004f),p.z},translate);
            aiMatrix4x4::RotationY(angle,turn);
            instances.push_back(translate*slope*turn);
        };
        const auto upload=[&](const char* name) {
            if (instances.empty()) return;
            const auto path=std::string("assets/objects/quests/")+name+".glb";
            map.loadInstances(path.c_str(),instances);
            instances.clear();
        };
        add(site,.27f);
        if (clue.quest==Sheep && clue.step==2) {
            add({site.x+.94f,site.z-.78f},2.2f);
            add({site.x-.88f,site.z-.91f},-.82f);
        }
        upload(clue.model);
        if (!clue.trail) return;
        const auto from=steps[clue.step-1].place;
        const float dx=site.x-from.x, dz=site.z-from.z;
        const int count=int(std::hypot(dx,dz)/clue.spacing);
        for (int i=1;i<count;++i) {
            const float t=float(i)/count;
            const float spread=(i%2 ? .11f : -.11f)+.18f*std::sin(i*.59f);
            const float angle=std::atan2(dx,dz);
            add({from.x+t*dx+spread*std::cos(angle),from.z+t*dz-spread*std::sin(angle)},
                angle,clue.spacing<2);
        }
        upload(clue.trail);
    }
public:
    static const char* prompt(const Campaign& c) {
        for (const auto& clue : clues)
            if (c.target()==clue.quest && c.progress[clue.quest]==clue.step) return clue.prompt;
        return nullptr;
    }

    void update(const Campaign& c, MapPreview& map, const PlayerPhysics& player) {
        for (std::size_t i=0;i<groups.size();++i) {
            auto& group=groups[i];
            const auto& clue=clues[i];
            const int progress=c.progress[clue.quest];
            const bool show=c.open(clue.quest) && (progress>0 || c.target()==clue.quest) &&
                progress<=clue.through && (clue.quest!=Stranger || clue.step!=4 || progress>=4);
            if (show==group.visible) continue;
            if (!group.loaded) {
                group.placements.first=map.placementCount();
                place(clue,map,player);
                group.placements.end=map.placementCount();
                group.loaded=true;
            }
            map.setGroupVisible(group.placements,show);
            group.visible=show;
        }
    }
};
}
