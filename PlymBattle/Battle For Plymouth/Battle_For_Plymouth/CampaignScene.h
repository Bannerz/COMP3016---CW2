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
    };
    std::vector<Speaker> nearby;

    void updateSpeakers(const Objective* objective, const aiVector3D& eye, MapPreview& map,
        const PlayerPhysics& player, const Peasants& people, const CampCombat& combat) {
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
            ensureSpeaker(objective->place,eye,map,player,people,combat);
    }

    void ensureSpeaker(Point p, const aiVector3D& eye, MapPreview& map,
        const PlayerPhysics& player, const Peasants& people, const CampCombat& combat) {
        if (!p.within(eye.x,eye.z,105.f) || smith.within(p.x,p.z) || speakerAt(p)) return;
        const bool watch = castle.within(p.x,p.z,8) || yard.within(p.x,p.z) || shield.within(p.x,p.z);
        const unsigned model = inn.within(p.x,p.z) ? 1 : church.within(p.x,p.z) ? 2 :
            market.within(p.x,p.z) ? 3 : barn.within(p.x,p.z) ? 4 : fish.within(p.x,p.z) ? 5 : 0;
        const auto available = [&](const auto& pool) {
            for (std::size_t i=0; i<pool.size(); ++i) {
                const auto& actor = pool[(model+i)%pool.size()];
                if (actor.count && std::none_of(nearby.begin(),nearby.end(),
                    [&](const Speaker& npc) { return npc.actor.first==actor.first; }))
                    return actor;
            }
            return MapPreview::AnimatedActor{};
        };
        const auto actor = watch ? available(combat.speakers) : available(people.speakers);
        if (!actor.count) return;
        for (float a : {0.f,1.57f,3.14f,4.71f}) {
            aiVector3D pos{p.x+std::sin(a)*1.1f,0,p.z+std::cos(a)*1.1f};
            if (!player.sampleStandingGround(pos.x,pos.z,pos.y,true)) continue;
            nearby.push_back({p,pos,actor});
            facePlayer(nearby.back(),eye,map);
            map.setActorActive(actor,true);
            break;
        }
    }

    static void facePlayer(const Speaker& npc, const aiVector3D& eye, MapPreview& map) {
        aiMatrix4x4 t,r;
        aiMatrix4x4::Translation(npc.position,t);
        aiMatrix4x4::RotationY(std::atan2(eye.x-npc.position.x,eye.z-npc.position.z),r);
        map.setActorPose(npc.actor,t*r,0,0);
    }

    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> bell{nullptr,SDL_DestroyAudioStream};
    bool alarm = false;
    World previous = World::Peace;

    void stageTown(const Campaign& c, MapPreview& map, const PlayerPhysics& player,
        const Peasants& people) {
        fires.clear();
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
            }
        }
    }
public:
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
        updateSpeakers(c.objective(),eye,map,player,people,combat);
        const auto service=story::nearby(c,eye.x,eye.z);
        if (service!=None)
            ensureSpeaker(servicePlace(service,eye.x,eye.z),eye,map,player,people,combat);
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
