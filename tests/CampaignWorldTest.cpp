// Run from the repository root with the exported world and PhysX available.
#include "Campaign.h"
#include "Exploration.h"
#include "PlayerPhysics.h"
#include <cstdio>

int main() {
    PlayerPhysics player;
    if (!player.start("assets/world/terrain.bin","assets/world/colliders.bin","assets/world/interiors.bin")) return 1;
    for (const auto& stop : exploration::travelPoints) {
        float feet=stop.feetY;
        if (stop.terrainArrival) {
            if (!player.sampleTerrain(stop.x,stop.z,feet) || feet<=.75f) return 1;
            feet+=.15f;
        }
        if (!player.trySetFeet({stop.x,feet,stop.z},.65f)) {
            std::printf("Blocked fast travel arrival at %s\n",stop.name);
            return 1;
        }
    }
    int tested=0, failures=0;
    for (auto& q : story::book) for (auto& step : q.steps) {
        auto p = step.place;
        // The player approaches seated Kit from the lane, not inside the wall.
        const bool kit = story::shield.within(p.x,p.z,.1f);
        if (kit) p.x += 1.2f;
        float y = 0;
        bool ground = player.sampleStandingGround(p.x,p.z,y);
        bool fits = ground && player.trySetFeet({p.x,y+0.15f,p.z},0.65f);
        if (kit && fits && step.action==story::Talk)
            fits = player.clearMeleePath({p.x,y+1.65f,p.z},{step.place.x,y+.8f,p.z});
        if (kit && fits && step.action==story::Shield) {
            fits=false;
            // Match the first available pickup position in main.cpp.
            for (auto spot : {story::Point{-577.60f,-235},story::Point{-577.45f,-233},story::lane}) {
                float h;
                if (!player.sampleStandingGround(spot.x,spot.z,h)) continue;
                fits = std::hypot(p.x-spot.x,y-h,p.z-spot.z)<=2.f &&
                    player.clearMeleePath({p.x,y+1.65f,p.z},{spot.x,h+.46f,spot.z});
                break;
            }
        }
        // Inspect and Reach use proximity. Check a real standing position
        // inside the interaction radius when scenery occupies the marker.
        if (!fits && (step.action==story::Inspect || step.action==story::Reach) && !step.enemies) {
            float floor;
            if (player.sampleTerrain(p.x,p.z,floor)) {
                for (int i=0;i<8 && !fits;++i) {
                    float x=p.x+std::cos(i*.785398f), z=p.z+std::sin(i*.785398f);
                    fits=player.sampleStandingGround(x,z,y) && std::abs(y-floor)<=4 &&
                        player.trySetFeet({x,y+.15f,z},.65f);
                }
            }
        }
        int space = 0;
        if (step.enemies && fits) {
            for (int i=0;i<8;++i) {
                float x=p.x+3*std::sin(i*0.785398f), z=p.z+3*std::cos(i*0.785398f), h=0;
                if (player.sampleStandingGround(x,z,h) && std::abs(h-y)<2 &&
                    player.clearMeleePath({p.x,y+1.3f,p.z},{x,h+1.3f,z})) ++space;
            }
        }
        if (!fits || space<step.enemies) {
            std::printf("Check %s (%g, %g), ground %d, fits %d, spaces %d\n",step.task,p.x,p.z,ground,fits,space);
            ++failures;
        }
        ++tested;
    }
    std::printf("Tested %d objectives, %d failures\n",tested,failures);
    // Verify the live capsule fits under a beam, keeps its feet in place,
    // and stands automatically after leaving the obstruction.
    float y=0;
    const auto farm=story::farm;
    if (!player.sampleStandingGround(farm.x,farm.z,y) ||
        !player.trySetFeet({farm.x,y+0.10f,farm.z},0.65f)) return 2;
    for (int i=0;i<20;++i) player.update(0,0,false,0.016f);
    const auto before=player.feet();
    player.updateStance(true,0.08f);
    if (player.eyeHeight()>=1.65f || player.eyeHeight()<=1.02f) return 3;
    player.updateStance(true,0.15f);
    if (!player.sneaking() || std::abs(before.y-player.feet().y)>0.001) return 4;
    if (!player.addStaticBox({farm.x,y+1.4f,farm.z},{0.65f,0.1f,0.65f})) return 5;
    player.updateStance(false,0.3f);
    player.update(0,0,true,0.016f);
    if (!player.needsHeadroom() || !player.sneaking() || !player.isGrounded()) return 6;
    for (int i=0;i<80;++i) player.update(1.65f,0,false,0.016f);
    player.updateStance(false,0.3f);
    if (player.crouched() || player.needsHeadroom() || player.eyeHeight()!=1.65f) return 7;
    std::puts("Crouch and automatic standing passed");
    return failures != 0;
}
