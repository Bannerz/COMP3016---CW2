// Link without MapPreview.cpp. Test combat and collision without opening a window.
#define GLEW_STATIC
#include "Campaign.h"
#include "CampCombat.h"
#include "Peasants.h"
#include "PlayerLocomotion.h"
#include <cassert>

bool MapPreview::loadInstances(const char*, const std::vector<aiMatrix4x4>& transforms,
    std::vector<AnimatedActor>* actors) {
    static std::size_t index = 0;
    for (const auto& t : transforms) actors->push_back({index++,1,t});
    return true;
}
void MapPreview::setActorActive(const AnimatedActor&,bool) {}
void MapPreview::setActorFrozen(const AnimatedActor&,bool) {}
bool MapPreview::ragdollSegments(const AnimatedActor&,RagdollRig::Segments&) const { return false; }
void MapPreview::beginRagdoll(const AnimatedActor&) {}
void MapPreview::applyRagdoll(const AnimatedActor&,const RagdollRig::Deltas&,const aiVector3D&,const aiVector3D&,bool) {}
void MapPreview::setActorPose(const AnimatedActor&,const aiMatrix4x4&,double,float,const NpcActionPose&) {}

int main() {
    PlayerPhysics player;
    assert(player.start("assets/world/terrain.bin","assets/world/colliders.bin","assets/world/interiors.bin"));
    MapPreview map;
    Peasants people;
    CampCombat combat;
    combat.load(map,player);
    combat.loadTownGuards(map,player);
    assert(combat.remaining()==4);
    story::Campaign c;
    while (c.objective()) {
        const auto& step = *c.objective();
        if (step.enemies) {
            aiVector3D pos{step.place.x,0,step.place.z};
            assert(player.sampleStandingGround(pos.x,pos.z,pos.y));
            assert(player.trySetFeet({pos.x,pos.y+0.15f,pos.z},0.65f));
            assert(combat.startWave(pos,c.opponents(),step.action==story::Duel,player,map));
            assert(combat.remaining()==step.enemies);
            PlayerLocomotion locomotion;
            // The stationary test player turns towards the nearest active opponent.
            // Restore resources so this tests reachability, not encounter balance.
            for (int frame=0;frame<2000 && combat.remaining();++frame) {
                float distance=100, yaw=0;
                combat.visitCombatants([&](const NpcCombatant& npc) {
                    float d=(npc.position-pos).Length();
                    if (npc.reaction==NpcCombatant::Reaction::Fight && npc.health>0 && d<distance) {
                        distance=d;
                        yaw=std::atan2(npc.position.x-pos.x,pos.z-npc.position.z);
                    }
                });
                locomotion.restoreStamina(1);
                combat.heal(100);
                if (distance<2.5f) combat.startSwing(locomotion,true);
                combat.update(.033f,true,pos,1.6f,yaw,0,player,map,people,locomotion);
                if (c.current==story::Battle) combat.support(.033f,1,false,player,map);
            }
            std::printf("%s, %d remaining\n",step.task,combat.remaining());
            assert(!combat.remaining());
            combat.endWave(map);
        }
        c.advance();
        if (c.current==story::Bells && !c.done(story::Honour)) assert(c.track(story::Honour));
    }
    assert(c.done(story::Ashes) && c.done(story::Honour));

    // Check both damage paths, including the second swing while already spotted.
    aiVector3D site{story::farm.x,0,story::farm.z};
    assert(player.sampleStandingGround(site.x,site.z,site.y));
    for (bool low : {true,false}) for (bool sword : {true,false}) {
        assert(combat.startWave(site,{150,0,0,0},false,player,map));
        aiVector3D pos;
        combat.visitCombatants([&](const NpcCombatant& npc) {
            if (npc.health==150) pos=npc.position;
        });
        pos.z+=1.43f;
        assert(player.sampleStandingGround(pos.x,pos.z,pos.y));
        assert(player.trySetFeet({pos.x,pos.y+0.10f,pos.z},0.65f));
        player.updateStance(low,0.25f);
        for (int i=0;i<20;++i) player.update(0,0,false,0.016f);
        assert(player.sneaking()==low);
        PlayerLocomotion walk;
        walk.updateBob(low ? PlayerLocomotion::sneakSpeed : 0.f,0.016f);
        const auto tick=[&] {
            combat.update(.016f,true,pos,player.eyeHeight(),0,0,player,map,people,walk);
        };
        tick();
        assert(!combat.inBattle());
        if (!low) {
            walk.updateBob(PlayerLocomotion::walkSpeed,0.016f);
            tick();
            assert(combat.inBattle());
            combat.endWave(map);
            assert(combat.startWave(site,{150,0,0,0},false,player,map));
            walk.updateBob(0,0.016f);
            tick();
            assert(!combat.inBattle());
        }
        combat.startSwing(walk,sword);
        for (int i=0;i<39;++i) tick();
        const float base = sword ? 30.f : 14.f;
        assert(combat.sneakHit() && combat.savedBanditHealth()[0]==150-2*base);
        assert(combat.inBattle());
        combat.startSwing(walk,sword);
        for (int i=0;i<20;++i) tick();
        assert(combat.savedBanditHealth()[0]==150-3*base);
        combat.endWave(map);
    }
    std::puts("Double damage and normal follow-up passed");
}
