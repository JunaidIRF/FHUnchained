r"""live_console.py: types the commands in the game (menu and a match) and reports every console line: nothing may be wider than 110."""
import time, fhlive as G
MENU = ['fh_help', 'fh_help fh_bots', 'fh_help fh_prop', 'fh_help fh_mods', 'fh_help fh_gear', 'fh_help fh_teleport', 'fh_help fh_move', 'fh_help fh_apollyon', 'fh_help fh_survival', 'fh_help fh_movetweak', 'fh_help fh_afkkick', 'fh_bots', 'fh_bots kinds Guardian', 'fh_prop', 'fh_help emote', 'fh_help fh_teamsize', 'fh_help nix', 'fh_nix', 'fh_maxplayers', 'fh_maxplayers x', 'fh_startdelay', 'fh_startdelay x', 'fh_teamsize', 'fh_teamsize 9 9', 'fh_humans', 'fh_humans x',
        'fh_soundlimits', 'fh_soundlimits x', 'fh_soundthreshold', 'fh_soundthreshold x', 'fh_soundducking', 'fh_soundducking x', 'fh_maxvoices', 'fh_maxvoices x', 'fh_arcade', 'fh_arcadecoop', 'fh_storycoop', 'fh_gamemode',
        'fh_mods', 'fh_mods add nix', 'fh_mods presets', 'fh_selfmods', 'fh_afkkick', 'fh_gear', 'fh_gear help', 'fh_gear warden', 'fh_gear nix 3', 'fh_gear max help', 'fh_looks', 'fh_looks nix', 'fh_oldmoves x', 'fh_npcmoves', 'fh_menuscene', 'fh_move',
        'fh_move fields', 'fh_move set', 'fh_move anim', 'fh_move replace', 'fh_move links', 'fh_move list', 'fh_movelog', 'fh_modlist', 'fh_emote', 'fh_teleport', 'fh_fighters', 'fh_consolekey', 'fh_console', 'fh_location', 'fh_devnames', 'fh_menu x', 'fh_overlay x']
MATCH = ['fh_fighters', 'fh_emote list', 'fh_emote nix', 'fh_teleport nix to me', 'fh_teleport', 'fh_mods list', 'fh_killfeed', 'fh_healonkill']
wide = 0
def run(cs):
    global wide
    for c in cs:
        try: out = G.cmd(c, 6)
        except TimeoutError: out = ['(no answer)']
        print('> ' + c)
        for l in out:
            if len(l) > 110: wide += 1
            print('   %s%s' % ('TOO WIDE ' if len(l) > 110 else '', l), flush=True)
G.start(); G.menu(); time.sleep(5); run(MENU)
G.match(); time.sleep(12); run(MATCH); G.stop()
print('lines too wide:', wide)
