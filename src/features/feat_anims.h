/* made by research/generators/heroanim_feats.py: hero, root set, the feats he has an animation for (FEAT numbers, 0 = end), those of them that can't stand for others */
static const struct ft_anims { const char *hero; uint64_t rootset; uint8_t feat[11], no[11]; } g_ft_anims[] = {
    { "Tiandi", 0x11420366dULL, { 4, 22, 26, 81, 82, 89, 0 }, { 0 } },
    { "Shaolin", 0x11420672fULL, { 63, 67, 84, 85, 87, 0 }, { 85, 0 } },
    { "Nuxia", 0x12be37665ULL, { 15, 54, 96, 98, 99, 0 }, { 0 } },
    { "Jiang Jun", 0x12be3aaadULL, { 28, 38, 66, 77, 92, 93, 94, 0 }, { 0 } },
    { "Zhanhu", 0x1aea3a37bULL, { 83, 112, 113, 115, 0 }, { 0 } },
    { "Juren", 0x33c610a59ULL, { 1, 83, 93, 94, 0 }, { 0 } },
    { "Peacekeeper", 0x4ae37d0bULL, { 7, 8, 10, 12, 13, 24, 171, 0 }, { 10, 24, 171, 0 } },
    { "Warden", 0x430e193fULL, { 7, 8, 12, 22, 38, 54, 57, 66, 81, 0 }, { 7, 0 } },
    { "Centurion", 0x99b0e7daULL, { 7, 10, 20, 38, 57, 66, 75, 77, 0 }, { 0 } },
    { "Gladiator", 0xb0c7b03bULL, { 7, 12, 13, 18, 70, 79, 0 }, { 0 } },
    { "Black Prior", 0x1197e019cULL, { 26, 38, 81, 100, 101, 103, 0 }, { 0 } },
    { "Warmonger", 0x1d7dadd5eULL, { 1, 2, 68, 116, 117, 0 }, { 0 } },
    { "Gryphon", 0x21a0761feULL, { 1, 21, 32, 120, 121, 122, 123, 0 }, { 0 } },
    { "Lawbringer", 0x4ae87282ULL, { 7, 8, 11, 12, 35, 41, 66, 0 }, { 0 } },
    { "Conqueror", 0x459b27d8ULL, { 7, 8, 12, 41, 47, 0 }, { 0 } },
    { "Pirate", 0x248aeed8aULL, { 4, 22, 26, 81, 82, 89, 128, 129, 130, 131, 0 }, { 129, 130, 0 } },
    { "Medjay", 0x26cb54a11ULL, { 1, 7, 66, 134, 135, 0 }, { 0 } },
    { "Afeera", 0x27997c68fULL, { 57, 137, 139, 140, 0 }, { 137, 139, 0 } },
    { "Ocelotl", 0x295d5d92dULL, { 5, 10, 57, 66, 0 }, { 0 } },
    { "Khatun", 0x2f3743bbaULL, { 1, 38, 68, 163, 0 }, { 163, 0 } },
    { "Virtuosa", 0x3127a2f0eULL, { 38, 57, 66, 81, 168, 171, 0 }, { 168, 0 } },
    { "Orochi", 0x44af4475ULL, { 1, 10, 13, 42, 43, 61, 80, 83, 0 }, { 0 } },
    { "Kensei", 0x49b680e6ULL, { 1, 9, 14, 38, 56, 57, 61, 66, 83, 0 }, { 0 } },
    { "Shinobi", 0x99b550b0ULL, { 1, 10, 42, 61, 64, 80, 0 }, { 0 } },
    { "Aramusha", 0xbef748ccULL, { 1, 10, 13, 30, 41, 57, 61, 66, 0 }, { 0 } },
    { "Hitokiri", 0x1707f0538ULL, { 1, 13, 43, 56, 105, 107, 0 }, { 107, 0 } },
    { "Kyoshin", 0x237149921ULL, { 1, 2, 13, 61, 126, 127, 0 }, { 0 } },
    { "Sohei", 0x2c6bf63a8ULL, { 1, 2, 61, 152, 153, 155, 0 }, { 0 } },
    { "Arakure", 0x357af31a3ULL, { 15, 22, 0 }, { 0 } },
    { "Nobushi", 0x4a5ebc59ULL, { 1, 2, 10, 29, 57, 61, 66, 83, 0 }, { 0 } },
    { "Shugoki", 0x4b65b32fULL, { 1, 41, 58, 61, 83, 0 }, { 0 } },
    { "Berserker", 0x49a5c1ebULL, { 5, 6, 10, 13, 15, 26, 28, 32, 50, 0 }, { 0 } },
    { "Raider", 0x4ae313b3ULL, { 4, 5, 28, 32, 38, 57, 63, 66, 82, 0 }, { 0 } },
    { "Highlander", 0xb0ca2364ULL, { 5, 21, 28, 32, 38, 60, 66, 68, 83, 0 }, { 0 } },
    { "Shaman", 0xc13529b0ULL, { 5, 6, 28, 32, 33, 66, 67, 80, 0 }, { 0 } },
    { "Jormungandr", 0x1a4e6451bULL, { 20, 32, 54, 67, 110, 111, 0 }, { 32, 0 } },
    { "Varangian Guard", 0x2b499aae9ULL, { 57, 149, 0 }, { 0 } },
    { "Valkyrie", 0x4b61802cULL, { 5, 10, 28, 32, 40, 41, 67, 0 }, { 0 } },
    { "Warlord", 0x459b5168ULL, { 5, 28, 32, 41, 0 }, { 0 } },
};
/* the moves: root set, feat, move id */
static const struct { uint64_t rootset; uint8_t feat; uint64_t move; } g_ft_moves[] = {
    { 0x11420366dULL, 82, 0x1549dee12ULL },
    { 0x11420366dULL, 89, 0x15228c1adULL },
    { 0x11420366dULL, 26, 0xd30a6ce2ULL },
    { 0x11420366dULL, 22, 0xd30a6ce9ULL },
    { 0x11420366dULL, 4, 0xd30a6ceeULL },
    { 0x11420366dULL, 81, 0xd30a6cf5ULL },
    { 0x11420672fULL, 85, 0xd340c5b1ULL },
    { 0x11420672fULL, 85, 0xd340c5b6ULL },
    { 0x11420672fULL, 85, 0xd340c5b8ULL },
    { 0x11420672fULL, 84, 0x1549e3b5dULL },
    { 0x11420672fULL, 63, 0x165689573ULL },
    { 0x11420672fULL, 87, 0x15c303f87ULL },
    { 0x11420672fULL, 87, 0x15c33906fULL },
    { 0x11420672fULL, 87, 0x15c339641ULL },
    { 0x11420672fULL, 67, 0xeffc6e17ULL },
    { 0x12be37665ULL, 15, 0x15c3f6229ULL },
    { 0x12be37665ULL, 98, 0xd340c47fULL },
    { 0x12be37665ULL, 96, 0xd340c493ULL },
    { 0x12be37665ULL, 96, 0x1805b21a8ULL },
    { 0x12be37665ULL, 96, 0xd340c610ULL },
    { 0x12be37665ULL, 96, 0xd340c619ULL },
    { 0x12be37665ULL, 99, 0xd340c4a0ULL },
    { 0x12be37665ULL, 54, 0x16568990bULL },
    { 0x12be3aaadULL, 66, 0x12be3b850ULL },
    { 0x12be3aaadULL, 92, 0x16d917026ULL },
    { 0x12be3aaadULL, 92, 0xd30a6dbbULL },
    { 0x12be3aaadULL, 92, 0xd30a6e5fULL },
    { 0x12be3aaadULL, 38, 0xd30a6d38ULL },
    { 0x12be3aaadULL, 77, 0xd30a6d3bULL },
    { 0x12be3aaadULL, 28, 0x1549df38dULL },
    { 0x12be3aaadULL, 93, 0xd30a6e27ULL },
    { 0x12be3aaadULL, 93, 0xd30a6e59ULL },
    { 0x12be3aaadULL, 93, 0xd30a6e5bULL },
    { 0x12be3aaadULL, 94, 0xd30a6e01ULL },
    { 0x12be3aaadULL, 94, 0xd30a6e04ULL },
    { 0x12be3aaadULL, 94, 0xd30a6e07ULL },
    { 0x1aea3a37bULL, 115, 0x1bec60a46ULL },
    { 0x1aea3a37bULL, 112, 0x1bec56306ULL },
    { 0x1aea3a37bULL, 83, 0x1aea3b255ULL },
    { 0x1aea3a37bULL, 113, 0xd35f47aeULL },
    { 0x33c610a59ULL, 83, 0x369d8ed2aULL },
    { 0x33c610a59ULL, 1, 0x35ae5f3adULL },
    { 0x33c610a59ULL, 93, 0x33c612f4bULL },
    { 0x33c610a59ULL, 93, 0x33c612f62ULL },
    { 0x33c610a59ULL, 93, 0x33c612f69ULL },
    { 0x33c610a59ULL, 94, 0x33c612f96ULL },
    { 0x33c610a59ULL, 94, 0x33c612fa7ULL },
    { 0x33c610a59ULL, 94, 0x33c612fbeULL },
    { 0x4ae37d0bULL, 8, 0x976040f7ULL },
    { 0x4ae37d0bULL, 12, 0x97604103ULL },
    { 0x4ae37d0bULL, 171, 0x3119bfae4ULL },
    { 0x4ae37d0bULL, 13, 0x97604116ULL },
    { 0x4ae37d0bULL, 7, 0x97604113ULL },
    { 0x4ae37d0bULL, 24, 0x9760410bULL },
    { 0x4ae37d0bULL, 10, 0x976040feULL },
    { 0x430e193fULL, 57, 0x7bf68e93ULL },
    { 0x430e193fULL, 66, 0x7bf68e8dULL },
    { 0x430e193fULL, 22, 0x7bf68e99ULL },
    { 0x430e193fULL, 7, 0xd3bd0c40ULL },
    { 0x430e193fULL, 38, 0x7bf68e95ULL },
    { 0x430e193fULL, 12, 0x7bf68ea0ULL },
    { 0x430e193fULL, 8, 0x7bf68ea8ULL },
    { 0x430e193fULL, 81, 0x7bf68eabULL },
    { 0x430e193fULL, 54, 0x7bf68eadULL },
    { 0x99b0e7daULL, 75, 0xbe55eed5ULL },
    { 0x99b0e7daULL, 77, 0xbe55eee7ULL },
    { 0x99b0e7daULL, 66, 0xbe55eafaULL },
    { 0x99b0e7daULL, 20, 0xbe55ef05ULL },
    { 0x99b0e7daULL, 57, 0xbe55eb1aULL },
    { 0x99b0e7daULL, 38, 0xbe55eb35ULL },
    { 0x99b0e7daULL, 7, 0xbe55eb45ULL },
    { 0x99b0e7daULL, 10, 0xbeb41995ULL },
    { 0xb0c7b03bULL, 7, 0xc1dd6804ULL },
    { 0xb0c7b03bULL, 70, 0xb0c7baefULL },
    { 0xb0c7b03bULL, 79, 0xb0c7bb04ULL },
    { 0xb0c7b03bULL, 13, 0xc1fcd651ULL },
    { 0xb0c7b03bULL, 18, 0xc1dd65e8ULL },
    { 0xb0c7b03bULL, 12, 0xc1dd67f3ULL },
    { 0x1197e019cULL, 103, 0xd3548a6cULL },
    { 0x1197e019cULL, 101, 0xd3548a70ULL },
    { 0x1197e019cULL, 26, 0xd3549109ULL },
    { 0x1197e019cULL, 38, 0x1a2ce9b30ULL },
    { 0x1197e019cULL, 81, 0xd35490fbULL },
    { 0x1197e019cULL, 100, 0x195999991ULL },
    { 0x1d7dadd5eULL, 1, 0xd380c30fULL },
    { 0x1d7dadd5eULL, 116, 0x204de540fULL },
    { 0x1d7dadd5eULL, 117, 0xd380c2acULL },
    { 0x1d7dadd5eULL, 2, 0xd380c30cULL },
    { 0x1d7dadd5eULL, 68, 0xd380c305ULL },
    { 0x1d7dadd5eULL, 68, 0xd380c308ULL },
    { 0x21a0761feULL, 120, 0xd37590c4ULL },
    { 0x21a0761feULL, 121, 0x2253884a7ULL },
    { 0x21a0761feULL, 123, 0x21e9d8137ULL },
    { 0x21a0761feULL, 122, 0x21e9ceb42ULL },
    { 0x21a0761feULL, 32, 0x22847bb5dULL },
    { 0x21a0761feULL, 21, 0x23360db7aULL },
    { 0x21a0761feULL, 1, 0x22847c7f4ULL },
    { 0x4ae87282ULL, 8, 0x7c1e3e19ULL },
    { 0x4ae87282ULL, 35, 0x7c1e3e5dULL },
    { 0x4ae87282ULL, 12, 0x7c1e3e64ULL },
    { 0x4ae87282ULL, 7, 0x7c1e3e8aULL },
    { 0x4ae87282ULL, 66, 0x7c5f8f75ULL },
    { 0x4ae87282ULL, 41, 0x7c5f8f8fULL },
    { 0x4ae87282ULL, 11, 0x7c5f8f93ULL },
    { 0x459b27d8ULL, 41, 0x7bf69b24ULL },
    { 0x459b27d8ULL, 7, 0x7fb3a1ecULL },
    { 0x459b27d8ULL, 12, 0x7bf69b35ULL },
    { 0x459b27d8ULL, 8, 0x7bf69b2bULL },
    { 0x459b27d8ULL, 47, 0x7bf69b3aULL },
    { 0x248aeed8aULL, 131, 0x25d90ea13ULL },
    { 0x248aeed8aULL, 131, 0x25d90ea15ULL },
    { 0x248aeed8aULL, 128, 0xd374a274ULL },
    { 0x248aeed8aULL, 128, 0xd374a275ULL },
    { 0x248aeed8aULL, 128, 0xd3749adcULL },
    { 0x248aeed8aULL, 128, 0xd3749ae0ULL },
    { 0x248aeed8aULL, 130, 0xd374a279ULL },
    { 0x248aeed8aULL, 130, 0xd374a27dULL },
    { 0x248aeed8aULL, 130, 0xd374a27eULL },
    { 0x248aeed8aULL, 130, 0xd374a27fULL },
    { 0x248aeed8aULL, 129, 0x25e847560ULL },
    { 0x248aeed8aULL, 130, 0x25d90e570ULL },
    { 0x248aeed8aULL, 130, 0x25d90e572ULL },
    { 0x248aeed8aULL, 89, 0x248aefb1bULL },
    { 0x248aeed8aULL, 128, 0x25d90d9a5ULL },
    { 0x248aeed8aULL, 128, 0x25d90d9aaULL },
    { 0x248aeed8aULL, 26, 0x248aefb48ULL },
    { 0x248aeed8aULL, 22, 0x248aefb6dULL },
    { 0x248aeed8aULL, 82, 0x248aefb80ULL },
    { 0x248aeed8aULL, 4, 0x248aefba8ULL },
    { 0x248aeed8aULL, 81, 0x248aefbccULL },
    { 0x26cb54a11ULL, 66, 0x27a961c55ULL },
    { 0x26cb54a11ULL, 1, 0x26cb558e3ULL },
    { 0x26cb54a11ULL, 7, 0x27a941f8aULL },
    { 0x26cb54a11ULL, 135, 0x273be318eULL },
    { 0x26cb54a11ULL, 135, 0x273be3196ULL },
    { 0x26cb54a11ULL, 134, 0x273be31b5ULL },
    { 0x26cb54a11ULL, 134, 0x273be31bdULL },
    { 0x27997c68fULL, 57, 0x29975fe8bULL },
    { 0x27997c68fULL, 137, 0x2972044ffULL },
    { 0x27997c68fULL, 137, 0x297204567ULL },
    { 0x27997c68fULL, 137, 0xd3bd0476ULL },
    { 0x27997c68fULL, 137, 0xd3bd0478ULL },
    { 0x27997c68fULL, 137, 0xd375dd70ULL },
    { 0x27997c68fULL, 137, 0xd375dd71ULL },
    { 0x27997c68fULL, 139, 0x29431df58ULL },
    { 0x27997c68fULL, 139, 0xd3bd043cULL },
    { 0x27997c68fULL, 139, 0xd3bd043dULL },
    { 0x27997c68fULL, 139, 0xd3bd044bULL },
    { 0x27997c68fULL, 139, 0xd3bd0450ULL },
    { 0x27997c68fULL, 139, 0xd3bd0454ULL },
    { 0x27997c68fULL, 139, 0xd375dd72ULL },
    { 0x27997c68fULL, 139, 0xd375dd73ULL },
    { 0x27997c68fULL, 139, 0xd3fa8040ULL },
    { 0x27997c68fULL, 140, 0x29433b179ULL },
    { 0x295d5d92dULL, 5, 0xd375ce36ULL },
    { 0x295d5d92dULL, 10, 0xd375cf5cULL },
    { 0x295d5d92dULL, 57, 0xd375cf6bULL },
    { 0x295d5d92dULL, 66, 0xd375cf72ULL },
    { 0x2f3743bbaULL, 68, 0x311353811ULL },
    { 0x2f3743bbaULL, 68, 0x311353821ULL },
    { 0x2f3743bbaULL, 1, 0x2f3744be1ULL },
    { 0x2f3743bbaULL, 163, 0xd375dba4ULL },
    { 0x2f3743bbaULL, 163, 0xd375dbabULL },
    { 0x2f3743bbaULL, 163, 0xd375dcc3ULL },
    { 0x2f3743bbaULL, 163, 0xd375dba5ULL },
    { 0x2f3743bbaULL, 163, 0xd375dbaeULL },
    { 0x2f3743bbaULL, 163, 0xd375dcc5ULL },
    { 0x2f3743bbaULL, 163, 0xd375dba8ULL },
    { 0x2f3743bbaULL, 163, 0xd375dbb4ULL },
    { 0x2f3743bbaULL, 163, 0xd375dcc6ULL },
    { 0x2f3743bbaULL, 38, 0x3113545fcULL },
    { 0x3127a2f0eULL, 168, 0x32287aa95ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d5ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d6ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d7ULL },
    { 0x3127a2f0eULL, 171, 0x328cf351cULL },
    { 0x3127a2f0eULL, 171, 0xd3ddc7f1ULL },
    { 0x3127a2f0eULL, 81, 0x3127a3c96ULL },
    { 0x3127a2f0eULL, 57, 0x33794bf2bULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc63eULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d2ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d3ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d4ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc63fULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d8ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7d9ULL },
    { 0x3127a2f0eULL, 168, 0xd3ddc7daULL },
    { 0x3127a2f0eULL, 66, 0x33794bf6bULL },
    { 0x3127a2f0eULL, 38, 0x33794bf98ULL },
    { 0x44af4475ULL, 61, 0x7b8fc42dULL },
    { 0x44af4475ULL, 43, 0x7b8fc434ULL },
    { 0x44af4475ULL, 10, 0x7b8fc43fULL },
    { 0x44af4475ULL, 83, 0x7b8fc446ULL },
    { 0x44af4475ULL, 13, 0x7b8fc449ULL },
    { 0x44af4475ULL, 1, 0x7b8fc44bULL },
    { 0x44af4475ULL, 80, 0x7b8fc44dULL },
    { 0x44af4475ULL, 42, 0x7b8fc42bULL },
    { 0x49b680e6ULL, 38, 0x7b8feeadULL },
    { 0x49b680e6ULL, 61, 0x7b8feeafULL },
    { 0x49b680e6ULL, 83, 0x7b8feeb6ULL },
    { 0x49b680e6ULL, 57, 0x7b8feeb9ULL },
    { 0x49b680e6ULL, 1, 0x7b8feebbULL },
    { 0x49b680e6ULL, 9, 0x7b8feebdULL },
    { 0x49b680e6ULL, 14, 0x7b8feec4ULL },
    { 0x49b680e6ULL, 66, 0x7b8feec7ULL },
    { 0x49b680e6ULL, 56, 0x7b8feecdULL },
    { 0x99b550b0ULL, 80, 0xbe55fc10ULL },
    { 0x99b550b0ULL, 42, 0xbe55fbaeULL },
    { 0x99b550b0ULL, 61, 0xbe55fbccULL },
    { 0x99b550b0ULL, 64, 0xbe55fbddULL },
    { 0x99b550b0ULL, 10, 0x99b55efdULL },
    { 0x99b550b0ULL, 1, 0xbe55fbfbULL },
    { 0xbef748ccULL, 41, 0xc0be766eULL },
    { 0xbef748ccULL, 66, 0xc0be72b1ULL },
    { 0xbef748ccULL, 57, 0xc0be72d2ULL },
    { 0xbef748ccULL, 30, 0xc7234f68ULL },
    { 0xbef748ccULL, 1, 0xc7234f7aULL },
    { 0xbef748ccULL, 61, 0xc7234f90ULL },
    { 0xbef748ccULL, 10, 0xbef7565fULL },
    { 0xbef748ccULL, 13, 0xbef75687ULL },
    { 0x1707f0538ULL, 105, 0xd35f4227ULL },
    { 0x1707f0538ULL, 1, 0x1ad3402aaULL },
    { 0x1707f0538ULL, 56, 0x1ad3402bdULL },
    { 0x1707f0538ULL, 43, 0x1ad340522ULL },
    { 0x1707f0538ULL, 13, 0x1ad340546ULL },
    { 0x1707f0538ULL, 107, 0xd3385256ULL },
    { 0x1707f0538ULL, 107, 0xd338525eULL },
    { 0x1707f0538ULL, 107, 0xd3385261ULL },
    { 0x237149921ULL, 2, 0x246cc4e62ULL },
    { 0x237149921ULL, 127, 0x240027c63ULL },
    { 0x237149921ULL, 61, 0x23714b91dULL },
    { 0x237149921ULL, 13, 0x23714b999ULL },
    { 0x237149921ULL, 1, 0x23714b9c1ULL },
    { 0x237149921ULL, 126, 0xd380cee2ULL },
    { 0x2c6bf63a8ULL, 153, 0x2e9ea2440ULL },
    { 0x2c6bf63a8ULL, 152, 0x2f5c16866ULL },
    { 0x2c6bf63a8ULL, 2, 0x2fa1bab6bULL },
    { 0x2c6bf63a8ULL, 155, 0x2e9ea2d84ULL },
    { 0x2c6bf63a8ULL, 61, 0x2c6bf706cULL },
    { 0x2c6bf63a8ULL, 1, 0x2c6bf709dULL },
    { 0x357af31a3ULL, 15, 0x38e127c3fULL },
    { 0x357af31a3ULL, 22, 0x38e126e89ULL },
    { 0x4a5ebc59ULL, 61, 0x93f8b004ULL },
    { 0x4a5ebc59ULL, 2, 0x93f8b006ULL },
    { 0x4a5ebc59ULL, 83, 0x93f8b008ULL },
    { 0x4a5ebc59ULL, 29, 0x93f8b4a3ULL },
    { 0x4a5ebc59ULL, 1, 0x93f8b4a5ULL },
    { 0x4a5ebc59ULL, 10, 0x93f8b495ULL },
    { 0x4a5ebc59ULL, 57, 0x93f8b4a7ULL },
    { 0x4a5ebc59ULL, 66, 0x93f8b4a9ULL },
    { 0x4b65b32fULL, 41, 0x9716a41fULL },
    { 0x4b65b32fULL, 61, 0x9716a421ULL },
    { 0x4b65b32fULL, 83, 0x9716a428ULL },
    { 0x4b65b32fULL, 1, 0x9716a42bULL },
    { 0x4b65b32fULL, 58, 0x9716a42dULL },
    { 0x49a5c1ebULL, 13, 0x7b793070ULL },
    { 0x49a5c1ebULL, 32, 0x7b79306eULL },
    { 0x49a5c1ebULL, 50, 0x7b793079ULL },
    { 0x49a5c1ebULL, 6, 0x7b79307eULL },
    { 0x49a5c1ebULL, 15, 0x7b793080ULL },
    { 0x49a5c1ebULL, 10, 0x7b79307cULL },
    { 0x49a5c1ebULL, 28, 0x7b793087ULL },
    { 0x49a5c1ebULL, 26, 0x7b793072ULL },
    { 0x49a5c1ebULL, 5, 0x7b79308aULL },
    { 0x4ae313b3ULL, 82, 0x7b137554ULL },
    { 0x4ae313b3ULL, 5, 0x7b137567ULL },
    { 0x4ae313b3ULL, 32, 0x7b137569ULL },
    { 0x4ae313b3ULL, 38, 0x7b137565ULL },
    { 0x4ae313b3ULL, 57, 0x7b13756bULL },
    { 0x4ae313b3ULL, 4, 0x7b13756dULL },
    { 0x4ae313b3ULL, 28, 0x7b137574ULL },
    { 0x4ae313b3ULL, 63, 0x7b137577ULL },
    { 0x4ae313b3ULL, 66, 0x7b135fb2ULL },
    { 0xb0ca2364ULL, 60, 0xc2a3fedbULL },
    { 0xb0ca2364ULL, 66, 0xb0ca2f1bULL },
    { 0xb0ca2364ULL, 38, 0xb0ca2f48ULL },
    { 0xb0ca2364ULL, 21, 0xb0ca2f95ULL },
    { 0xb0ca2364ULL, 83, 0xc2a3fe95ULL },
    { 0xb0ca2364ULL, 5, 0xc2a3fa9bULL },
    { 0xb0ca2364ULL, 32, 0xc2a3fab2ULL },
    { 0xb0ca2364ULL, 68, 0xc742ecf0ULL },
    { 0xb0ca2364ULL, 66, 0xc742ed29ULL },
    { 0xb0ca2364ULL, 38, 0xc742ed42ULL },
    { 0xb0ca2364ULL, 28, 0xc2a3facdULL },
    { 0xb0ca2364ULL, 21, 0xc742ed50ULL },
    { 0xb0ca2364ULL, 5, 0xc742ed67ULL },
    { 0xb0ca2364ULL, 32, 0xc742ed7aULL },
    { 0xb0ca2364ULL, 28, 0xc742ed97ULL },
    { 0xb0ca2364ULL, 60, 0xc742edb6ULL },
    { 0xb0ca2364ULL, 83, 0xc742eda6ULL },
    { 0xb0ca2364ULL, 68, 0x7b135fbaULL },
    { 0xb0ca2364ULL, 68, 0x7b135fbeULL },
    { 0xc13529b0ULL, 80, 0xd2791e34ULL },
    { 0xc13529b0ULL, 32, 0xc72344b9ULL },
    { 0xc13529b0ULL, 28, 0xc72344dbULL },
    { 0xc13529b0ULL, 33, 0xc72344edULL },
    { 0xc13529b0ULL, 6, 0xc711ff8eULL },
    { 0xc13529b0ULL, 5, 0xc711ffa6ULL },
    { 0xc13529b0ULL, 67, 0xc72347aaULL },
    { 0xc13529b0ULL, 66, 0xc72343adULL },
    { 0x1a4e6451bULL, 32, 0xd38dc073ULL },
    { 0x1a4e6451bULL, 67, 0x1a0ae0880ULL },
    { 0x1a4e6451bULL, 54, 0x1a0ae02b2ULL },
    { 0x1a4e6451bULL, 111, 0xd34d7d0bULL },
    { 0x1a4e6451bULL, 111, 0x1cca065e3ULL },
    { 0x1a4e6451bULL, 110, 0x1a0ac2fb1ULL },
    { 0x1a4e6451bULL, 20, 0x1a0adffc9ULL },
    { 0x2b499aae9ULL, 149, 0xd380d950ULL },
    { 0x2b499aae9ULL, 57, 0x2d90267c7ULL },
    { 0x4b61802cULL, 41, 0x97168dfbULL },
    { 0x4b61802cULL, 32, 0x97168821ULL },
    { 0x4b61802cULL, 10, 0x97168823ULL },
    { 0x4b61802cULL, 40, 0x97168dd6ULL },
    { 0x4b61802cULL, 28, 0x97168df8ULL },
    { 0x4b61802cULL, 67, 0x97168e00ULL },
    { 0x4b61802cULL, 5, 0x97168dfdULL },
    { 0x459b5168ULL, 41, 0x96ddc63cULL },
    { 0x459b5168ULL, 32, 0x96ddc642ULL },
    { 0x459b5168ULL, 5, 0x96ddc650ULL },
    { 0x459b5168ULL, 28, 0x96ddc64aULL },
};
/* the move another hero gets for this feat */
static const struct { uint8_t feat; uint64_t move; } g_ft_source[] = {
    { 1, 0x7b8fc44bULL },      /* Orochi */
    { 2, 0x2fa1bab6bULL },      /* Sohei */
    { 4, 0x7b13756dULL },      /* Raider */
    { 5, 0x97168dfdULL },      /* Valkyrie */
    { 6, 0xc711ff8eULL },      /* Shaman */
    { 7, 0x7c1e3e8aULL },      /* Lawbringer */
    { 8, 0x7c1e3e19ULL },      /* Lawbringer */
    { 9, 0x7b8feebdULL },      /* Kensei */
    { 10, 0x7b8fc43fULL },      /* Orochi */
    { 11, 0x7c5f8f93ULL },      /* Lawbringer */
    { 12, 0x7c1e3e64ULL },      /* Lawbringer */
    { 13, 0x7b8fc449ULL },      /* Orochi */
    { 14, 0x7b8feec4ULL },      /* Kensei */
    { 15, 0x15c3f6229ULL },      /* Nuxia */
    { 18, 0xc1dd65e8ULL },      /* Gladiator */
    { 20, 0x1a0adffc9ULL },      /* Jormungandr */
    { 21, 0x23360db7aULL },      /* Gryphon */
    { 22, 0x248aefb6dULL },      /* Pirate */
    { 24, 0x9760410bULL },      /* Peacekeeper */
    { 26, 0x248aefb48ULL },      /* Pirate */
    { 28, 0x97168df8ULL },      /* Valkyrie */
    { 29, 0x93f8b4a3ULL },      /* Nobushi */
    { 30, 0xc7234f68ULL },      /* Aramusha */
    { 32, 0x97168821ULL },      /* Valkyrie */
    { 33, 0xc72344edULL },      /* Shaman */
    { 35, 0x7c1e3e5dULL },      /* Lawbringer */
    { 38, 0x7b137565ULL },      /* Raider */
    { 40, 0x97168dd6ULL },      /* Valkyrie */
    { 41, 0x97168dfbULL },      /* Valkyrie */
    { 42, 0x7b8fc42bULL },      /* Orochi */
    { 43, 0x7b8fc434ULL },      /* Orochi */
    { 47, 0x7bf69b3aULL },      /* Conqueror */
    { 50, 0x7b793079ULL },      /* Berserker */
    { 54, 0x16568990bULL },      /* Nuxia */
    { 56, 0x7b8feecdULL },      /* Kensei */
    { 57, 0xc0be72d2ULL },      /* Aramusha */
    { 58, 0x9716a42dULL },      /* Shugoki */
    { 60, 0xc2a3fedbULL },      /* Highlander */
    { 61, 0x7b8fc42dULL },      /* Orochi */
    { 63, 0x7b137577ULL },      /* Raider */
    { 64, 0xbe55fbddULL },      /* Shinobi */
    { 66, 0xc0be72b1ULL },      /* Aramusha */
    { 67, 0x97168e00ULL },      /* Valkyrie */
    { 70, 0xb0c7baefULL },      /* Gladiator */
    { 75, 0xbe55eed5ULL },      /* Centurion */
    { 77, 0xd30a6d3bULL },      /* Jiang Jun */
    { 79, 0xb0c7bb04ULL },      /* Gladiator */
    { 80, 0x7b8fc44dULL },      /* Orochi */
    { 81, 0x248aefbccULL },      /* Pirate */
    { 82, 0x7b137554ULL },      /* Raider */
    { 83, 0x7b8fc446ULL },      /* Orochi */
    { 84, 0x1549e3b5dULL },      /* Shaolin */
    { 85, 0xd340c5b1ULL },      /* Shaolin */
    { 87, 0x15c303f87ULL },      /* Shaolin */
    { 89, 0x248aefb1bULL },      /* Pirate */
    { 92, 0x16d917026ULL },      /* Jiang Jun */
    { 93, 0xd30a6e27ULL },      /* Jiang Jun */
    { 94, 0xd30a6e01ULL },      /* Jiang Jun */
    { 96, 0xd340c493ULL },      /* Nuxia */
    { 98, 0xd340c47fULL },      /* Nuxia */
    { 99, 0xd340c4a0ULL },      /* Nuxia */
    { 100, 0x195999991ULL },      /* Black Prior */
    { 101, 0xd3548a70ULL },      /* Black Prior */
    { 103, 0xd3548a6cULL },      /* Black Prior */
    { 105, 0xd35f4227ULL },      /* Hitokiri */
    { 107, 0xd3385256ULL },      /* Hitokiri */
    { 110, 0x1a0ac2fb1ULL },      /* Jormungandr */
    { 111, 0xd34d7d0bULL },      /* Jormungandr */
    { 112, 0x1bec56306ULL },      /* Zhanhu */
    { 113, 0xd35f47aeULL },      /* Zhanhu */
    { 115, 0x1bec60a46ULL },      /* Zhanhu */
    { 116, 0x204de540fULL },      /* Warmonger */
    { 117, 0xd380c2acULL },      /* Warmonger */
    { 120, 0xd37590c4ULL },      /* Gryphon */
    { 121, 0x2253884a7ULL },      /* Gryphon */
    { 122, 0x21e9ceb42ULL },      /* Gryphon */
    { 123, 0x21e9d8137ULL },      /* Gryphon */
    { 126, 0xd380cee2ULL },      /* Kyoshin */
    { 127, 0x240027c63ULL },      /* Kyoshin */
    { 128, 0xd374a274ULL },      /* Pirate */
    { 129, 0x25e847560ULL },      /* Pirate */
    { 130, 0xd374a279ULL },      /* Pirate */
    { 131, 0x25d90ea13ULL },      /* Pirate */
    { 134, 0x273be31b5ULL },      /* Medjay */
    { 135, 0x273be318eULL },      /* Medjay */
    { 137, 0x2972044ffULL },      /* Afeera */
    { 139, 0x29431df58ULL },      /* Afeera */
    { 140, 0x29433b179ULL },      /* Afeera */
    { 149, 0xd380d950ULL },      /* Varangian Guard */
    { 152, 0x2f5c16866ULL },      /* Sohei */
    { 153, 0x2e9ea2440ULL },      /* Sohei */
    { 155, 0x2e9ea2d84ULL },      /* Sohei */
    { 163, 0xd375dba4ULL },      /* Khatun */
    { 168, 0x32287aa95ULL },      /* Virtuosa */
    { 171, 0x328cf351cULL },      /* Virtuosa */
};
