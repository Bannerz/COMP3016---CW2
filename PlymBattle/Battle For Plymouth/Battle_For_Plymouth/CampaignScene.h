#pragma once
#include <algorithm>
#include <SDL3/SDL.h>
#include "Conversation.h"
#include "CampCombat.h"
#include "Peasants.h"

namespace story {
class Scene {
    struct Speaker {
        Point place;
        aiVector3D position;
        MapPreview::AnimatedActor actor;
        std::string name;
        const Objective* namedFor = nullptr;
        Service service = None;
    };
    std::vector<Speaker> nearby;
    std::vector<aiVector3D> survivors;

    void updateSpeakers(const Objective* objective, const aiVector3D& eye, MapPreview& map,
        const PlayerPhysics& player) {
        // Match resident streaming distances. Advancing dialogue or switching
        // quests must never reclaim a rig while the player is still beside it.
        nearby.erase(std::remove_if(nearby.begin(), nearby.end(), [&](const Speaker& npc) {
            if (npc.place.within(eye.x,eye.z,135.f)) return false;
            map.setActorActive(npc.actor,false);
            return true;
        }), nearby.end());

        for (const auto& npc : nearby)
            if (npc.place.within(eye.x,eye.z,8.f)) facePlayer(npc,eye,map);
        if (objective && conversationStep(*objective))
            ensureSpeaker(objective->place,eye,player);
    }

    void ensureSpeaker(Point p, const aiVector3D& eye, const PlayerPhysics& player) {
        if (!p.within(eye.x,eye.z,105.f) || smith.within(p.x,p.z) || speakerAt(p)) return;
        if (shield.within(p.x,p.z,.1f)) {
            // The standing clearance box would reject the wall behind his back.
            aiVector3D seat{p.x,0,p.z};
            if (!player.sampleTerrain(p.x,p.z,seat.y)) return;
            nearby.push_back({p,seat,{},"Kit"});
            return;
        }
        for (float a : {0.f,1.57f,3.14f,4.71f}) {
            aiVector3D pos{p.x+std::sin(a)*1.1f,0,p.z+std::cos(a)*1.1f};
            if (!player.sampleStandingGround(pos.x,pos.z,pos.y,true)) continue;
            nearby.push_back({p,pos,{}});
            break;
        }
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
    MapPreview::PropGroup trail;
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
            for (Point p : {Point{261,140}, {201,153}, {194,152}, {-59,51}, {215,432}}) {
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
                const Point p=i ? Point{-59,51} : Point{261,140};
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
    template<class Visitor>
    void visitSpeakers(const Visitor& visit) const {
        for (const auto& npc : nearby) {
            const bool seated=shield.within(npc.place.x,npc.place.z,.1f);
            visit(npc.position,npc.name.c_str(),seated ? 1.04f : 1.89f);
        }
        for (const auto& pos : survivors) visit(pos,"Survivor");
    }
    const aiVector3D* speakerAt(Point p) const {
        for (const auto& npc : nearby)
            if (npc.place.within(p.x,p.z,.1f)) return &npc.position;
        return nullptr;
    }
    std::vector<FlameSprite> fires;
    void update(const Campaign& c, const aiVector3D& eye, MapPreview& map, const PlayerPhysics& player,
        const Peasants& people, CampCombat& combat, float volume) {
        if (previous!=c.world()) {
            previous=c.world();
            stageTown(c,map,player,people);
        }
        if (previous==World::Recovery && c.progress[Ashes]>=4) fires.clear();
        const bool injured=c.current==Watch && c.progress[Watch]>=1;
        if (injured!=showingTrail) {
            if (injured && trail.end==0) loadTrail(map,player);
            showingTrail=injured;
            map.setGroupVisible(trail,showingTrail);
        }
        if (!injured) {
            nearby.erase(std::remove_if(nearby.begin(),nearby.end(),[&](const Speaker& npc) {
                if (!shield.within(npc.place.x,npc.place.z,.1f)) return false;
                map.setActorActive(npc.actor,false);
                return true;
            }),nearby.end());
        }
        updateSpeakers(c.objective(),eye,map,player);
        if (injured) ensureSpeaker(shield,eye,player);
        const auto service=story::nearby(c,eye.x,eye.z);
        if (service!=None)
            ensureSpeaker(servicePlace(service,eye.x,eye.z),eye,player);
        // Reuse the dialogue identity until a new speaker takes this location.
        const auto* step=c.objective();
        for (auto& npc : nearby) {
            const bool quest=step && conversationStep(*step) && npc.place.within(step->place.x,step->place.z,.1f);
            const auto job=story::nearby(c,npc.place.x,npc.place.z);
            const auto place=servicePlace(job,npc.place.x,npc.place.z);
            const auto role=npc.place.within(place.x,place.z,.1f) ? job : None;
            if (npc.actor.count && !quest && role==None) continue;
            if (npc.actor.count && npc.namedFor==(quest ? step : nullptr) && npc.service==role) continue;
            const bool seated=shield.within(npc.place.x,npc.place.z,.1f);
            const std::string name=seated ? "Kit" : conversation(c,quest,role,nullptr).name;
            const bool watch=seated || castle.within(npc.place.x,npc.place.z,8) ||
                yard.within(npc.place.x,npc.place.z) || name=="Kit" || name=="Rous" || name=="Captain Rous";
            const auto available = [&](const auto& pool, unsigned preferred, unsigned variants) {
                // Try both copies of a civilian model before another compatible appearance.
                const auto copies=pool.size()/variants;
                for (std::size_t i=0; i<pool.size(); ++i) {
                    const auto model=(preferred+i/copies)%variants;
                    if (!watch && !residents::compatible(preferred,model)) continue;
                    const auto& actor=pool[model+(i%copies)*variants];
                    if (actor.count && std::none_of(nearby.begin(),nearby.end(),[&](const Speaker& other) {
                        return &other!=&npc && other.actor.count && other.actor.first==actor.first;
                    })) return actor;
                }
                return MapPreview::AnimatedActor{};
            };
            const unsigned model=residents::speakerModel(name);
            const auto actor=watch ? available(combat.speakers,0,1) : available(people.speakers,model,residents::female.size());
            if (!actor.count) continue;
            if (!npc.actor.count || npc.actor.first!=actor.first) {
                if (npc.actor.count) map.setActorActive(npc.actor,false);
                npc.actor=actor;
                facePlayer(npc,eye,map);
                map.setActorActive(actor,true);
            }
            npc.namedFor=quest ? step : nullptr;
            npc.service=role;
            npc.name=name;
        }
        nearby.erase(std::remove_if(nearby.begin(),nearby.end(),[](const Speaker& npc) {
            return !npc.actor.count;
        }),nearby.end());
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
