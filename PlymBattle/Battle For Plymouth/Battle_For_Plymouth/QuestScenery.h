#pragma once
#include "Campaign.h"
#include "Exploration.h"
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
        {Colours,2,"Stores","Inspect armour stores",4},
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
    struct RoadSign { aiVector3D position; int stop; };
    static std::vector<RoadSign> loadSigns(MapPreview& map,PlayerPhysics& player) {
        std::vector<RoadSign> signs;
        // Roadside fingerposts point along the bearing to a landmark.
        std::vector<aiMatrix4x4> posts;
        for (auto site : {RoadSign{{-553,0,-208},0},RoadSign{{-290,0,134},3},
                RoadSign{{-89,0,76},1},RoadSign{{-66,0,73},6},RoadSign{{217,0,434},10},
                RoadSign{{219,0,541},11},RoadSign{{-655,0,-698},4},RoadSign{{-415,0,-988},8}}) {
            auto& p=site.position;
            if (!player.sampleStandingGround(p.x,p.z,p.y)) continue;
            const auto& dest=exploration::travelPoints[site.stop];
            aiMatrix4x4 t,r;
            aiMatrix4x4::Translation(p,t);
            aiMatrix4x4::RotationY(std::atan2(p.z-dest.z,dest.x-p.x),r);
            posts.push_back(t*r);
            signs.push_back(site);
        }
        if (!map.loadInstances("assets/objects/quests/Fingerpost.glb",posts)) signs.clear();
        for (const auto& site : signs) {
            auto p=site.position;
            player.addStaticBox({p.x,p.y+1,p.z},{.08f,1.f,.08f});
        }
        return signs;
    }

    // Permanent scenery. Load once with the world, before adding town NPCs.
    static void loadChurchyard(MapPreview& map, PlayerPhysics& player) {
        constexpr float east=1.5707963f;
        enum Plot { Cross, Slab, Wood, Disturbed, Wall, Round, Gothic, Star };
        constexpr const char* models[]={"ChurchCross","ChurchSlab","ChurchWood","Grave","ChurchWall",
                                        "HeadstoneRound","HeadstoneGothic","HeadstoneStar"};
        std::array<std::vector<aiMatrix4x4>,std::size(models)> batches;
        struct Block { physx::PxVec3 centre, half; };
        std::array<std::vector<Block>,std::size(models)> blocks;
        // Sample all sites before adding colliders so neighbouring sections join.
        auto place=[&](Plot model,float x,float z,float yaw,float scale=1.f) {
            float y;
            if (!player.sampleStandingGround(x,z,y)) return;
            aiMatrix4x4 t,r,s;
            aiMatrix4x4::Translation({x,y,z},t);
            aiMatrix4x4::RotationY(yaw,r);
            aiMatrix4x4::Scaling({scale,scale,scale},s);
            batches[model].push_back(t*r*s);
            if (model==Wall) {
                blocks[model].push_back({{x,y+.31f,z},yaw==0 ?
                    physx::PxVec3(1.5f,.34f,.2f) : physx::PxVec3(.2f,.34f,1.5f)});
            } else if (model!=Slab) {
                // Only the upright blocks movement. Leave the soil accessible.
                const float head=(model==Disturbed ? .57f : .67f)*scale;
                const bool stone=model==Round || model==Gothic || model==Star;
                const float height=(model==Gothic ? 1.19f : model==Round ? 1.075f :
                                    model==Star ? .966f : .84f)*scale;
                const float halfDepth=stone ? .10f*scale : model==Disturbed ? .04f : .08f;
                blocks[model].push_back({{x-head*std::sin(yaw),y+height/2,z-head*std::cos(yaw)},
                    {halfDepth,height/2,stone ? .315f*scale : .13f}});
            }
        };
        // Leave a broad aisle between the two pairs of rows.
        constexpr Plot rows[][5]={
            {Cross,Round,Slab,Gothic,Star}, {Gothic,Wood,Star,Cross,Round},
            {Slab,Star,Round,Wood,Slab}, {Wood,Cross,Disturbed,Slab,Gothic}
        };
        constexpr float depth[]={85,87,90,92};
        for (int row=0;row<4;++row) for (int col=0;col<5;++col) {
            const Plot kind=rows[row][col];
            if (kind==Disturbed) place(kind,disturbedGrave.x,disturbedGrave.z,east);
            else place(kind,-98.f+3*col,depth[row],east+.055f*std::sin(float(row+col*7)),
                       .92f+.04f*((row*3+col)%5));
        }
        for (int i=0;i<5;++i) place(Wall,-98.f+3*i,83.5f,0);
        for (float x : {-99.5f,-84.5f})
            for (float z : {85.f,92.f}) place(Wall,x,z,east);
        for (std::size_t i=0;i<batches.size();++i) {
            const auto path=std::string("assets/objects/quests/")+models[i]+".glb";
            if (batches[i].empty() || !map.loadInstances(path.c_str(),batches[i])) continue;
            for (const auto& b : blocks[i]) player.addStaticBox(b.centre,b.half);
        }
    }

    static const char* prompt(const Campaign& c) {
        if (c.target()==Grave && c.progress[Grave]==1) return "Examine disturbed grave";
        for (const auto& clue : clues)
            if (c.target()==clue.quest && c.progress[clue.quest]==clue.step) return clue.prompt;
        return nullptr;
    }

    void highlight(const Campaign& c,MapPreview& map) const {
        for (std::size_t i=0;i<groups.size();++i) {
            const auto& clue=clues[i];
            const auto& group=groups[i];
            if (group.visible && c.target()==clue.quest && c.progress[clue.quest]==clue.step)
                map.highlight({group.placements.first,std::min(group.placements.end,group.placements.first+1)});
        }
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
