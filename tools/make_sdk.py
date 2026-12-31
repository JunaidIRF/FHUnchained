r"""make_sdk.py: puts the modding kit into the mod folder: FHUnchained\sdk = MODDING.md, fhu_api.h, LICENSE, template\ (a starter mod with build.bat) and
examples\ (the repo's examples\, each with the same build.bat). Run it after changing sdk\ or examples\."""
import os, shutil, sys
import paths
def make(out):
    if os.path.isdir(out):                       # only what this script made: a modder's own folders in sdk stay
        for d in ('template', 'examples'): shutil.rmtree(os.path.join(out, d), ignore_errors=True)
    os.makedirs(os.path.join(out, 'examples'), exist_ok=True)
    for f in ('MODDING.md', 'fhu_api.h', 'LICENSE'): shutil.copy2(os.path.join(paths.REPO, 'sdk', f), out)
    tpl = os.path.join(paths.REPO, 'sdk', 'template')
    bat = open(os.path.join(tpl, 'build.bat'), encoding='utf-8').read().replace('\r\n', '\n').replace('\n', '\r\n')
    def bat_to(d): open(os.path.join(d, 'build.bat'), 'w', encoding='utf-8', newline='').write(bat)
    os.makedirs(os.path.join(out, 'template')); shutil.copy2(os.path.join(tpl, 'mymod.c'), os.path.join(out, 'template')); bat_to(os.path.join(out, 'template'))
    n = 0
    for m in sorted(os.listdir(os.path.join(paths.REPO, 'examples'))):
        src = os.path.join(paths.REPO, 'examples', m)
        if not os.path.isdir(src): continue
        d = os.path.join(out, 'examples', m); os.makedirs(d); n += 1
        for f in os.listdir(src):
            if f.endswith(('.c', '.h', '.cpp', '.png')): shutil.copy2(os.path.join(src, f), d)
        bat_to(d)
    return n
if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(paths.MOD, 'sdk')
    print(make(out), 'examples ->', os.path.normpath(out))
