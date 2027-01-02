/* looks_weapons.h (mixlooks.c): the weapons of soldiers, captains and sergeants: accessories (GameplayActorAccessoryDescriptor) of the item packs in g_ml_soldier_packs and g_ml_npc_packs
 * with their model at +0x68. right, left: what is held in which hand, 0 = nothing. The name of an accessory ends with its hand (.._RHand_Shortsword, .._SHand_Shield). Archers have none there. */
static const struct { uint64_t right, left; const char *name; } g_ml_soldier_weapons[] = {
    { 0x583ADBAF, 0x583ADBB0, "Footman, knight: sword and shield" }, { 0x5861C020, 0x5861C021, "Footman: sword and shield" },
    { 0x5861C01B, 0x5861C01C, "Footman, samurai: wakizashi and shield" }, { 0x5861C01E, 0x5861C01F, "Footman, viking: sword and shield" },
    { 0xD37E40A4, 0xD37E40A3, "Footman, samurai: Warmonger event" }, { 0xD37E40A6, 0xD37E40A5, "Footman, viking: Warmonger event" },
    { 0xD2384197, 0xD2384198, "Footman, knight: two maces" }, { 0xD238419A, 0xD238419B, "Footman, samurai: two maces" }, { 0xD238419D, 0xD238419E, "Footman, viking: two maces" },
    { 0xD39586D5, 0xD39586D2, "Footman, knight: season 31 sword and shield" }, { 0xD39586D6, 0xD39586D3, "Footman, samurai: season 31 sword and shield" }, { 0xD39586D7, 0xD39586D4, "Footman, viking: season 31 sword and shield" },
    { 0xD3958167, 0xD3958168, "Footman, knight: April Fools 2021" }, { 0xD395816A, 0xD395816B, "Footman, samurai: April Fools 2021" }, { 0xD395816D, 0xD395816E, "Footman, viking: April Fools 2021" },
    { 0xD2384390, 0, "Footman, knight: April Fools" }, { 0xD238439A, 0, "Footman, samurai: April Fools" }, { 0xD238439C, 0, "Footman, viking: April Fools" },
    { 0xD3958003, 0xD3958004, "Footman: Halloween tree, sword and shield" }, { 0xD39580F3, 0, "Footman: Halloween tree branch" }, { 0xD39580D4, 0, "Footman: Frankenstein's arm" },
    { 0xD39580D3, 0, "Footman: pumpkin scythe" }, { 0xD39580D9, 0, "Footman: pumpkin scythe (second version)" }, { 0xD3958218, 0, "Footman: the Nurse's bonesaw" },
    { 0xD39580E6, 0, "Footman, knight: pickaxe" }, { 0xD39580E7, 0, "Footman, samurai: pickaxe" }, { 0xD39580E8, 0, "Footman, viking: pickaxe" },
    { 0xD37E40E1, 0, "Footman, knight: Christmas broom" }, { 0xD37E40E2, 0, "Footman, samurai: candy cane" }, { 0xD37E40E3, 0, "Footman, viking: candy cane" },
    { 0xD2384071, 0xD2384072, "Pikeman: spear and shield" }, { 0x149ED386C, 0x149ED386D, "Pikeman, knight: spear and shield" }, { 0x149ED3871, 0x149ED386E, "Pikeman, samurai: spear and shield" },
    { 0x149ED386F, 0x149ED3870, "Pikeman, viking: spear and shield" }, { 0xD37E40A7, 0xD37E40A8, "Pikeman, samurai: Warmonger event" }, { 0xD37E40A9, 0xD37E40AA, "Pikeman, viking: Warmonger event" },
    { 0xD37E40E4, 0, "Pikeman, knight: Christmas broom" }, { 0xD37E40E5, 0, "Pikeman, samurai: Christmas broom" }, { 0xD37E40E6, 0, "Pikeman, viking: Christmas broom" },
    { 0xD395818B, 0xD395818C, "Pikeman, knight: April Fools 2021" }, { 0xD395818A, 0xD3958189, "Pikeman, samurai: April Fools 2021" }, { 0xD3958187, 0xD3958188, "Pikeman, viking: April Fools 2021" },
    { 0, 0xD39582BA, "Pikeman, knight: kappa shield" }, { 0, 0xD39582B1, "Pikeman, samurai: kappa shield" }, { 0, 0xD39582B5, "Pikeman, viking: kappa shield" },
    { 0xD3958215, 0, "Pikeman: the Hag's spear" },
    { 0x588FC4DF, 0, "Captain, knight: longsword" }, { 0x588FC4E2, 0, "Captain, samurai: katana" }, { 0x588FC4E5, 0, "Captain, viking: sword" },
    { 0x8960EEAD, 0x8960EEB1, "Sergeant: sword and shield" }, { 0x588FC4EA, 0x588FC4EB, "Sergeant, knight: sword and shield" }, { 0x588FC4ED, 0x588FC4EE, "Sergeant, samurai: sword and buckler" },
    { 0x588FC4F0, 0x588FC4F1, "Sergeant, viking: sword and buckler" },
};
