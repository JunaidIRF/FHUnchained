"""Writes src/overlay/game_assets_table.h: where the overlay finds the game's own UI pictures in the
player's install (build 70.737). Nothing is copied out of the game; the DLL reads these at run time.

UI pieces (row band, inner glow, selection stroke, divider, arrow, key glyphs) are the bitmaps of the
game's GenericLists movie (gameassetpc_00_aa 8fa8e60f129325c1) and the PC button container.
Modifier icons: each modifier file references its icon MapSpecs (field hash 0xb84fc8d1); the
64x64 level-1 MapSpec is a standalone gamedatapc file (fileID = its objectId) with the TextureMap
inline. Every entry is checked here by reading and decoding it."""
import os, sys, struct, json
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge, ui_tex

OUT = os.path.join(paths.SRC, 'overlay', 'game_assets_table.h')

# id, archive, container fid, TextureMap name (inline)   |  or blob: name None, w, h, engine format
UI = [
    ('GA_SQUARE',    'gameobjectpc_00', 0x97c816d97ac32169, 'UI_Generic_Square_Map'),
    ('GA_STROKE',    'gameobjectpc_00', 0x97c816d97ac32169, 'UI_Generic_Stroke_64x64_Map'),
    ('GA_ARROW',     'gameobjectpc_00', 0x97c816d97ac32169, 'UI_Menu_Generic_Arrow_Map'),
    ('GA_CORNER',    'gameobjectpc_00', 0x97c816d97ac32169, 'UI_MENU_SelectorCorner_Map'),
    ('GA_KEY_1',     'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_1_Map'),
    ('GA_KEY_2',     'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_2_Map'),
    ('GA_KEY_3',     'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_3_Map'),
    ('GA_KEY_4',     'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_4_Map'),
    ('GA_KEY_5',     'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_5_Map'),
    ('GA_KEY_ESC',   'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_ESC_Map'),
    ('GA_KEY_ENTER', 'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_KBEnter_Map'),
    ('GA_KEY_MOUSE', 'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_MouseLeftButClick_Map'),
    ('GA_GLOW',      'gameassetpc_00_aa', 0xc0724ed9fa7dfb26, None, 256, 256, 5),   # UI_Menu_InnerGlow_Map
    ('GA_BAND',      'gameassetpc_00_aa', 0xdf184b922b45b68b, None, 256, 64, 5),    # UI_Menu_Stat_ListItemBG_Map
    ('GA_LEGEND_BG', 'gameassetpc_00_aa', 0xf0b6be86349fb383, None, 188, 60, 5),    # ui_menu_legend_bg_Map (footer legend strip)
    # the option toggle's box (GenericLists_Bold_OptionToggleItem: ToggleOff 32x32 at 0.6, ToggleOn 64x44 shape)
    ('GA_TOGGLE_OFF', 'gameobjectpc_00', 0xcc03fc6406e0f42d, 'UI_Menu_WidgetList_Off_Map'),
    ('GA_TOGGLE_ON',  'gameobjectpc_00', 0xcc03fc6406e0f42d, 'UI_Menu_WidgetList_On_Map'),
    ('GA_KEY_F1',     'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_F1_Map'),     # the Options pages' RESET TO DEFAULT
    # controller buttons (2026-12-18: shown instead of the keys while a controller is used, like the game's own legends;
    # Xbox for Auto / Xbox360, PlayStation for PS4: Options > Control Icon Display = options.ini [UI Global] IconOverride)
    ('GA_PAD_A',      'gamedatapc_00', 0x47781dfc, 'X1_A_Map'),
    ('GA_PAD_B',      'gamedatapc_00', 0x47781e09, 'X1_B_Map'),
    ('GA_PAD_X',      'gamedatapc_00', 0x47781f82, 'X1_X_Map'),
    ('GA_PAD_Y',      'gamedatapc_00', 0x47781f9c, 'X1_Y_Map'),
    ('GA_PAD_LB',     'gamedatapc_00', 0x47781e64, 'X1_LB_Map'),
    ('GA_PAD_RB',     'gamedatapc_00', 0x47781ed9, 'X1_RB_Map'),
    ('GA_PAD_LT',     'gamedatapc_00', 0x47c1b090, 'X1_LT_Map'),
    ('GA_PAD_START',  'gamedatapc_00', 0x47781f75, 'X1_Start_Map'),
    ('GA_PAD_BACK',   'gamedatapc_00', 0x47781e16, 'X1_Back_Map'),
    ('GA_PAD_DPAD',   'gamedatapc_00', 0x47781e23, 'X1_DPad_Map'),
    ('GA_PS_CROSS',   'gamedatapc_00', 0x47781c01, 'PS4_Cross_Map'),
    ('GA_PS_CIRCLE',  'gamedatapc_00', 0x47781bf4, 'PS4_Circle_Map'),
    ('GA_PS_SQUARE',  'gamedatapc_00', 0x47781d94, 'PS4_Square_Map'),
    ('GA_PS_TRIANGLE','gamedatapc_00', 0x47781def, 'PS4_Triangle_Map'),
    ('GA_PS_L1',      'gamedatapc_00', 0x47781cb7, 'PS4_L1_Map'),
    ('GA_PS_R1',      'gamedatapc_00', 0x47781d60, 'PS4_R1_Map'),
    ('GA_PS_L2',      'gamedatapc_00', 0x47781cc4, 'PS4_L2_Map'),
    ('GA_PS_OPTIONS', 'gamedatapc_00', 0x47781cde, 'PS4_Options_Map'),
    ('GA_PS_TOUCH',   'gamedatapc_00', 0x47781da1, 'PS4_TouchPad_Map'),
    ('GA_PS_DPAD',    'gamedatapc_00', 0x47781c0e, 'PS4_DPAd_Map'),
    # objectives (MissionObjectiveWidget sub entries: 32x32 at 0.7)
    ('GA_CHECK_DONE', 'gameobjectpc_00', 0xfb8c964e7c329301, 'UI_Common_CheckMark_Complete_Objectives_Map'),
    ('GA_CHECK_TODO', 'gameobjectpc_00', 0xfb8c964e7c329301, 'UI_Common_CheckMark_ToDo_Objectives_Map'),
]
# the other keys (A - Z in a row: ui_key_id counts on it), the same pictures as in the game's own key settings
UI += [('GA_KEY_' + n, 'gameobjectpc_00', 0xcf89be888897d7f7, 'PC_%s_Map' % (m or n)) for n, m in
       [(c, '') for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'] + [('SHIFT', 'L_SHIFT'), ('CTRL', 'L_CTRL'), ('SPACE', 'KBSpace'), ('DELETE', 'Delete'),
        ('TAB', 'KBArrowTab'), ('RMB', 'MouseRightButClick'), ('WHEEL', 'MouseScrollAllDir')]]

# modifier name -> icon base, where the modifier's own reference was not readable (container shared
# by several modifiers); the icon with that name exists and is the one the game shows.
ICON_FIX = {'Shield': 'SingleShield', 'Hypothermia': 'Hypotermia_Lvl1', 'HealthKill': 'HealthKill',
            'LowDMG_HeavyAttack': 'HeavyAttackDown_Lvl1', 'LowDMG_LightAttack': 'LightAttackDown_Lvl1'}
MK = struct.pack('<I', 0xb84fc8d1)

fg = {}
def arc(name):
    if name not in fg: fg[name] = forge.Forge(os.path.join(forge.GAME, name + '.forge'))
    return fg[name]
def read(a, fid):
    f = arc(a); e = [x for x in f.entries if x[1] == fid]
    if not e: raise SystemExit('missing %s %x' % (a, fid))
    return f.read(e[0])

lines = ['// Generated by research/game_files/gen_asset_table.py for For Honor build 70.737. Do not edit.',
         '// Where the overlay reads the game\'s own UI pictures from the install (nothing is shipped).', '#pragma once', '']
lines.append('enum { ' + ', '.join(u[0] for u in UI) + ', GA_COUNT };')
lines.append('struct GaEntry { const char *forge; uint64_t fid; const char *map; int w, h, fmt; };')
lines.append('static const GaEntry GA_UI[GA_COUNT] = {')
for u in UI:
    d = read(u[1], u[2])
    if u[3]:
        hit = [m for m in ui_tex.inline_maps(d) if m[0] == u[3]]
        if not hit: raise SystemExit('no inline %s' % u[3])
        lines.append('    { "%s", 0x%016xULL, "%s", 0, 0, 0 },   // %dx%d fmt %d' % (u[1], u[2], u[3], hit[0][3], hit[0][4], hit[0][2]))
    else:
        if len(d) < u[4] * u[5] or d[-1] != 0: raise SystemExit('bad blob %x' % u[2])
        lines.append('    { "%s", 0x%016xULL, nullptr, %d, %d, %d },' % (u[1], u[2], u[4], u[5], u[6]))
lines.append('};')

# modifier icons
specs = {}
for line in open(os.path.join(paths.DUMPS, 'ui_tex_catalog.txt')):
    f = line.rstrip('\n').split('\t')
    if f[3] == 'spec': specs.setdefault(int(f[4], 16), (f[0], f[5]))
byname = {v[1]: k for k, v in specs.items()}
s = open(os.path.join(paths.DATA, 'arcade_builder_data.js'), encoding='utf-8').read()
mods = [m for m in json.loads(s[s.index('{'):s.rindex('}') + 1])['modifiers'] if not m['internal']]
idx = {}
for a in ('gamedatapc_00', 'gamedatapc_01'):
    for e in arc(a).entries: idx[e[1]] = a
# the modifiers stored inside shared containers (found by mod_icons2.py; their first icon refs are their own)
CONTAINER = {'ChipDamage': 'ChipDmg', 'ShieldTimer': 'ShieldRegen', 'Injured': 'LowHealth', 'StumbleAttack': 'Stumble',
             'BleedAttack': 'Bleed', 'BleedingToDeath': 'Bleeding', 'RespawnUnbreakable': 'Respawn2',
             'HighDMG_LightAttack': 'LightAttackUp_Lvl1', 'HighDMG_HeavyAttack': 'HeavyAttackUp_Lvl1'}
rows = []
for m in mods:
    sid = None
    base = ICON_FIX.get(m['name']) or CONTAINER.get(m['name'])
    if base:
        sid = byname.get('UI_HUD_Adventure_Modifier_64x64_%s_MapSpec' % base)
    elif int(m['id']) in idx:     # the modifier's own file references its icons
        d = read(idx[int(m['id'])], int(m['id']))
        i = d.find(MK)
        while i >= 0:
            v = struct.unpack_from('<Q', d, i + 4)[0]
            n = specs.get(v, ('', ''))[1]
            if '64x64' in n and 'Lvl2' not in n and 'Lvl3' not in n: sid = v; break
            i = d.find(MK, i + 1)
    rows.append((m, sid))

lines.append('')
lines.append('struct GaIcon { uint64_t mod; int level; const char *forge; uint64_t fid; const char *map; };      // level 1-3: the picture has that many strokes; a modifier with level 1 only has the same for all')
lines.append('static const GaIcon GA_ICONS[] = {')
n = 0
for m, sid in rows:
    if sid is None:
        print('no icon:', m['name']); continue
    first = specs[sid][1]
    stem = first.replace('_Lvl1', '').replace('_MapSpec', '')
    for level in (1, 2, 3):
        s2 = sid if level == 1 else byname.get('%s_Lvl%d_MapSpec' % (stem, level))
        if s2 is None: continue
        a = idx.get(s2)
        if not a: raise SystemExit('spec file missing %x' % s2)
        hit = list(ui_tex.inline_maps(read(a, s2)))
        if len(hit) != 1: raise SystemExit('spec %x: %d maps' % (s2, len(hit)))
        lines.append('    { %sULL, %d, "%s", 0x%016xULL, "%s" },   // %s' % (m['id'], level, a, s2, hit[0][0], m['title']))
        n += 1
lines.append('};')

# the game's font files (whole TrueType files in gameassetpc_00_aa); checked by their name record
FONTS = [('GA_FONT_MEDIUM', 0x917d4f7be857fdbd, 'ITC Conduit for Ubisoft Medium'),
         ('GA_FONT_BLACK', 0x9fffa098d4e79f22, 'ITC Conduit for Ubisoft Black'),
         ('GA_FONT_EXTRALT', 0xa79c6c646dbdea4e, 'ITC Conduit for Ubisoft ExtraLt')]
lines.append('')
lines.append('enum { ' + ', '.join(f[0] for f in FONTS) + ', GA_FONT_COUNT };')
lines.append('struct GaFont { const char *forge; uint64_t fid; const char *name; };')
lines.append('static const GaFont GA_FONTS[GA_FONT_COUNT] = {')
for key, fid, name in FONTS:
    d = read('gameassetpc_00_aa', fid)
    if d[:4] != b'\x00\x01\x00\x00' or name.encode('utf-16-be') not in d:
        raise SystemExit('font %x is not %s' % (fid, name))
    lines.append('    { "gameassetpc_00_aa", 0x%016xULL, "%s" },   // %d bytes' % (fid, name, len(d)))
lines.append('};')
open(OUT, 'w', newline='\n').write('\n'.join(lines) + '\n')
print('wrote', OUT, len(UI), 'ui pieces,', n, 'icons')
