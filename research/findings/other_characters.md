# Other characters: Apollyon, soldiers, officers, the Breach commander and guardian (2026-12-16)

Built since: story armour, whole-body looks (src/features/mixlooks.c) and fh_npcmoves (src/features/oldmoves.c).

- **Movesets** (ActorDecisionRootSet, the same kind heroes have; fh_oldmoves swaps such a set): Captain_Greatsword_Rootset 786a0974 (+ _Campaign b5f5ab8c),
  Guardian_Greatsword_Rootset 16b4384b1, King_Greatsword_Rootset 149e6876e, Sergeant_Generic 87b3e103, Pikeman_Generic 1468fdcc6, Minion_FPP 4297bdac
  (+ _Campaign), Minion_Archer 430d07d6, JuniorBot_Greatsword ede4d01b, wolf, elephant, horses, GMES11 Thor hammer 1f0db8176, GMES15 crystal weapon 21f5362b8.
- **Boss fights are graph overrides on the hero's set**: ActorGraphOverrideContext Boss_Fight_1_Vikingator, _2_Iori, _3_Apollyon (6c2c2650 on Warden's live set).
- **Actor descriptors** of NPCs: Captain_*, Sergeant_*, Footman_*, Pikeman_*, Archer_* (GameplayActorDescriptor, gamedatapc).
- **Preset loadouts**: the game's dev option "Use Preset Loadouts": UnitLoadoutCustomizationManager +0x78 (28 loaded), index = config (DAT_1442bb878) +0x79B0, read in
  FUN_141720f38 when a player's fighter is made (-1 = off). 22 Event14_Boss_4_Apollyon: its three armour parts (9126183250 / 276 / 302) are NOT in this build;
  23 Gudmundr, 24 / 25 Iori, 18-21 Spider Lady minibosses, 27 DbD Trapper are complete.
- **Apollyon's real story model is there**: entities medf_hero_knight_apollyon_defaultset_helm 6b9703d7 / _arms d8 / _chest d9, template 7ab747c6.
- **Hidden armour sets** (AvailabilityRule 1, not in Mixed looks): 266, about 60 of them story characters and minibosses (Ragnar, Gudmundr, Stigandr, Siv,
  Runa, Helvar, Daubeny, Holden Cross, Mercy, Stone, Ayu, Iori, Tokuhime, Nobunaga, Hideyoshi ...).

Story sets: many are not complete, the rest of the figure is the blank mannequin. Complete: Holden Cross, Iori, Daimyo, Gudmundr, Runa, Daubeny, Apprentice (Raider), Spider Lady minibosses, Cesare, Princes, Ezio, Trapper. Only a head: Ragnar, Stigandr, Mercy, Nobunaga, Tokuhime, Mitsuko, Tsuyoshi. Only arms: Siv, Helvar, Kiyoshi. Head and arms: Stone, Mamuro, Hideyoshi.

fh_npcmoves (2026-12-18): the Guardian in play: lights and heavies come out with the Guardian's animations; Captain and King loaded too, no crash (about 10500 decisions). The Guardian's area attack (Special_AOE_Zone_Strike, graph 13ebcb4fa, node 13ebcb4fb) did NOT come out with light + heavy. Ways in (movescan_v2): from Combat_Strafe (149e68d6b, link to "Link To Special_AOE" 13ebcb661, no condition on the link itself) and after Attack_TopSpecial_Strike (13ebcb405). The TopSpecial entry (DecisionRootBranching in its node) has a composite condition: input state + action state + selection criteria + an ActorCapabilityCondition (object 17db63201?), and the node gives a status effect with an ActorCapabilityModifier. So these specials are most likely gated by a capability the Breach guardian gets from its mode / AI, not by a button. Not solved; parked. Possible ways: give the player that capability (status effect via the mod API), or a link from a zone attack to node 13ebcb4fb with movelink.c.

## Loading a character into any match (2026-12-23, `src/features/dataload.c`, `botspawn.c`)
- Many links between objects don't keep the other object in memory, so `dl_load_all` walks what the character links to and holds it, but **only objects that were not loaded
  yet when he was asked for** (`dl_snap`, from the handle manager's blocks). Without that rule the walk went through emotes, game modes and the map: 5898 objects for a guardian who needs
  about 20 to 45, among them two GrassFields. After the match those stayed while their textures went, and the grass renderer crashed on the way to the menu (c4b956).
- When the match's world is gone (flow message EngineStopped) all of it is let go, one object after the other, the character first: some delete the objects they link to themselves,
  and all at once those were deleted twice (2fb416).
- An object whose count is 0 when it is found belongs to another one (a graph its nodes, an entity its parts), which deletes it. It must not be held: counted up and down again it is freed before
  its owner, who then calls it (a rare crash after a match, called from d094f0 d0b49b 76bc9e, 2026-12-24; 236 of 594 held objects were such). They are only walked. Checked with all 51 characters
  of the arcade in one match: none of 77 such objects went away while it was needed.
- The game stands still while the loader's callback runs, so the walk has to be short. Of 1139 ms for one officer 724 were page checks and the rest reading tables of numbers. Handles are
  recognized by their block's address, addresses only count in the 4 GB pieces where the game has objects, and arrays need a link in their first 32 values: 73 ms.
- Making a bot costs 100 to 250 ms in one frame (his hero's descriptor with all his gear is loaded, `WaitForJob`). The game does that behind a loading screen: a mod does it best
  while a menu is open. Bringing a fallen one back costs nothing. A handle is
  { object, count at +8, flags at +0xC (bit 28 loaded, bit 26 gone, the low 24 bits a count), id at +0x10 }.
- The test for "is this a handle" must be strict: the loaded bit, an id under 2^40, and the object has that id at +0x18. With a weaker one an array of plain pointers passed
  as a handle now and then, the count went into the high half of a pointer, and the game crashed a second later (1205141). After the fix all 51 characters of
  `bot_table.h` were loaded in one match, one after the other, without a crash.
- While something is loading, a soldier that is always in memory (the archer) can't be found for a moment: ask again instead of giving up.
- Soldiers are "local agents" of the session: every PC makes its own, only while the session's +0x154F is 1. The game starts one at the next full second after he is ready
  (`FUN_140ba9550`, `FUN_140b85bd4`, `FUN_140c18958`). On LAN the host gives each a number and a start time 12 s ahead, and every PC uses exactly that time.
