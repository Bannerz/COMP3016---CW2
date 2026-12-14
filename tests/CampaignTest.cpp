#include "Conversation.h"
#include "SmithQuest.h"
#include <cassert>
#include <sstream>
using namespace story;

void roundTrip(const Campaign& c) {
    assert(c.valid());
    std::stringstream stream;
    c.write(stream);
    Campaign copy;
    assert(copy.read(stream));
    assert(copy.bag.items==c.bag.items && copy.bag.wait==c.bag.wait);
    std::ostringstream result;
    copy.write(result);
    assert(result.str()==stream.str());
}

void step(Campaign& c, bool alternate=false) {
    roundTrip(c);
    assert(c.objective() && c.dialogue(alternate));
    const auto& objective = *c.objective();
    if (conversationStep(objective)) {
        const auto before = c.progress;
        auto menu = conversation(c,true,nearby(c,objective.place.x,objective.place.z),nullptr);
        assert(c.progress == before && !menu.name.empty() && !menu.speech.empty());
        assert(menu.topics.front().reply == Reply::Quest && menu.topics.back().reply == Reply::Leave);
        assert((menu.topics[1].reply == Reply::Alternative) == bool(objective.alternative));
        for (const auto& topic : menu.topics)
            assert(!topic.text.empty() && wrapSpeech(topic.text,42).size() <= 2);
        menu.answer(alternate && objective.alternative ? Reply::Alternative : Reply::Quest,c.dialogue(alternate));
        assert(!menu.speech.empty() && wrapSpeech(menu.speech,44).size() <= 4);
        for (const auto& topic : menu.topics)
            assert(topic.reply != Reply::Quest && topic.reply != Reply::Alternative);
        assert(menu.topics.back().reply == Reply::Leave);
    }
    if (c.objective()->enemies) {
        assert(c.opponents()[0]>0);
        c.fighting = true;
        assert(!c.track(Sheep));
        roundTrip(c);
        c.fighting = false; // yield, then retry
        roundTrip(c);
        c.fighting = true;
    }
    c.advance(alternate);
    roundTrip(c);
}

void finish(Campaign& c, int id, bool alt=false) {
    assert(c.track(id));
    for (int i=0;i<c.size(id) && !c.done(id);++i) {
        assert(c.target()==id);
        step(c,alt);
    }
    assert(c.done(id) && !c.track(id));
}

int main() {
    for (auto& q : book) {
        assert(q.title && q.steps.size()>0 && q.steps.size()<=9);
        for (auto& s : q.steps) assert(s.enemies>=0 && s.enemies<=4);
    }
    Campaign patrol;
    finish(patrol,Iron);
    step(patrol); // Joan
    assert(patrol.objective()->action==Inspect && !patrol.watchAmbush());
    step(patrol); // strap
    assert(patrol.objective()->place.within(lantern.x,lantern.z,.1f));
    step(patrol); // lantern
    assert(conversation(patrol,true,None,nullptr).name=="Kit" && !patrol.watchAmbush());
    step(patrol); // commit Kit's reply
    assert(patrol.watchAmbush() && patrol.objective()->enemies==2);
    step(patrol);
    assert(!patrol.watchAmbush() && patrol.objective()->action==Shield);

    Campaign jobs;
    auto will = conversation(jobs,true,Smith,nullptr);
    assert(will.name=="Will" && jobs.progress[Iron]==0);
    will.answer(Reply::Quest,jobs.dialogue(false));
    assert(will.speech.find("Will:")==std::string::npos && will.topics.front().reply==Reply::Work);
    assert(!conversationStep(book[Iron].steps[1]));
    for (Service service : {Stable, Labour, Harvest, Catch}) {
        serve(jobs,service);
        const auto purse=jobs.pennies;
        const auto items=jobs.bag.items;
        const auto job = conversation(jobs,false,service,nullptr).topics.front();
        assert(!job.enabled && job.text.find("10:00")!=std::string::npos);
        serve(jobs,service);
        assert(jobs.pennies==purse && jobs.bag.items==items);
    }
    assert(jobs.pennies==6 && jobs.bag.food()==2);
    jobs.bag.tick(599);
    assert(conversation(jobs,false,Stable,nullptr).topics.front().text.find("0:01")!=std::string::npos);
    jobs.bag.tick(1);
    serve(jobs,Stable);
    assert(jobs.pennies==7 && jobs.eat(SmokedFish)==40 && !jobs.eat(SmokedFish));
    jobs.bag.items[Buckle]=1;
    assert(!jobs.sell(Buckle,false) && !jobs.sell(Bread,true));
    assert(jobs.sell(Buckle,true) && jobs.pennies==9 && !jobs.sell(Buckle,true));
    assert(money(253)=="1 pound  1s  1d");
    jobs.advance();
    jobs.advance();
    assert(jobs.questItems().size()==2);
    jobs.advance();
    assert(jobs.questItems().size()==1);
    SmithQuest smithQuest;
    using I=SmithQuest::Interaction;
    assert(smithQuest.interactAt(SmithQuest::smithX,SmithQuest::smithY,SmithQuest::smithZ,0,true)==I::BorrowSword);
    assert(smithQuest.interactAt(camp.x,0,camp.z,0,true)==I::ChestGuarded);
    assert(smithQuest.interactAt(camp.x,0,camp.z,0,false)==I::SearchChest);
    assert(smithQuest.interactAt(SmithQuest::smithX,SmithQuest::smithY,SmithQuest::smithZ,0,false)==I::ReturnIron);
    for (int flags=0;flags<32;++flags) {
        Campaign c;
        assert(!c.track(Muster) && !c.track(Sheep));
        for (int i=Iron;i<Town;++i) finish(c,i,flags%2);
        assert(c.chose(Stranger)==bool(flags%2));
        if (flags==31) {
            assert(c.track(Sheep));
            step(c);
            for (int i=Grave;i<Count;++i) finish(c,i,true);
            finish(c,Sheep);
            assert(c.chose(Debt) && c.chose(Pint));
            assert(serve(c,Chapel).healing && c.blessed);
            assert(nearby(c,mill.x,mill.z)==Labour);
            const int purse=c.pennies;
            assert(extra(c,Smith,1) && c.lined && c.pennies==purse-6);
            assert(!extra(c,Smith,1));
            assert(extra(c,Catch,1) && c.fishOrder);
            roundTrip(c);
            serve(c,Supper);
            assert(!c.fishOrder && c.pennies==purse-1);
            assert(extra(c,Supper,6) && c.pennies==purse);
            assert(extra(c,Supper,1) && c.pennies==purse);
            assert(extra(c,Catch,1) && !c.fishOrder);
            c.bag.tick(600);
            assert(extra(c,Supper,1) && c.pennies==purse-1);
            assert(extra(c,Catch,1) && c.fishOrder);
        }
        assert(c.target()==Refuge);
        finish(c,Muster);
        assert(!c.requiredReady());
        finish(c,Refuge);
        finish(c,Town);
        int bit=1;
        for (int id : {Forge,Grain,Boats,Farms,Militia}) {
            if (flags&bit) finish(c,id);
            bit*=2;
        }
        assert(c.requiredReady() && !c.track(Honour));
        if (flags==31) assert(c.preparedness()==100);
        finish(c,Night);
        assert(c.world()==World::Invasion && !c.track(Grave) && !c.track(Forge));
        assert((c.opponents()[2]==0)==c.done(Militia));
        finish(c,Battle);
        assert(c.world()==World::Recovery);
        finish(c,Ashes);
        assert(!c.objective());
        if (!flags) finish(c,Horse);
        c.progress[Iron]=0;
        assert(!c.valid());
    }
}
