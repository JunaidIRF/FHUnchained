# Arcade missions: who comes (2026-12-26, `tools/make_arcade_data.py`, `research/game_files/arcade_fighters.py`)

- A mission (`EncounterRecipeDescriptorData`) has up to 4 enemy slots (`EncounterBotRecipe`, size 0xE0). `ArcEncounter2` (`FUN_141a608cc`) goes through the quest's `bot_<slot>_bsdChoices` and `bot_<slot>_modifierSlot_<0-3>_choices` and makes
  **one fighter for each spawn tag of the slot** (+0xC0, count +0xC8), all with the same hero and modifiers. 88 of the missions have a slot with 2 (Quest 030 ch.4 Hard: one of enemy 1, two of enemy 2).
- The file has them in this order after the slot's crc32 (ee5668c7): the name (3 = none, 0 = 76 bytes), 1, the number of modifier slots and 17 bytes for each, 8 bytes, 6 lists of looks (a number, 8 bytes each), the spawn tags.
- A slot the quest says nothing about has the mission's own hero. The editors fill the slots the player has not chosen with enemy 1, his modifiers too.
- The bots' descriptors (`BSD_TDM_M_Knight_Champion_Rank3`) use the engine's class names: Champion = Warden, Kensei, Raider; Hybrid = Lawbringer, Nobushi, Valkyrie; Assassin and Tank as one expects.
