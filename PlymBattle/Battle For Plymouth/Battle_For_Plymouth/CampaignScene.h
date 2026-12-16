#pragma once
#include <algorithm>
#include <SDL3/SDL.h>
#include "Conversation.h"
#include "QuestScenery.h"
#include "CampCombat.h"
#include "Peasants.h"

namespace story {
class Scene {
    struct Speaker {
        Point place;
        aiVector3D position;
        MapPreview::AnimatedActor actor;
        std::string name;
    };
    std::vector<Speaker> nearby;
    std::vector<aiVector3D> survivors;

    // A speaker owns a location independently of journal tracking and dialogue.
    // Allocate on approach, well before the player reaches interaction range.
    void updateSpeakers(const Campaign& c, const aiVector3D& eye, MapPreview& map,
        const PlayerPhysics& player, const Peasants& people, const CampCombat& combat) {
        nearby.erase(std::remove_if(nearby.begin(),nearby.end(),[&](const Speaker& npc) {
            const bool collected = c.done(Watch) && shield.within(npc.place.x,npc.place.z,.1f);
            if (npc.place.within(eye.x,eye.z,collected ? 32.f : 135.f)) return false;
            map.setActorActive(npc.actor,false);
            return true;
        }),nearby.end());
        for (const auto& npc : nearby)
            if (npc.place.within(eye.x,eye.z,8.f)) facePlayer(npc,eye,map);

        const auto ensure=[&](Point p, const char* name, bool watch=false) {
            if (!p.within(eye.x,eye.z,105.f) || speakerAt(p)) return;
            const auto available = [&](const auto& pool, unsigned preferred, unsigned variants) {
                const auto copies=pool.size()/variants;
                for (std::size_t i=0; i<pool.size(); ++i) {
                    const auto model=(preferred+i/copies)%variants;
                    if (!watch && !residents::compatible(preferred,model)) continue;
                    const auto& actor=pool[model+(i%copies)*variants];
                    if (actor.count && std::none_of(nearby.begin(),nearby.end(),[&](const Speaker& other) {
                        return other.actor.first==actor.first;
                    })) return actor;
                }
                return MapPreview::AnimatedActor{};
            };
            const auto actor=watch ? available(combat.speakers,0,1) :
                available(people.speakers,residents::speakerModel(name),residents::female.size());
            if (!actor.count) return;
            aiVector3D pos{p.x,0,p.z};
            if (shield.within(p.x,p.z,.1f)) {
                if (!player.sampleTerrain(p.x,p.z,pos.y)) return;
            } else if (!player.sampleStandingGround(p.x,p.z,pos.y)) return;
            nearby.push_back({p,pos,actor,name});
            facePlayer(nearby.back(),eye,map);
            map.setActorActive(actor,true);
        };
        ensure(castle,"Captain Rous",true);
        if (c.done(Watch)) ensure(kitPost,"Kit",true);
        else if (c.current==Watch) ensure(shield,"Kit",true);
        ensure(church,"Father Hugh");
        ensure(sexton,"Sexton");
        ensure(green,"Alice");
        ensure(inn,"Agnes");
        ensure(patrons,"The drinkers");
        ensure(market,"Nell");
        ensure(barn,"Joan");
        ensure(farmhand,"Farmhand");
        ensure(groom,"Groom");
        ensure(northwood,"Northwood farmer");
        ensure(wind,"Miller");
        ensure(fish,"Tom");
        ensure(porter,"Porter");
        ensure(robin,"Robin");
        if (c.current>=Mill) ensure(martin,"Martin");
        if (c.done(Mill)) ensure(mill,"Mill hand");
        if (c.current>=Stranger && c.progress[Stranger]<4) ensure(merchant,"The merchant");
        if (c.current>=Town) ensure(volunteers,"Volunteers");
        if (c.current==Battle) ensure(families,"Harbour families");
    }

    static void facePlayer(const Speaker& npc, const aiVector3D& eye, MapPreview& map) {
        aiMatrix4x4 t,r;
        aiMatrix4x4::Translation(npc.position,t);
        if (shield.within(npc.place.x,npc.place.z,.1f)) {
            aiMatrix4x4::RotationY(1.5707963f,r);
            NpcActionPose pose;
            pose.injured=true;
            map.setActorPose(npc.actor,t*r,0,0,pose);
            return;
        }
        aiMatrix4x4::RotationY(std::atan2(eye.x-npc.position.x,eye.z-npc.position.z),r);
        map.setActorPose(npc.actor,t*r,0,0);
    }

    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> bell{nullptr,SDL_DestroyAudioStream};
    bool alarm = false;
    World previous = World::Peace;
    MapPreview::PropGroup trail, landingShips;
    bool shipsLoaded = false;

    void loadShips(MapPreview& map) {
        // Both galleons share a waterline origin. Keep the anchorage and
        // offshore sails visible independently of campaign progress.
        const auto ship = [](float x, float z, float yaw) {
            aiMatrix4x4 t, r;
            aiMatrix4x4::Translation({x,.45f,z},t);
            aiMatrix4x4::RotationY(yaw,r);
            return t*r;
        };
        map.loadInstances("assets/objects/Harbour_Galleon_Horizon.glb",
            {ship(-175,1100,1.18f),ship(150,1020,-.92f)});
        // One upload, with the permanent ship first. Each transform adds
        // the same sequence of hull, sail and rigging meshes.
        const std::vector<aiMatrix4x4> fleet{
            ship(378,140,.22f), ship(398,230,-.68f), ship(340,280,.94f)};
        const auto first = map.placementCount();
        map.loadInstances("assets/objects/Harbour_Galleon_Battle.glb",fleet);
        landingShips.end = map.placementCount();
        landingShips.first = first + (landingShips.end-first)/fleet.size();
        shipsLoaded = true;
    }
    QuestScenery scenery;
    bool showingTrail = false;

    void loadTrail(MapPreview& map, const PlayerPhysics& ground) {
        // Ground each print separately after the terrain relief has been installed.
        const auto at=[&](Point p,float angle,float lift) {
            float y=0, east=0, south=0;
            ground.sampleTerrain(p.x,p.z,y);
            ground.sampleTerrain(p.x+.25f,p.z,east);
            ground.sampleTerrain(p.x,p.z+.25f,south);
            aiMatrix4x4 t,r,slope;
            aiMatrix4x4::Translation({p.x,y+lift,p.z},t);
            aiMatrix4x4::RotationY(angle,r);
            slope.b1=4*(east-y);
            slope.b3=4*(south-y);
            return t*slope*r;
        };
        trail.first=map.placementCount();
        map.loadInstances("assets/objects/Watch_Strap.glb",{at(stable,.45f,.012f)});
        map.loadInstances("assets/objects/Watch_Lantern.glb",{at(lantern,-.64f,.008f)});
        const auto& route=watchTrail;
        std::vector<aiMatrix4x4> prints;
        for (std::size_t i=1;i<std::size(route);++i) {
            const auto from=route[i-1];
            const float dx=route[i].x-from.x, dz=route[i].z-from.z;
            const float length=std::hypot(dx,dz);
            const int steps=int(length/.84f);
            for (int j=0;j<steps;++j) {
                const float side=prints.size()%2 ? .115f : -.115f;
                const float u=(j+.5f)/steps;
                Point p{from.x+dx*u+side*dz/length,from.z+dz*u-side*dx/length};
                prints.push_back(at(p,std::atan2(-dx,-dz)+side,.023f));
            }
        }
        map.loadInstances("assets/objects/Watch_Track.glb",prints);
        trail.end=map.placementCount();
    }

    void stageTown(const Campaign& c, MapPreview& map, const PlayerPhysics& player,
        const Peasants& people) {
        fires.clear();
        survivors.clear();
        const bool recovery = c.world()==World::Recovery;
        if (!recovery && c.world()!=World::Invasion) return;
        // Leave small fires at the damaged stalls until the boards are fitted.
        if (!recovery || c.progress[Ashes]<4) {
            for (Point p : {Point{261,140}, {201,153}, {194,154}, {-59,53}, {216,432}}) {
                if (c.done(Boats) && p.x>250) continue;
                float y=0;
                if (!player.sampleStandingGround(p.x,p.z,y)) continue;
                const float h = recovery ? 0.35f : 2.4f;
                for (bool cross : {false,true})
                    fires.push_back({FlameSprite::Hearth,{p.x,y,p.z},1.3f*h,h,cross});
            }
        }
        if (recovery) {
            // These two residents are reserved independently of the speaking cast.
            for (int i=0;i<2;++i) {
                if (!c.done(i ? Farms : Boats)) continue;
                const Point p=i ? Point{-57,51} : Point{261,140};
                float y=0;
                if (!player.sampleStandingGround(p.x,p.z,y)) continue;
                const auto& resident=people.survivors[i];
                aiMatrix4x4 t;
                aiMatrix4x4::Translation({p.x,y,p.z},t);
                map.setActorPose(resident,t,0,0);
                map.setActorActive(resident,true);
                if (resident.count) survivors.push_back({p.x,y,p.z});
            }
        }
    }
public:
    static float speakerHeight(Point place) {
        return shield.within(place.x,place.z,.1f) ? 1.04f : 1.89f;
    }
    template<class Visitor>
    void visitSpeakers(const Visitor& visit) const {
        for (const auto& npc : nearby) {
            visit(npc.position,npc.name.c_str(),speakerHeight(npc.place));
        }
        for (const auto& pos : survivors) visit(pos,"Survivor");
    }
    const aiVector3D* speakerAt(Point p) const {
        for (const auto& npc : nearby)
            if (npc.place.within(p.x,p.z,.1f)) return &npc.position;
        return nullptr;
    }
    const char* nameAt(Point p) const {
        for (const auto& npc : nearby)
            if (npc.place.within(p.x,p.z,.1f)) return npc.name.c_str();
        return nullptr;
    }
    void highlightClue(const Campaign& c,MapPreview& map) const { scenery.highlight(c,map); }
    std::vector<FlameSprite> fires;
    void update(const Campaign& c, const aiVector3D& eye, MapPreview& map, const PlayerPhysics& player,
        const Peasants& people, CampCombat& combat, float volume) {
        if (!shipsLoaded || previous!=c.world()) {
            if (!shipsLoaded) loadShips(map);
            map.setGroupVisible(landingShips,c.world()==World::Invasion);
            previous=c.world();
            stageTown(c,map,player,people);
        }
        if (previous==World::Recovery && c.progress[Ashes]>=4) fires.clear();
        const bool injured=c.current==Watch;
        if (injured!=showingTrail) {
            if (injured && trail.end==0) loadTrail(map,player);
            showingTrail=injured;
            map.setGroupVisible(trail,showingTrail);
        }
        updateSpeakers(c,eye,map,player,people,combat);
        scenery.update(c,map,player);
        const bool ring = c.current==Battle && c.progress[Battle]==0;
        if (ring && !alarm) {
            SDL_AudioSpec spec{};
            Uint8* bytes=nullptr;
            Uint32 length=0;
            if (SDL_LoadWAV("assets/world/audio/chime.wav",&spec,&bytes,&length)) {
                bell.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr));
                if (bell) {
                    SDL_SetAudioStreamGain(bell.get(),volume);
                    for (int i=0;i<4;++i) SDL_PutAudioStreamData(bell.get(),bytes,int(length));
                    SDL_ResumeAudioStreamDevice(bell.get());
                }
                SDL_free(bytes);
            }
        }
        if (!ring) bell.reset();
        alarm = ring;
    }
};
}
