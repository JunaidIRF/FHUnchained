r"""live_hitch.py [running] [seconds] [ms]: what the game does in its slow frames (fh_profile <seconds> <ms>), in a match alone. Prints how often and how regularly they
come (fh_console.log "~ frames") and the functions in them (research/ghidra/profile_names.py)."""
import os, re, subprocess, sys, time
from live_copy import *
nums = [int(a) for a in sys.argv[1:] if a.isdigit()]; secs, ms = (nums + [40, 30][len(nums):])[:2]
match(); pos = G.log_size(); run('fh_profile %d %d' % (secs, ms)); time.sleep(secs + 4)
for l in G.log_since(pos):
    if 'fh_profile' in l or '~ frames' in l: say('   ', l[:300])
print(subprocess.run([sys.executable, os.path.join(paths.REPO, 'research', 'ghidra', 'profile_names.py'), os.path.join(G.GAME, 'fh_profile.txt'), '45'], capture_output=True, text=True).stdout)
