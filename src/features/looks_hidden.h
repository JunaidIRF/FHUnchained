/* made by research/generators/looks_hidden.py table: armour and weapon sets the game has but never offers (story characters, event bosses), and what
 * we call them. carrier: 0-2 = the set is one model in that piece, the others are empty; 3 = separate pieces */
static const struct { uint64_t set; uint8_t carrier; const char *name; } g_ml_hidden[] = {
    { 3526902603ULL, 0, "Cesare, Assassin's Creed (whole hero skin)" },   /* ChineseDLC4General NPEventS08_00000_ACCesare */
    { 3526902927ULL, 1, "The Prince, Prince of Persia (whole hero skin)" },   /* ChineseDLC4General NPEventS14_00001_POPPrince */
    { 3526902928ULL, 1, "The Dark Prince, Prince of Persia (whole hero skin)" },   /* ChineseDLC4General NPEventS14_00000_POPDarkPrince */
    { 3549791005ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* ChineseDLC4General AprilFools22_Leather_Sheep */
    { 3549791004ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* ChineseDLC4General AprilFools22_Leather_Wolf */
    { 3549791010ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* ChineseDLC4Shaolin AprilFools22_FullPlate_Sheep */
    { 3549791011ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* ChineseDLC4Shaolin AprilFools22_FullPlate_Wolf */
    { 3549791015ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* ChineseDLC5Bodyguard AprilFools22_FullPlate_Sheep */
    { 3549791014ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* ChineseDLC5Bodyguard AprilFools22_FullPlate_Wolf */
    { 3549791017ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* ChineseDLC5OldMaster AprilFools22_Leather_Sheep */
    { 3549791016ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* ChineseDLC5OldMaster AprilFools22_Leather_Wolf */
    { 2526760687ULL, 3, "Developer template" },   /* KnightDLC1Centurion NPTemplate_00000 */
    { 3526902602ULL, 0, "Ezio, Assassin's Creed (whole hero skin)" },   /* KnightDLC1Centurion NPEventS08_00001_ACEzio */
    { 3548266833ULL, 1, "The Trapper, Dead by Daylight (whole hero skin)" },   /* KnightDLC1Centurion SetDbDTrapper_00000 */
    { 3549790759ULL, 3, "The Trapper, Dead by Daylight" },   /* KnightDLC1Centurion SetDbDTrapper */
    { 3549791033ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightDLC1Centurion AprilFools22_Leather_Sheep */
    { 3549791032ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightDLC1Centurion AprilFools22_Leather_Wolf */
    { 3549791039ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* KnightDLC2Gladiator AprilFools22_FullPlate_Sheep */
    { 3549791038ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* KnightDLC2Gladiator AprilFools22_FullPlate_Wolf */
    { 1805070859ULL, 3, "Holden Cross (story)" },   /* KnightHybrid NPholdencrossBody_00000 */
    { 1839087072ULL, 3, "Holden Cross, head 2 (story)" },   /* KnightHybrid NPuniquemd01m_00000_HoldenCross */
    { 1762094760ULL, 3, "Holden Cross, head 1 (story)" },   /* KnightHybrid NPuniquehd01m_00000_HoldenCross */
    { 3549791053ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightHybrid AprilFools22_Leather_Sheep */
    { 3549791052ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightHybrid AprilFools22_Leather_Wolf */
    { 2605844115ULL, 3, "Stone (story)" },   /* KnightTank NPStone_00000 */
    { 3549791057ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightTank AprilFools22_Leather_Sheep */
    { 3549791056ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightTank AprilFools22_Leather_Wolf */
    { 1805059909ULL, 3, "Iori, armored (story)" },   /* SamuraiAssassin NPioriArmor_00000 */
    { 1805059928ULL, 3, "Iori, without armor (story)" },   /* SamuraiAssassin NPioriNaked_00000 */
    { 1842646132ULL, 3, "Unfinished Orochi set" },   /* SamuraiAssassin NPSet01aaTEMP_00000 */
    { 2683652709ULL, 3, "Tsuyoshi (story)" },   /* SamuraiAssassin NPTsuyoshihero_00000 */
    { 3526903084ULL, 3, "Fake Iori, armored (story)" },   /* SamuraiAssassin NPiorifakerarmor_00000 */
    { 3526903085ULL, 3, "Fake Iori, without armor (story)" },   /* SamuraiAssassin NPiorifakernaked_00000 */
    { 11103861872ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* SamuraiAssassin AprilFools22_FullPlate_Sheep */
    { 11103861920ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* SamuraiAssassin AprilFools22_FullPlate_Wolf */
    { 3552100630ULL, 3, "Spider Lady's Orochi (story)" },   /* SamuraiAssassin Set01ao_Miniboss_00000 */
    { 2802411558ULL, 3, "Red Steel man (story)" },   /* SamuraiDLC1Ninja NPredsteelman_00000 */
    { 2530894044ULL, 3, "Developer template" },   /* SamuraiDLC1Ninja NPTemplate_00000 */
    { 11103862256ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* SamuraiDLC1Ninja AprilFools22_FullPlate_Sheep */
    { 11103862304ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* SamuraiDLC1Ninja AprilFools22_FullPlate_Wolf */
    { 11103862448ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* SamuraiDLC3Ronin AprilFools22_FullPlate_Sheep */
    { 11103862496ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* SamuraiDLC3Ronin AprilFools22_FullPlate_Wolf */
    { 2593708638ULL, 3, "Mitsuko (story)" },   /* SamuraiHybrid NPMitsuko_00000 */
    { 11103863332ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* SamuraiHybrid AprilFools22_FullPlate_Sheep */
    { 11103863380ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* SamuraiHybrid AprilFools22_FullPlate_Wolf */
    { 3554181238ULL, 3, "Spider Lady's Nobushi (story)" },   /* SamuraiHybrid Set03aof_MiniBoss_00000 */
    { 2637592142ULL, 3, "Kiyoshi (story)" },   /* SamuraiTank NPKiyoshi_00000 */
    { 2703196679ULL, 3, "Mamuro (story)" },   /* SamuraiTank NPMamuro_00000 */
    { 2713941638ULL, 3, "Hideyoshi (story)" },   /* SamuraiTank NPHideyoshi_00000 */
    { 1475143615ULL, 3, "Daimyo (story)" },   /* SamuraiTank NPDaimyoMiniboss_00000 */
    { 11103863620ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* SamuraiTank AprilFools22_Leather_Sheep */
    { 11103863668ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* SamuraiTank AprilFools22_Leather_Wolf */
    { 1657087312ULL, 3, "Story warrior 1" },   /* VikingAssassin NPuniquemd01a_00000 */
    { 2049609426ULL, 3, "Story warrior 2, male" },   /* VikingAssassin NPuniquehd01m_00000 */
    { 1932781623ULL, 3, "Story warrior 3, female" },   /* VikingAssassin NPuniquehd01f_00000 */
    { 2410069530ULL, 3, "Story warrior 4, male" },   /* VikingAssassin NPuniquehd02m_00000 */
    { 2444767588ULL, 3, "Story warrior 5, female" },   /* VikingAssassin NPuniquehd02f_00000 */
    { 2529942995ULL, 3, "Story warrior 6, male" },   /* VikingAssassin NPuniquehd03m_00000 */
    { 2575134903ULL, 3, "Story warrior 7, female" },   /* VikingAssassin NPuniquehd03f_00000 */
    { 2575134948ULL, 3, "Story warrior 8, female" },   /* VikingAssassin NPuniquehd04f_00000 */
    { 2575134957ULL, 3, "Story warrior 9, female" },   /* VikingAssassin NPuniquehd05f_00000 */
    { 2593706046ULL, 3, "Helvar (story)" },   /* VikingAssassin NPHelvar_00000 */
    { 2637578764ULL, 3, "Siv (story)" },   /* VikingAssassin NPSiv_00000 */
    { 2653794654ULL, 3, "Story warrior 10, male" },   /* VikingAssassin NPuniquehd04m_00000 */
    { 11103863716ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* VikingAssassin AprilFools22_FullPlate_Sheep */
    { 11103863764ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* VikingAssassin AprilFools22_FullPlate_Wolf */
    { 3549791919ULL, 3, "Boss, Destiny 2 (story)" },   /* VikingAssassin Destiny2Boss_00000 */
    { 3549791996ULL, 3, "Boss, Destiny 2" },   /* VikingAssassin Destiny2Boss_00001 */
    { 11103864244ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* VikingDLC2Highlander AprilFools22_Leather_Sheep */
    { 11103864292ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* VikingDLC2Highlander AprilFools22_Leather_Wolf */
    { 11103864484ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* VikingDLC3Huntress AprilFools22_FullPlate_Sheep */
    { 11103864436ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* VikingDLC3Huntress AprilFools22_FullPlate_Wolf */
    { 3549791041ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightH023Darkwarden AprilFools22_Leather_Sheep */
    { 3549791040ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightH023Darkwarden AprilFools22_Leather_Wolf */
    { 11103863044ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* SamuraiH024Manslayer AprilFools22_Leather_Sheep */
    { 11103863092ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* SamuraiH024Manslayer AprilFools22_Leather_Wolf */
    { 3552100629ULL, 3, "Spider Lady's Hitokiri (story)" },   /* SamuraiH024Manslayer Set02ao_MiniBoss_00000 */
    { 3526902522ULL, 3, "Developer template" },   /* VikingH025Zealot NPTemplate_00000 */
    { 11103864532ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* VikingH025Zealot AprilFools22_FullPlate_Sheep */
    { 11103864580ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* VikingH025Zealot AprilFools22_FullPlate_Wolf */
    { 3549791023ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* ChineseH026Betrayer AprilFools22_FullPlate_Sheep */
    { 3549791022ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* ChineseH026Betrayer AprilFools22_FullPlate_Wolf */
    { 3549791045ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightH027Warmonger AprilFools22_Leather_Sheep */
    { 3549791044ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightH027Warmonger AprilFools22_Leather_Wolf */
    { 3549791049ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightH028Gryphon AprilFools22_Leather_Sheep */
    { 3549791048ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightH028Gryphon AprilFools22_Leather_Wolf */
    { 11103863140ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* SamuraiH029Faceless AprilFools22_FullPlate_Sheep */
    { 11103863188ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* SamuraiH029Faceless AprilFools22_FullPlate_Wolf */
    { 3549791067ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* OutlandersH030PirateQueen AprilFools22_FullPlate_Sheep */
    { 3549791066ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* OutlandersH030PirateQueen AprilFools22_FullPlate_Wolf */
    { 3549791071ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* OutlandersH031Medjay AprilFools22_FullPlate_Sheep */
    { 3549791070ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* OutlandersH031Medjay AprilFools22_FullPlate_Wolf */
    { 11103861488ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* OutlandersH032Gazelle AprilFools22_FullPlate_Sheep */
    { 11103861536ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* OutlandersH032Gazelle AprilFools22_FullPlate_Wolf */
    { 2328999125ULL, 3, "Ayu 2 (story)" },   /* SamuraiChampion NPuniquehd04f_00001_Ayu */
    { 2467666569ULL, 3, "Ayu 4 (story)" },   /* SamuraiChampion NPuniquemd04f_00001_Ayu */
    { 2605844815ULL, 3, "Tokuhime (story)" },   /* SamuraiChampion NPTokuhime_00000 */
    { 2664294890ULL, 3, "Nobunaga (story)" },   /* SamuraiChampion NPNobunaga_00000 */
    { 2721846563ULL, 3, "Ayu (story)" },   /* SamuraiChampion NPAyu_00000 */
    { 2905407988ULL, 3, "Ayu 3 (story)" },   /* SamuraiChampion NPuniquehd04f_00002_Ayu */
    { 11103862160ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* SamuraiChampion AprilFools22_Leather_Sheep */
    { 11103862208ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* SamuraiChampion AprilFools22_Leather_Wolf */
    { 3554181236ULL, 3, "Spider Lady's Kensei (story)" },   /* SamuraiChampion Set03aom_MiniBoss_00000 */
    { 2242122423ULL, 3, "Mercy, head 2 (story)" },   /* KnightAssassin NPuniquemd01a_00000 */
    { 2683652267ULL, 3, "Mercy (story)" },   /* KnightAssassin NPMercy_00000 */
    { 3549791027ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* KnightAssassin AprilFools22_FullPlate_Sheep */
    { 3549791026ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* KnightAssassin AprilFools22_FullPlate_Wolf */
    { 2605844219ULL, 3, "Salavandar (story)" },   /* KnightChampion NPSalavandar_00000 */
    { 2719023841ULL, 3, "Knight rider (story)" },   /* KnightChampion NPHorserider_00000 */
    { 1475141912ULL, 3, "Daubeny (story)" },   /* KnightChampion NPDaubeny_00000 */
    { 3549790561ULL, 3, "Larry, April Fools 2021" },   /* KnightChampion AprilFools2021_LarrysDeadFace_00000 */
    { 3549791029ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* KnightChampion AprilFools22_Leather_Sheep */
    { 3549791028ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* KnightChampion AprilFools22_Leather_Wolf */
    { 3526902141ULL, 3, "Apprentice, trials ending (story)" },   /* VikingChampion NPTrialsOutroApprentice_00000 */
    { 3526902140ULL, 3, "Apprentice, trials ending" },   /* VikingChampion NPTrialsOutro_00000 */
    { 1771645480ULL, 3, "Story warrior 1, male" },   /* VikingChampion NPuniquemd02am_00000 */
    { 1549416876ULL, 3, "Story warrior 2" },   /* VikingChampion NPuniquehd01_00000 */
    { 2393018166ULL, 3, "Story warrior 3" },   /* VikingChampion NPuniquehd02_00000 */
    { 2482052817ULL, 3, "Ragnar 2 (story)" },   /* VikingChampion NPuniquehd04m_00000_Ragnar */
    { 2529947287ULL, 3, "Story warrior 4, male" },   /* VikingChampion NPuniquehd03m_00000 */
    { 2605844553ULL, 3, "Ragnar (story)" },   /* VikingChampion NPRagnar_00000 */
    { 2595594491ULL, 3, "Story warrior 5, female" },   /* VikingChampion NPuniquehd01f_00000 */
    { 2595594548ULL, 3, "Story warrior 6, female" },   /* VikingChampion NPuniquehd02f_00000 */
    { 2626293880ULL, 3, "Story warrior 7" },   /* VikingChampion NPuniquehd06_00000 */
    { 2467671901ULL, 3, "Ragnar 3 (story)" },   /* VikingChampion NPuniquemd04m_00000_Ragnar */
    { 2729165771ULL, 3, "Story warrior 8, female" },   /* VikingChampion NPuniquemd02af_00000 */
    { 11103863908ULL, 0, "April Fools 2022, sheep in full plate (whole hero skin)" },   /* VikingChampion AprilFools22_FullPlate_Sheep */
    { 11103863956ULL, 0, "April Fools 2022, wolf in full plate (whole hero skin)" },   /* VikingChampion AprilFools22_FullPlate_Wolf */
    { 1854760799ULL, 3, "Runa (story)" },   /* VikingHybrid NPruna_00000 */
    { 2467670988ULL, 3, "Runa 2 (story)" },   /* VikingHybrid NPuniquemd01f_00000_Runa */
    { 11103864820ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* VikingHybrid AprilFools22_Leather_Sheep */
    { 11103864868ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* VikingHybrid AprilFools22_Leather_Wolf */
    { 3526902134ULL, 3, "Apprentice general, trials (story)" },   /* VikingTank NPTrialsGeneralApprentice_00000 */
    { 3526902135ULL, 3, "Apprentice general, trials" },   /* VikingTank NPTrialsGeneralApprentice_00000 */
    { 1805059947ULL, 3, "Gudmundr (story)" },   /* VikingTank NPgudmundr_00000 */
    { 1722274879ULL, 3, "Story warrior 1, male" },   /* VikingTank NPuniquehd01m_00000 */
    { 1954470366ULL, 3, "Story warrior 2, male" },   /* VikingTank NPuniquehd02m_00000 */
    { 2444764072ULL, 3, "Story warrior 3, male" },   /* VikingTank NPuniquehd03m_00000 */
    { 2508299445ULL, 3, "Stigandr 2 (story)" },   /* VikingTank NPuniquehd04m_00000_Stigandr */
    { 2353199150ULL, 3, "Stigandr 3 (story)" },   /* VikingTank NPuniquemd04m_00000_Stigandr */
    { 2647154669ULL, 3, "Story warrior 4, male" },   /* VikingTank NPuniquehd05m_00000 */
    { 2467671665ULL, 3, "Gudmundr 2 (story)" },   /* VikingTank NPuniquemd05m_00000_Gudmundr */
    { 2911812479ULL, 3, "Stigandr (story)" },   /* VikingTank NPstigandr_00000 */
    { 3526903083ULL, 3, "Fake Gudmundr (story)" },   /* VikingTank NPgudmundrfakerset_00000 */
    { 3526901811ULL, 3, "Gudmundr's mug" },   /* VikingTank NPGudmundrMug_00000 */
    { 11103865012ULL, 0, "April Fools 2022, sheep in leather (whole hero skin)" },   /* VikingTank AprilFools22_Leather_Sheep */
    { 11103865060ULL, 0, "April Fools 2022, wolf in leather (whole hero skin)" },   /* VikingTank AprilFools22_Leather_Wolf */
};
