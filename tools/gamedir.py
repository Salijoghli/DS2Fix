"""The game folder for the offline tools: DS2_GAME, else found in the Steam libraries (as tools/findgame.ps1)."""
import os
import re
import sys

GAME = 'Darksiders II Deathinitive Edition'


def _steam():
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r'Software\Valve\Steam') as k:
            return os.path.normpath(winreg.QueryValueEx(k, 'SteamPath')[0])
    except OSError:
        return ''


def game_dir():
    if os.environ.get('DS2_GAME'):
        return os.environ['DS2_GAME']
    steam = _steam()
    libs = [steam] if steam else []
    vdf = os.path.join(steam, 'steamapps', 'libraryfolders.vdf')
    if steam and os.path.exists(vdf):
        text = open(vdf, encoding='utf-8', errors='replace').read()
        libs += [p.replace('\\\\', '\\') for p in re.findall(r'"path"\s+"([^"]+)"', text)]
    for lib in libs:
        g = os.path.join(lib, 'steamapps', 'common', GAME)
        if os.path.exists(os.path.join(g, 'Darksiders2.exe')):
            return g
    sys.exit('game folder not found (set DS2_GAME)')
