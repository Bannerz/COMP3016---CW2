#pragma once
#include <SDL3/SDL.h>
#include "Campaign.h"
#include "CampCombat.h"
#include "Peasants.h"

namespace story {
// One speaker at the tracked objective, drawn from the existing resident rigs.
class Scene {
    MapPreview::AnimatedActor speaker{};
    const Objective* last = nullptr;
    aiVector3D position;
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
    std::vector<FlameSprite> fires;
    void update(const Campaign& c, const aiVector3D& eye, MapPreview& map, const PlayerPhysics& player,
        const Peasants& people, CampCombat& combat, float volume) {
        if (previous!=c.world()) {
            previous=c.world();
            stageTown(c,map,player,people);
        }
        if (previous==World::Recovery && c.progress[Ashes]>=4) fires.clear();
        const auto* o = c.objective();
        if (o != last) {
            if (speaker.count) map.setActorActive(speaker,false);
            speaker = {};
            last = o;
            if (o && !o->enemies && !smith.within(o->place.x,o->place.z) &&
                (o->action==Talk || o->action==Armour || o->action==Choice ||
                 o->action==Deliver || o->action==Report)) {
                Point p=o->place;
                const bool watch = castle.within(p.x,p.z,8) || yard.within(p.x,p.z) || shield.within(p.x,p.z);
                const int model = inn.within(p.x,p.z) ? 1 : church.within(p.x,p.z) ? 2 :
                    market.within(p.x,p.z) ? 3 : barn.within(p.x,p.z) ? 4 : fish.within(p.x,p.z) ? 5 : 0;
                for (float a : {0.f,1.57f,3.14f,4.71f}) {
                    position={p.x+std::sin(a)*1.1f,0,p.z+std::cos(a)*1.1f};
                    if (!player.sampleStandingGround(position.x,position.z,position.y,true)) continue;
                    speaker = watch ? combat.speaker : people.speakers[model];
                    map.setActorActive(speaker,true);
                    break;
                }
            }
        }
        if (speaker.count) {
            aiMatrix4x4 t,r;
            aiMatrix4x4::Translation(position,t);
            aiMatrix4x4::RotationY(std::atan2(eye.x-position.x,eye.z-position.z),r);
            map.setActorPose(speaker,t*r,0,0);
        }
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
