// Link without MapPreview.cpp. Test combat and collision without opening a window.
#define GLEW_STATIC
#include "Campaign.h"
#include "QuestScenery.h"
#include "CampCombat.h"
#include "Peasants.h"
#include "PlayerLocomotion.h"
#include <cassert>
#include <set>

bool MapPreview::loadInstances(const char*, const std::vector<aiMatrix4x4>& transforms,
    std::vector<AnimatedActor>* actors) {
    static std::size_t index = 0;
    if (!actors) return true;
    for (const auto& t : transforms) actors->push_back({index++,1,t});
    return true;
}
static std::set<std::size_t> active;
void MapPreview::setActorActive(const AnimatedActor& actor,bool enabled) {
    if (enabled) active.insert(actor.first);
    else active.erase(actor.first);
}
void MapPreview::setActorFrozen(const AnimatedActor&,bool) {}
bool MapPreview::ragdollSegments(const AnimatedActor&,RagdollRig::Segments&) const { return false; }
void MapPreview::beginRagdoll(const AnimatedActor&) {}
void MapPreview::applyRagdoll(const AnimatedActor&,const RagdollRig::Deltas&,const aiVector3D&,const aiVector3D&,bool) {}
void MapPreview::setActorPose(const AnimatedActor&,const aiMatrix4x4&,double,float,const NpcActionPose&) {}

int main() {
    PlayerPhysics player;
    assert(player.start("assets/world/terrain.bin","assets/world/colliders.bin","assets/world/interiors.bin"));
    MapPreview map;
    story::QuestScenery::loadChurchyard(map,player);
    Peasants people;
    CampCombat combat;
    combat.load(map,player);
    combat.loadTownGuards(map,player);
    assert(combat.remaining()==4);
    // Starting from the edges of the quay must not move the landing onto water.
    // Use the real Sutton travel arrival. The terrain under the deck is at 0.64m.
    assert(player.trySetFeet({268.9f,2.9f,134},.65f));
    assert(combat.startEncounter(story::quay.x,story::quay.z,{90,90,90,0},false,player,map));
    combat.visitCombatants([&](const NpcCombatant& npc) {
        if (npc.health && story::quay.within(npc.position.x,npc.position.z,10))
            assert(npc.position.y>2.6f && npc.position.y<3.1f);
    });
    combat.endWave(map);
    int approaches=0;
    for (int dx=-7;dx<=7;++dx) for (int dz=-7;dz<=7;++dz) {
        float x=story::quay.x+dx,z=story::quay.z+dz,y;
        if (dx*dx+dz*dz>49 || !player.sampleStandingGround(x,z,y) ||
            !player.trySetFeet({x,y+.15f,z},.65f)) continue;
        assert(y>2.6f);
        assert(combat.startEncounter(story::quay.x,story::quay.z,{90,90,90,0},false,player,map));
        assert(combat.remaining()==3);
        combat.endWave(map);
        ++approaches;
    }
    assert(approaches>50);
    std::printf("%d quay approaches passed\n",approaches);
    NpcCombatant guard;
    guard.updateDraw(true,.21f);
    assert(guard.weaponDraw>0 && guard.weaponDraw<1);
    guard.updateDraw(true,.3f);
    assert(guard.weaponDraw==1);
    guard.updateDraw(false,.65f);
    assert(guard.weaponDraw==0);
    guard.loot=NpcCombatant::Loot::Buckle;
    int pennies=0, buckles=0;
    assert(guard.takeLoot(pennies,buckles) && buckles==1 && pennies==0);
    assert(!guard.takeLoot(pennies,buckles));
    story::Campaign c;
    while (c.objective()) {
        const auto& step = *c.objective();
        if (step.enemies) {
            aiVector3D pos{step.place.x,0,step.place.z};
            if (c.current==story::Battle && !c.progress[story::Battle]) pos.x=268.9f;
            assert(player.sampleStandingGround(pos.x,pos.z,pos.y));
            assert(player.trySetFeet({pos.x,pos.y+0.15f,pos.z},0.65f));
            assert(combat.startEncounter(step.place.x,step.place.z,c.opponents(),step.action==story::Duel,player,map,c.watchAmbush()));
            assert(combat.remaining()==step.enemies);
            const int before=combat.enemiesDefeated;
            float mx=0,mz=0;
            assert(combat.nearestOpponent(pos.x,pos.z,mx,mz));
            assert(step.place.within(mx,mz,13));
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
            assert(combat.enemiesDefeated-before==(step.action==story::Duel ? 0 : step.enemies));
            assert(!combat.nearestOpponent(pos.x,pos.z,mx,mz));
            std::vector<aiVector3D> bodies;
            std::vector<std::size_t> ids;
            combat.visitCombatants([&](const NpcCombatant& npc) {
                if (npc.loot==NpcCombatant::Loot::Pennies) {
                    bodies.push_back(npc.position);
                    ids.push_back(npc.actor.first);
                }
            });
            assert(bodies.size()==(step.action==story::Duel ? 0 : step.enemies));
            combat.endWave(map);
            for (int i=0;i<12;++i)
                combat.update(.033f,true,pos,1.6f,0,0,player,map,people,locomotion);
            for (auto id : ids) assert(active.count(id));
            if (c.watchAmbush()) {
                for (auto point : bodies) {
                    const auto eye = point + aiVector3D(0,1.6f,0);
                    assert(!combat.lootTarget(eye,0,0,player));
                    assert(!combat.lootTarget(eye+aiVector3D(0,5,0),0,1.5f,player));
                    auto* target = combat.lootTarget(eye,0,1.5f,player);
                    assert(target && target->takeLoot(pennies,buckles));
                    assert(!target->takeLoot(pennies,buckles));
                    assert(combat.lootTarget(eye,0,1.5f,player)!=target);
                }
                assert(pennies==step.enemies);
            }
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
        assert(std::abs(combat.enemyHealth()-(150-3*base)/150)<.001f);
        combat.endWave(map);
        assert(combat.enemyHealth()<0);
    }
    std::puts("Double damage and normal follow-up passed");
}
