#pragma once

#include "CampaignServices.h"
#include <algorithm>
#include <sstream>

namespace story {
enum class Reply { Idle, Quest, Alternative, Work, Extra, Repair, Local, Leave };

struct Topic {
    Reply reply;
    std::string text;
    bool enabled = true;
};

inline bool conversationStep(const Objective& step) {
    return !step.enemies && !step.activity && (step.playerLine || step.action==Talk || step.action==Choice ||
        step.action==Deliver || step.action==Armour || step.action==Report);
}

inline Point servicePlace(Service service, float x, float z) {
    switch (service) {
    case Chapel: return church;
    case Supper: return inn;
    case Trade: return market;
    case Harvest: return barn.within(x,z,6) ? barn : farmhand;
    case Labour: return wind.within(x,z,6) ? wind : mill.within(x,z,6) ? mill : martin;
    case Stable: return groom;
    case Guard: return kitPost;
    case Smith: return smith;
    case Catch: return fish;
    case Rumour: return porter;
    default: return {x,z};
    }
}

inline std::vector<std::string> wrapSpeech(const std::string& text, std::size_t limit) {
    std::istringstream words(text);
    std::vector<std::string> lines;
    for (std::string word; words>>word;) {
        if (lines.empty() || lines.back().size()+1+word.size()>limit) lines.push_back(word);
        else lines.back()+=" "+word;
    }
    return lines;
}

struct Conversation {
    Service service = None;
    std::string name, speech, local;
    std::vector<Topic> topics;

    void say(std::string line) {
        const auto split=line.find(": ");
        if (split!=std::string::npos && split<18 && line.find_first_of("!.?")>split) {
            line.erase(0,split+2);
        }
        speech=line;
    }

    // Remove both sides of a decision together. A second click must never
    // commit the next objective or charge twice for the same service.
    void answer(Reply chosen,const std::string& line) {
        say(line);
        topics.erase(std::remove_if(topics.begin(),topics.end(),[&](const Topic& option) {
            if (chosen==Reply::Quest || chosen==Reply::Alternative)
                return option.reply==Reply::Quest || option.reply==Reply::Alternative;
            return option.reply==chosen;
        }),topics.end());
    }
};

inline Conversation conversation(const Campaign& c, bool quest, Service service, const char* repair,
                                 bool northwoodKnown = false) {
    Conversation menu;
    menu.service=service;
    auto& options=menu.topics;
    const auto add=[&](Reply reply,std::string label,Job job=JobCount) {
        const double delay=job==JobCount ? 0 : c.bag.wait[job];
        if (delay>0) label+="   "+remaining(delay);
        options.push_back({reply,label,delay<=0});
    };
    const char* names[]={"Resident","Father Hugh","Agnes","Nell","Joan","Miller",
        "Groom","Watchman","Will","Tom","Porter"};
    const char* greetings[]={"What can I do for you?","Come in. What troubles you?",
        "There's a place by the fire. What will you have?","Fresh bread this morning. What do you need?",
        "Have you come to lend a hand?","Mind the stones. What brings you to the mill?",
        "Easy now. She's a little restless today.","What brings you to the castle?",
        "Give me a moment to set the hammer down. What do you need?",
        "The tide's turning. Are you here for the boats?","Careful where you step on the quay."};
    menu.name=names[service];
    menu.speech=greetings[service];
    if (service==Guard) menu.name=c.done(Watch) ? "Kit" : "Watch";
    if (quest) {
        const auto& step=*c.objective();
        const std::string line=c.dialogue(false);
        const auto colon=line.find(": ");
        if (colon<18 && line.find_first_of("!.?")>colon) menu.name=line.substr(0,colon);
        else if (step.action==Report) menu.name="Captain Rous";
        else if (service==None) menu.name=book[c.target()].giver;
        if (menu.name=="Hugh") menu.name="Father Hugh";
        if (menu.name=="Patron") menu.name="The drinkers";
        if (menu.name=="Sexton" || menu.name=="Robin") {
            menu.service=None;
            service=None;
            menu.speech=menu.name=="Sexton" ? "Keep your voice down. What is it?" : "Did Will send you?";
        }
        if (c.target()==Battle && step.action==Deliver) {
            menu.name="Harbour families";
            menu.speech="They're coming up the quay! Which way do we go?";
        } else if (c.target()==Farms && service==None) {
            menu.name="Northwood farmer";
            menu.speech="What's all the shouting down the lane?";
        } else if (c.target()==Militia && step.place.within(volunteers.x,volunteers.z)) {
            menu.name="Volunteers";
            menu.speech="We're ready. Where do you want us?";
        }
        if (c.target()==Watch && menu.name=="Kit")
            menu.speech="Over here… I can't stand. Did Joan send you?";
        if (menu.name=="Rous" || menu.name=="Captain Rous") {
            menu.name="Captain Rous";
            menu.service=service=None;
            menu.speech=c.target()==Battle ? "We're holding the gate. What of the church?" : "What news do you bring?";
            menu.local=c.target()==Battle ? "We've pulled back to the castle. The yard is our last line." :
                c.done(Battle) ? "We lost good people. The watch will help rebuild." :
                "Every pair of eyes helps. The harbour is too wide for the men we have.";
        }
        if (step.action==Choice) {
            if (c.target()==Stranger) {
                menu.name="The merchant";
                menu.speech="He checks the packet under his coat, then glances towards the door.";
                add(Reply::Quest,"Confront him about the letters.");
                add(Reply::Alternative,"Stay quiet and watch him.");
            } else if (c.target()==Pint) {
                menu.name="The drinkers";
                menu.speech="One pint left between us. Who gets it?";
                add(Reply::Quest,"Split it between you.");
                add(Reply::Alternative,"Give it to the porter.");
            } else {
                menu.speech="Joan has no coin to spare. How shall we settle her debt?";
                add(Reply::Quest,"Let her work it off with the cart.");
                add(Reply::Alternative,"Give her until harvest.");
            }
        } else {
            std::string topic=step.playerLine ? step.playerLine : step.task;
            if (c.target()==Iron) {
                menu.speech=c.progress[Iron]==0 ? "Someone has taken my iron. Will you help me find it?" :
                    "You're back. Did you find my iron?";
                topic=c.progress[Iron]==0 ? "I'll help. Can I borrow a sword?" : "Here's the iron from the camp.";
            }
            if (step.action==Report) {
                menu.speech="Once I sound the alarm, there'll be no more time to prepare. Are you ready?";
                topic="I'm ready. Start the battle.";
            }
            add(Reply::Quest,topic);
        }
    }
    if (!menu.local.empty()) add(Reply::Local,"How is the watch holding up?");
    if (repair) add(Reply::Repair,repair);
    switch (service) {
    case Chapel: add(Reply::Work,c.pennies ? "Ask for a blessing   1d" : "Ask for help"); break;
    case Supper:
        add(Reply::Work,c.fishOrder ? "I've brought Tom's fish." : "Supper and a bed   2d");
        add(Reply::Extra,"Play a round of dice   1d",Dice); break;
    case Trade: add(Reply::Work,"Buy a loaf of bread   1d"); break;
    case Harvest: add(Reply::Work,"Help with the harvest   [Leave]",Reaping); break;
    case Labour: add(Reply::Work,"Work a shift at the mill   [Leave]",Milling); break;
    case Stable:
        add(Reply::Work,"Groom the horse   [Leave]",Grooming);
        if (northwoodKnown) add(Reply::Extra,"Ride to Northwood   2d   [Leave]");
        else options.push_back({Reply::Extra,"Ride to Northwood   [Undiscovered]",false});
        break;
    case Guard: add(Reply::Work,"How is the watch holding up?"); break;
    case Smith:
        add(Reply::Work,"How are things at the forge?");
        if (c.done(Colours) && !c.lined) add(Reply::Extra,"Line my armour   6d");
        break;
    case Catch:
        add(Reply::Work,"Help land the catch   [Leave]",Fishing);
        if (!c.fishOrder) add(Reply::Extra,"Take a delivery for Agnes",FishRun);
        break;
    case Rumour: add(Reply::Work,"Any news from the harbour?"); break;
    default: break;
    }
    if (options.size()==1 && service!=None && workJob(service)==JobCount && c.target()!=Night) {
        menu.local=service==Trade ? "Bring me any valuables. Open your inventory here and choose what to sell." :
            "The market is north of the church. Ask Nell if you need bread for the road.";
        add(Reply::Local,service==Trade ? "Will you buy what I've found?" : "Where can I buy provisions?");
    }
    add(Reply::Leave,"Leave");
    return menu;
}
}
