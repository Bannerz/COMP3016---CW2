// World X/Z in metres. Use the street side of entrances for outdoor conversations.
inline constexpr Point smith{-281,135}, camp{-484,90}, farm{-560,-212}, shield{-578.32f,-234}, lantern{-578,-248}, lane{-576.5f,-234},
    castle{223,550}, castleApproach{202,536}, yard{239,550}, stores{245,544}, church{-81,123}, nave{-81,116}, green{-78,73},
    mill{-663,-705}, wind{200,-1103}, fish{302,507}, inn{211,430}, market{-52,46},
    quay{263,134}, hoe{-195,731}, stable{-584,-263}, barn{-541,-261}, wood{-342,96},
    groom{-582,-262}, porter{267,129}, farmhand{-559,-211}, kitPost{235,545}, sexton{-85,123}, disturbedGrave{-92,92}, robin{258,131}, volunteers{-75,73},
    martin{-665,-693}, northwood{-419,-993}, families{262,138}, merchant{221,426}, patrons{208,425};
inline constexpr Point watchTrail[]={stable,{-581,-257},lantern,{-576.7f,-241},{-576.9f,-237},{-577.6f,-234}};
inline const std::array<Quest, Count> book{{
    {1,"Blood and Iron","Will, harbour smith","A stolen load of iron and a sword on loan.",{
        {smith,"Speak to Will at the Harbour Smithy","Will: Take my sword. Follow the red marks west and get my iron back."},
        {camp,"Defeat four bandits and search their chest","Stolen iron and a foreign coin, still bright from the mint.",Take},
        {smith,"Return the stolen iron to Will","Will: Keep the blade and that coin. Who pays thieves in fresh silver?",Deliver}}},
    {1,"The Fallen Watchman","Joan, Brookfield","A watchman is overdue on the farm patrol.",{
        spoken("Has the patrol come past the barn?",{barn,"Ask at Brookfield barn about the patrol","Joan: Kit never misses supper. Try the lane by the stable."}),
        {stable,"Examine the torn strap by the stable","A broken watch buckle. Bloody boot prints lead towards a lantern.",Inspect},
        {lantern,"Follow the tracks to the dropped lantern","Kit's initials on the brass. The blood trail bends round the side of the house.",Inspect},
        spoken("Kit! What happened to you?",{shield,"Follow the blood trail to Kit","Kit: My leg's gone. Look out! Two men coming up the lane!"}),
        {lane,"Drive off Kit's pursuers","The lane is clear. Recover Kit's shield.",Fight,2},
        {shield,"Recover the watchman's shield","Kit: Take my shield. Fetch Joan and her cart, would you?",Shield},
        spoken("Kit's hurt. Can you send a cart?",{barn,"Send Joan's cart for Kit","Joan: I'll see him home. The captain shall hear who found him.",Deliver})},3},
    {1,"Earn Your Colours","Captain Rous","Prove yourself to the auxiliary watch.",{
        spoken("Kit sent me. I want to join the watch.",{castle,"Report to Captain Rous at the castle","Rous: Kit vouches for you. Let's see how you fare in the yard."}),
        {yard,"Finish a practice bout inside the castle","Rous: Enough! Check the armour stores by the keep before your round.",Duel,1},
        {stores,"Inspect the armour stores beside the keep","The armour is sound. One watch roll is missing.",Inspect},
        {{201,514},"Patrol the road towards Sutton","A clear road. Return to the captain.",Reach},
        spoken("Patrol's done, Captain. What's next?",{castle,"Report for your watch colours","Rous: Here's your armour. First duty, a theft at St Andrew's.",Armour})},4},
    {2,"The Bells of St Andrew's","Father Hugh","Somebody broke into the parish chest.",{
        spoken("Father, what's gone missing?",{church,"Meet Father Hugh outside St Andrew's","Hugh: No plate gone, yet the lock is split. Look inside."}),
        {nave,"Inspect the parish chest inside the church","Silver untouched. Empty ribbons where the town letters lay.",Inspect},
        {{-81,110},"Inspect the wax on the church floor","A seal from the watch roll. A boot has ground salt into it.",Inspect},
        spoken("Did you see who broke in?",{sexton,"Ask the sexton about the intruder","Sexton: He asked when the bells are rung. Ask old Alice."}),
        spoken("Alice, what do you remember?",{green,"Hear Alice on the green north of the church","Alice: I was eight in 1403. The sails came first. Then the fire."}),
        spoken("The parish letters are missing.",{castle,"Report the missing letters to Rous","Rous: They know our watches. Now the baker says there's no flour."})}},
    {2,"The Silent Mill","Nell, baker","No flour has come from Westbrook for three days.",{
        spoken("When did the last flour arrive?",{market,"Ask Nell at the Market Cup about flour","Nell: Three cold ovens and no word. Find Martin at Westbrook."}),
        {mill,"Examine the stalled watermill","A flour sack torn open. Drag marks lead along the bank.",Inspect},
        {{-669,-697},"Follow the flour trail along the bank","A cut rope and Martin's shoe. Voices carry across the field.",Inspect},
        {{-667,-687},"Free the miller from his captors","The captors scatter. Martin is bound behind the sacks.",Fight,3},
        spoken("Hold still. I'll cut you loose.",{martin,"Untie Martin","Martin: They wanted bread for men coming by sea. Clear the race!"}),
        {{-667,-701},"Clear the obstruction at the mill race","A spar comes loose and the water runs clear.",Inspect},
        spoken("The sluice is open. Try the wheel.",{martin,"Tell Martin to restart the mill","Martin: Hear her turn! Take this for your trouble. Tell Nell.",Deliver})},8},
    {2,"A Stranger at the Inn","Agnes, Sutton Anchor","A visitor is buying more than ale.",{
        spoken("What can you tell me about your guest?",{inn,"Speak to Agnes at the Sutton Anchor","Agnes: Pays in foreign silver. Buys a round for every watchman."}),
        spoken("Have you seen a stranger here?",{patrons,"Ask the drinkers about the stranger","Patron: Blue coat. Asked who kept the castle keys."}),
        {{216,432},"Identify the merchant by his silver","The same die as Will's coin. He carries a packet of letters.",Inspect},
        {merchant,"Decide how to approach the merchant","He drops a packet and bolts as you name the missing letters.",Choice,0,
            "He slips a letter beneath a stone by the landing. He never sees you."},
        {{225,422},"Recover the merchant's correspondence","A Breton company is due on the tide. Plymouth is named.",Take},
        spoken("These are the merchant's letters.",{castle,"Deliver the letters to Rous","Rous: With the war in France going badly, who can we spare? Count their sails.",Deliver})},5},
    {3,"Sails on the Horizon","Captain Rous","Find proof of a landing before the tide turns.",{
        spoken("Have you seen anything offshore?",{fish,"Question the Sutton fishermen","Tom: Three strange hulls. Ask the men unloading on the quay."}),
        spoken("What came off the last ship?",{porter,"Question the quay workers","Porter: No cargo marked for us. Watch from the headland."}),
        {hoe,"Look out to sea from the Hoe","Three sails stand off the coast. A boat pulls away below.",Reach},
        {{-177,724},"Scan the shore from the eastern rise","Fresh footprints run inland from a sheltered landing.",Inspect},
        {{-160,715},"Search the abandoned landing","A wet pay roll bears the merchant's seal. The scouts are ashore.",Take},
        spoken("I found this roll at the landing.",{castle,"Bring the landing evidence to the castle","Rous: Call the watch. Get the church and castle ready. Check J.",Deliver})},6},
    {3,"A Town Worth Saving","Captain Rous","Prepare the refuge and castle. Choose extra work in J.",{
        spoken("How much time have we got?",{castle,"Confirm preparations with Rous","Rous: One evening left. See your friends. Report here when ready."})}},
    {3,"The Last Quiet Night","Captain Rous","Visit friends or finish preparations before reporting.",{
        {castle,"Report for duty at castle to start battle","Rous: The bells! To the quay! Get the boatmen clear!",Report}}},
    {4,"For Hearth and Harbour","Town watch","Hold the quay, streets, sanctuary and castle.",{
        {quay,"Join the watch and repel the landing","Kit: The landing is clear. There are families behind the carts!",Defend,3},
        spoken("Follow me. Keep low behind the carts.",{families,"Guide civilians off the quay","The last family runs for the church. Smoke rises in the lanes.",Deliver}),
        {{208,154},"Relieve the watch in the burning streets","Kit: I'll hold the lane. Get those shutters up!",Defend,3},
        {{194,152},"Release the trapped household","Hands pull the children free. The bells are still ringing.",Inspect},
        {green,"Hold the church approach","Hugh: More coming round the churchyard!",Defend,2},
        {{-94,76},"Repel the second wave at St Andrew's","Hugh: The children are safe. The castle calls for you!",Defend,3},
        spoken("Captain, the church is safe.",{castle,"Rally the castle defenders","Rous: Stand with me. Their captain is coming up the road."}),
        {castleApproach,"Break the last assault on the castle","Rous: Their captain stands alone. Finish this!",Defend,4},
        {{205,531},"Defeat the raider captain","The captain falls. The raiders pull out to sea. The bells stop.",Fight,1}}},
    {5,"From the Ashes","The people of Plymouth","At first light, count the living and begin the repairs.",{
        spoken("Did anyone get away on the boats?",{inn,"Look for survivors at the Sutton Anchor","Agnes: We've turned the taproom into a ward. Go and see Hugh."}),
        spoken("How are the families faring, Father?",{church,"Speak to Hugh at the refuge","Hugh: The children slept under the altar. Every one accounted for."}),
        spoken("Do you have timber for the stalls?",{market,"Collect boards for the damaged stalls","Nell: Put these across the gap. We'll have bread by noon.",Take}),
        {{-59,51},"Help the traders rebuild","The first stall is standing again. Kit calls you to the castle.",Deliver,0,nullptr,"Rebuilding the market stall..."},
        spoken("You sent for me, Captain?",{castle,"Attend the watch ceremony","Rous: In the name of Plymouth, I give you the freedom of our town."}),
        {hoe,"Watch the harbour from the Hoe","A fishing boat puts out. Then another. Plymouth has a morning again.",Reach}},12},
    {3,"Iron for the watch","Will","Optional. Better kit for the watch.",{
        spoken("I'm here for the watch's iron.",{market,"Collect the iron order from Nell","Nell: Paid for by the bakers. Tell Will to make it count.",Take}),
        spoken("Here's the iron Nell ordered.",{smith,"Deliver the iron to Will","Will: Every watchman shall have sound kit by dawn.",Deliver})}},
    {3,"A place of safety","Father Hugh","Required. Make room for families in the nave.",{
        spoken("Can we shelter families in the nave?",{church,"Speak to Hugh about shelter","Hugh: Move the benches back. Leave the aisle clear."}),
        {nave,"Prepare the nave for the evacuees","The aisle is clear and the bedding laid out.",Inspect,0,nullptr,"Preparing the refuge..."}}},
    {3,"Bread for tomorrow","Martin","Optional. Lay in extra provisions.",{
        spoken("How much flour can you spare?",{martin,"Collect flour at Westbrook","Martin: Two sacks. A loaf apiece if Nell cuts thin.",Take}),
        spoken("I've brought flour from Westbrook.",{market,"Take the flour to Nell","Nell: Eat when you can. Press H for provisions.",Deliver})}},
    {3,"Call the watch","Captain Rous","Required. Assemble the reserve at the castle.",{
        spoken("Who's on the muster roll?",{castle,"Collect the muster roll","Rous: Take these names to the yard. Call every last one.",Take}),
        spoken("Kit, call the reserve together.",{kitPost,"Muster the castle reserve","Kit: Present, sir. Leg's as good as it'll ever be.",Deliver})}},
    {3,"The last ferry","Tom","Optional. Evacuate the harbour families.",{
        spoken("Can your boats take the families?",{fish,"Arrange boats with Tom","Tom: Get the families down to the quay. Leave the baskets."}),
        spoken("Get everyone aboard. Cast off!",{porter,"Embark the harbour families","The ferries slip away, low in the water.",Deliver})}},
    {3,"Warn the farms","Joan","Optional. Bring the outlying households inside.",{
        spoken("Joan, get everyone off the farm.",{barn,"Warn Brookfield Farm","Joan: We'll take the cart. Tell Northwood too."}),
        spoken("Take a lantern and head for town.",{northwood,"Warn Northwood Farm","A lantern swings away down the road towards town."})}},
    {3,"Market volunteers","Nell","Optional. Recruit a militia for the streets.",{
        spoken("Will anyone here join the watch?",{market,"Ask Nell for volunteers","Nell: You'll have bakers and porters both. Meet us on the green."}),
        spoken("Fall in beside Kit. Stay together.",{volunteers,"Organise the volunteer watch","The traders take their places beside Kit."})}},
    {0,"The Shepherd's Burden","Joan","Gather the stray ewes before dusk.",{
        spoken("Joan, how many sheep are missing?",{barn,"Speak to Joan at the barn","Joan: Three of them slipped the hurdle. Look for wool."}),
        {{-561,-210},"Trace the wool in the hedge","The wool catches on a thorn above fresh hoof prints.",Inspect},
        {{-574,-232},"Gather the ewes with a bucket of oats","Three noses in the bucket. Lead them back to the barn.",Take,0,nullptr,"Gathering the flock..."},
        spoken("The flock's back inside the hurdle.",{barn,"Return the flock to Joan","Joan: Count them twice and feed them once. Take some cheese.",Deliver})},3},
    {0,"A Grave Injustice","Sexton","A disturbed grave has set tongues wagging.",{
        spoken("What's happened in the churchyard?",{sexton,"Hear the sexton's complaint","Sexton: Fresh earth in the churchyard, by the north wall. Who steals from the dead?"}),
        {disturbedGrave,"Examine the grave with flowers north of St Andrew's","A child's shoe print. A posy lies beside a little hole.",Inspect},
        spoken("Alice, did you see a child here?",{green,"Ask Alice about the child","Alice: The lass buried a doll so her brother wouldn't sleep alone."}),
        spoken("It was a child's doll, not a theft.",{sexton,"Explain the posy to the sexton","Sexton: I'll plant rosemary there. No more talk of thieves."})},2},
    {0,"The Miller's Measure","Martin","Settle a quarrel over short measures of flour.",{
        spoken("What are they saying about your flour?",{martin,"Hear Martin's complaint","Martin: Nell says I keep a share. Weigh her empty sack."}),
        {{-54,46},"Weigh Nell's patched sack","The wet patches account for the difference.",Inspect,0,nullptr,"Weighing the grain sack..."},
        spoken("Can we agree on a dry measure?",{martin,"Agree a dry measure with Martin","Martin: A wooden measure, then. Take some meal for the road."})},3,Stranger},
    {0,"A Fisherman's Fortune","Tom","Recover a lost oilskin bundle.",{
        spoken("Tom, what went overboard?",{fish,"Ask Tom what went overboard","Tom: My wedding shirt! Tide runs towards the quay."}),
        {{264,136},"Search the tide line by the quay","An oilskin parcel with a shirt folded inside.",Take,0,nullptr,"Searching the tide line..."},
        spoken("Is this the bundle you lost?",{fish,"Return the bundle to Tom","Tom: Dry as a bone. Now I only have to learn to dance.",Deliver})},5},
    {0,"The Last Pint","Agnes","Settle a quarrel over the last of the ale.",{
        spoken("What's all the shouting about?",{inn,"Ask Agnes about the row","Agnes: One pint, two claims. Let neither leave thirsty."}),
        {patrons,"Settle the dispute over the last pint","Two half cups. Two grudging smiles.",Choice,0,"The porter drinks. His friend demands the first of the next cask."},
        spoken("We've settled who gets the ale.",{inn,"Tell Agnes the terms","Agnes: Peace in my house is worth a penny or two."})},2},
    {0,"The Missing Apprentice","Will","Find out why a young man left his trade.",{
        spoken("Where's your apprentice, Will?",{smith,"Ask Will about his apprentice","Will: He left his apron. Always talking about the sea."}),
        spoken("Robin, why did you leave the forge?",{robin,"Find the apprentice on the quay","Robin: I've signed on. Tell Will I meant to say goodbye."}),
        spoken("Robin asked me to say goodbye.",{smith,"Take Robin's farewell to Will","Will: His father sailed too. I'll keep the apron."})},4},
    {0,"An Unpaid Debt","Nell","Find a settlement that keeps the farm afloat.",{
        spoken("What does Joan owe you?",{market,"Ask Nell about the unpaid bill","Nell: A season's flour on credit. I have mouths to feed too."}),
        spoken("Joan, can you settle Nell's bill?",{barn,"Hear Joan's side","Joan: No coin until harvest. I can cart for her instead."}),
        {market,"Settle Joan's debt with Nell","Nell: A cart on market days will square us.",Choice,0,"Nell: Until harvest, then. I trust your word."}},3},
    {0,"The Wind Will Turn","Ridge miller","Help mend the sails of the northern mill.",{
        spoken("What's wrong with the sail?",{wind,"Inspect the damaged sail","Miller: Canvas split in the gale. Ask Tom for a patch."}),
        spoken("Can you spare some sailcloth?",{fish,"Collect spare sailcloth","Tom: Old but sound. Mind the stitching.",Take}),
        {{201,-1102},"Fit the sailcloth at the windmill","The cloth fills. The miller waves you towards the meal bin.",Deliver,0,nullptr,"Mending the windmill sails..."}},7},
    {0,"A Promise Unkept","Father Hugh","Carry a sailor's last keepsake home.",{
        spoken("Is there something I can take to Agnes?",{church,"Collect a sailor's carved comb","Hugh: His widow keeps the Anchor. He carved it on his last voyage.",Take}),
        spoken("He carved this for you, Agnes.",{inn,"Return the comb to Agnes","Agnes: He always promised me ivory. I like the wood better.",Deliver})},2},
    {0,"The King's Silver","A torn map","Follow a trail of marks through the wood.",{
        {wood,"Examine the torn map west of the smithy","A cross by the old camp. The rest has been torn away.",Inspect},
        {{-483,91},"Find the second half by the chest","Two strokes west, one north. A stone marked with a crown.",Inspect},
        {{-504,80},"Dig beneath the marked stone","A purse of clipped pennies. No king will miss them.",Take,0,nullptr,"Digging beneath the stone..."}},18},
    {0,"The Runaway Horse","Stable hand","Bring a bolting mare back to Brookfield.",{
        spoken("Where did you last see the mare?",{groom,"Speak to the stable hand","Groom: She'll follow a handful of oats. Try the farm lane."}),
        {{-561,-210},"Coax the mare with oats","She noses your sleeve and lets you take the halter.",Take,0,nullptr,"Coaxing the mare with oats..."},
        spoken("She's back. Here's the halter.",{groom,"Return the mare","Groom: There's a steady hand. Here, for the trouble.",Deliver})},6},
    {0,"A Matter of Honour","Kit","Win three practice bouts in the castle yard.",{
        {yard,"Challenge the recruit in the castle yard","Kit: Good feet. See how you fare with the next.",Duel,1},
        {yard,"Challenge the watch veteran in the castle yard","Kit: A fair touch. One more to go.",Duel,1},
        {yard,"Challenge the watch champion in the castle yard","Kit: I yield! The purse is yours.",Duel,1}},10,Bells},
}};
