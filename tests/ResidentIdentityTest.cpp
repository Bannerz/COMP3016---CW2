#include "ResidentIdentity.h"
#include "Conversation.h"
#include <cassert>
#include <fstream>
#include <set>

int main()
{
    using namespace residents;
    std::ifstream spawns("assets/people/SettlementSpawns.txt");
    assert(spawns);
    std::set<std::string> names;
    for (std::string line; std::getline(spawns,line);) {
        std::istringstream row(line);
        float x, z;
        if (!(row >> x >> z)) continue;
        const auto id = names.size();
        const auto name = nameFor(id);
        const auto added = names.insert(name);
        assert(added.second);
        assert(nameFor(id) == name);
        for (unsigned slot = 0; slot < female.size(); ++slot)
            assert(compatible(id,slot) == (slot % 2 == id % 2));
    }
    assert(!names.empty());
    for (auto name : {"Agnes","Alice","Joan","Nell","Joan, Brookfield","Nell, baker"}) assert(female[speakerModel(name)]);
    for (auto name : {"Father Hugh","Hugh","Martin","Tom","Robin","The merchant","Sexton"})
        assert(!female[speakerModel(name)]);
    story::Campaign c;
    for (auto role : {story::Supper,story::Trade,story::Harvest,story::Catch,story::Chapel}) {
        const auto npc = story::conversation(c,false,role,nullptr);
        assert(female[speakerModel(npc.name)] ==
               (role==story::Supper || role==story::Trade || role==story::Harvest));
    }
}
