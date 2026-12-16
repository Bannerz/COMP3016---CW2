// Run headlessly from the repository root. Replace only the GL upload calls.
#define GLEW_STATIC
#include "CampaignScene.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <cassert>
#include <set>

static std::set<std::string> props;
static std::vector<aiMatrix4x4> ships;
bool MapPreview::loadInstances(const char* path,const std::vector<aiMatrix4x4>& instances,
                               std::vector<AnimatedActor>*) {
    assert(!instances.empty());
    Assimp::Importer loader;
    const auto* scene=loader.ReadFile(path,aiProcess_Triangulate|aiProcess_ValidateDataStructure);
    assert(scene && scene->HasMeshes());
    if (std::string(path).find("Harbour_Galleon_")!=std::string::npos)
        ships.insert(ships.end(),instances.begin(),instances.end());
    if (std::string(path).find("/quests/")!=std::string::npos) {
        assert(scene->mMeshes[0]->HasVertexColors(0));
        if (std::string(path).find("/Headstone")!=std::string::npos)
            assert(instances.size()==3);
        props.insert(path);
    }
    return true;
}
void MapPreview::setActorActive(const AnimatedActor&,bool) {}
void MapPreview::setActorPose(const AnimatedActor&,const aiMatrix4x4&,double,float,const NpcActionPose&) {}

int main() {
    using namespace story;
    PlayerPhysics player;
    assert(player.start("assets/world/terrain.bin","assets/world/colliders.bin","assets/world/interiors.bin"));
    MapPreview map;
    Peasants people;
    CampCombat combat;
    unsigned index=0;
    for (auto& a : people.speakers) a={index++,1,{}};
    for (auto& a : combat.speakers) a={index++,1,{}};
    QuestScenery::loadChurchyard(map,player);
    const auto signs=QuestScenery::loadSigns(map,player);
    assert(signs.size()==8);
    for (auto site : signs) {
        assert(site.stop>=0 && site.stop<exploration::travelCount);
        const auto& p=site.position;
        float ground;
        assert(!player.sampleStandingGround(p.x,p.z,ground));
        assert(player.sampleStandingGround(p.x+1,p.z,ground) ||
               player.sampleStandingGround(p.x-1,p.z,ground));
    }
    assert(props.count("assets/objects/quests/Grave.glb"));
    for (float x=-101;x<=-83;x+=.5f) {
        float y;
        assert(player.sampleStandingGround(x,88.5f,y));
    }
    assert(book[Grave].steps[1].place.within(disturbedGrave.x,disturbedGrave.z,.01f));
    // The gate is at x=227.2. Keep all four bouts and the stores inside.
    for (auto id : {Colours,Honour}) for (const auto& step : book[id].steps)
        if (step.action==Duel) assert(yard.within(step.place.x,step.place.z,.01f));
    assert(yard.x>231 && stores.x>231 && kitPost.x>231);
    assert(!yard.within(stores.x,stores.z,4));
    Scene scene;
    int checked=0;
    for (int id=0;id<Count;++id) {
        Campaign c;
        c.current=id<=Ashes ? id : Town;
        for (int q=0;q<c.current;++q) c.progress[q]=c.size(q);
        if (id==Town) {
            c.progress[Muster]=c.size(Muster);
            c.progress[Refuge]=c.size(Refuge);
        }
        c.tracked=id;
        for (int i=0;i<c.size(id);++i) {
            c.progress[id]=i;
            const auto* step=c.objective();
            assert(step==&book[id].steps[i]);
            const auto site=step->place;
            scene.update(c,{site.x,0,site.z},map,player,people,combat,0);
            if (!conversationStep(*step)) {
                if (id!=Iron && id!=Watch && !step->enemies && step->action!=Reach) {
                    assert(QuestScenery::prompt(c));
                    float floor;
                    assert(player.sampleStandingGround(site.x,site.z,floor));
                    bool accessible=false;
                    for (int a=0;a<16 && !accessible;++a) {
                        float x=site.x+1.5f*std::cos(a*.392699f),z=site.z+1.5f*std::sin(a*.392699f),h;
                        accessible=player.sampleStandingGround(x,z,h) && std::abs(h-floor)<2 &&
                            player.clearMeleePath({x,h+1.65f,z},{site.x,floor+.25f,site.z});
                    }
                    if (!accessible) std::fprintf(stderr,"Blocked clue %s\n",step->task);
                    assert(accessible);
                }
                continue;
            }
            if (smith.within(site.x,site.z,.1f)) continue;
            const auto* pos=scene.speakerAt(site);
            const auto* name=scene.nameAt(site);
            auto role=nearby(c,site.x,site.z);
            const auto service=servicePlace(role,site.x,site.z);
            if (!service.within(site.x,site.z,.1f)) role=None;
            const auto expected=conversation(c,true,role,nullptr).name;
            if (!name || expected!=name)
                std::fprintf(stderr,"%s expected %s, found %s\n",step->task,expected.c_str(),name ? name : "missing");
            assert(pos && name && expected==name && site.within(pos->x,pos->z,.01f));
            bool reachable=false;
            for (int a=0;a<16 && !reachable;++a) {
                float x=site.x+1.65f*std::cos(a*.392699f),z=site.z+1.65f*std::sin(a*.392699f),h;
                reachable=player.sampleStandingGround(x,z,h) && std::abs(h-pos->y)<1.8f &&
                    player.clearMeleePath({x,h+1.65f,z},{pos->x,pos->y+1.38f,pos->z});
            }
            assert(reachable);
            ++checked;
        }
    }
    Campaign c;
    c.current=c.tracked=Colours;
    c.progress[Watch]=c.size(Watch);
    for (int i : {0,1,4}) {
        c.progress[Colours]=i;
        scene.update(c,{castle.x,0,castle.z},map,player,people,combat,0);
        assert(std::string(scene.nameAt(castle))=="Captain Rous");
        assert(std::string(scene.nameAt(kitPost))=="Kit");
    }
    assert(props.size()==29);
    assert(ships.size()==5); // No duplicates across quest and world transitions.
    for (const auto& ship : ships) {
        assert(ship.b4==.45f);
        for (int x=-9;x<=9;x+=3) for (int z=-25;z<=25;z+=5) {
            auto p=ship*aiVector3D(float(x),0,float(z));
            float bottom;
            assert(player.sampleTerrain(p.x,p.z,bottom) && bottom<ship.b4-3.35f);
        }
    }
    std::printf("Validated %d dialogue targets and %zu clue meshes\n",checked,props.size());
}
