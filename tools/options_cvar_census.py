#!/usr/bin/env python3
"""4.1896 The original Video and Sound options panels, CVar by CVar.

Every control on the 3.3.5a VideoOptionsResolutionPanel, VideoOptionsEffectsPanel and
AudioOptionsSoundPanel is listed with the CVar (or function) it drives, and with one of:

  wired    SetCVar/GetCVar reach a real client setting - the evidence is the code that applies it
  api      the panel drives it through its own function (SetScreenResolution, SetMultisampleFormat,
           SetTerrainMip, SetGamma), and the evidence is that function's binding
  removed  the control is taken off the panel (kRemovedControlsLua) because the platform has
           nothing for it to change; the reason is in that list

An entry counts only when its evidence pattern is found in the named file. The control and CVar
names are the 3.3.5a client's, written down from its options panels; the original Lua is the
user's client data and is not in this repository, so the list itself cannot be checked here.
The Interface panels are not listed: their CVars are read by FrameXML's own Lua or by the
existing bindings, and are measured by the interface census, not this one.

Exit status 1 when an entry's evidence is missing.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
API = 'src/addons/lua_system_api.cpp'
SNIP = 'include/addons/addon_lua_snippets.hpp'
APP = 'src/core/application.cpp'

# (panel, control, cvar, status, file, evidence regex)
ENTRIES = [
    ('Resolution', 'ResolutionDropDown', 'gxResolution', 'api', API, r'"SetScreenResolution",\s+lua_SetScreenResolution'),
    ('Resolution', 'RefreshDropDown', 'gxRefresh', 'removed', SNIP, r'"VideoOptionsResolutionPanelRefreshDropDown"'),
    ('Resolution', 'MultiSampleDropDown', 'gxMultisample', 'api', API, r'"SetMultisampleFormat",\s+lua_SetMultisampleFormat'),
    ('Resolution', 'Windowed', 'gxWindow', 'wired', API, r'\{"RestartGx"'),
    ('Resolution', 'Maximized', 'gxMaximize', 'removed', SNIP, r'"VideoOptionsResolutionPanelMaximized"'),
    ('Resolution', 'VerticalSync', 'gxVSync', 'wired', API, r'\{"gxvsync",\s+"vsync"\}'),
    ('Resolution', 'TripleBuffer', 'gxTripleBuffer', 'removed', SNIP, r'"VideoOptionsResolutionPanelTripleBuffer"'),
    ('Resolution', 'HardwareCursor', 'gxCursor', 'removed', SNIP, r'"VideoOptionsResolutionPanelHardwareCursor"'),
    ('Resolution', 'FixInputLag', 'gxFixLag', 'removed', SNIP, r'"VideoOptionsResolutionPanelFixInputLag"'),
    ('Resolution', 'DisableResize', 'windowResizeLock', 'removed', SNIP, r'"VideoOptionsResolutionPanelDisableResize"'),
    ('Resolution', 'UseUIScale', 'useUiScale', 'wired', API, r'key == "useuiscale"'),
    ('Resolution', 'UIScaleSlider', 'uiScale', 'wired', API, r'key == "uiscale"'),
    ('Resolution', 'GammaSlider', 'gamma', 'api', API, r'"SetGamma"'),
    ('Resolution', 'DesktopGamma', 'desktopGamma', 'removed', SNIP, r'"VideoOptionsResolutionPanelDesktopGamma"'),
    ('Effects', 'ViewDistance', 'farclip', 'wired', API, r'\{"farclip",\s+"viewdistance"\}'),
    ('Effects', 'EnvironmentDetail', 'environmentDetail', 'wired', API, r'key == "environmentdetail"'),
    ('Effects', 'ClutterDensity', 'groundEffectDensity', 'wired', API, r'\{"groundeffectdensity",\s+"groundclutter"'),
    ('Effects', 'ClutterRadius', 'groundEffectDist', 'wired', API, r'key == "groundeffectdist"'),
    ('Effects', 'TextureResolution', 'baseMip', 'removed', SNIP, r'"VideoOptionsEffectsPanelTextureResolution"'),
    ('Effects', 'TextureFiltering', 'textureFilteringMode', 'wired', API, r'key == "texturefilteringmode"'),
    ('Effects', 'TerrainDetail', 'terrainMipLevel', 'api', API, r'"SetTerrainMip",\s+lua_SetTerrainMip'),
    ('Effects', 'WeatherIntensity', 'weatherDensity', 'wired', API, r'key == "weatherdensity"'),
    ('Effects', 'SpellDetail', 'particleDensity', 'wired', API, r'key == "particledensity"'),
    ('Effects', 'ShadowQuality', 'extShadowQuality', 'wired', API, r'\{"extshadowquality",\s+"shadowquality"\}'),
    ('Effects', 'PlayerTexture', 'componentTextureLevel', 'removed', SNIP, r'"VideoOptionsEffectsPanelPlayerTexture"'),
    ('Effects', 'FullScreenGlow', 'ffxGlow', 'removed', SNIP, r'"VideoOptionsEffectsPanelFullScreenGlow"'),
    ('Effects', 'DeathEffect', 'ffxDeath', 'removed', SNIP, r'"VideoOptionsEffectsPanelDeathEffect"'),
    ('Effects', 'ProjectedTextures', 'projectedTextures', 'removed', SNIP, r'"VideoOptionsEffectsPanelProjectedTextures"'),
    ('Effects', 'SpecularLighting', 'specular', 'removed', SNIP, r'"VideoOptionsEffectsPanelSpecularLighting"'),
    ('Sound', 'EnableSound', 'Sound_EnableAllSound', 'wired', API, r'key == "sound_enableallsound"'),
    ('Sound', 'SoundEffects', 'Sound_EnableSFX', 'wired', API, r'soundCVar\("sound_enablesfx"'),
    ('Sound', 'Music', 'Sound_EnableMusic', 'wired', API, r'soundCVar\("sound_enablemusic"'),
    ('Sound', 'AmbientSounds', 'Sound_EnableAmbience', 'wired', API, r'soundCVar\("sound_enableambience"'),
    ('Sound', 'ErrorSpeech', 'Sound_EnableErrorSpeech', 'wired', API, r'soundCVar\("sound_enableerrorspeech"'),
    ('Sound', 'EmoteSounds', 'Sound_EnableEmoteSounds', 'removed', SNIP, r'"AudioOptionsSoundPanelEmoteSounds"'),
    ('Sound', 'PetSounds', 'Sound_EnablePetSounds', 'removed', SNIP, r'"AudioOptionsSoundPanelPetSounds"'),
    ('Sound', 'LoopMusic', 'Sound_ZoneMusicNoDelay', 'wired', API, r'key == "sound_zonemusicnodelay"'),
    ('Sound', 'SoundInBG', 'Sound_EnableSoundWhenGameIsInBG', 'wired', APP, r'Sound_EnableSoundWhenGameIsInBG'),
    ('Sound', 'Reverb', 'Sound_EnableReverb', 'removed', SNIP, r'"AudioOptionsSoundPanelReverb"'),
    ('Sound', 'HRTF', 'Sound_EnableSoftwareHRTF', 'removed', SNIP, r'"AudioOptionsSoundPanelHRTF"'),
    ('Sound', 'UseHardware', 'Sound_EnableHardware', 'removed', SNIP, r'"AudioOptionsSoundPanelUseHardware"'),
    ('Sound', 'EnableDSPs', 'Sound_EnableDSPEffects', 'removed', SNIP, r'"AudioOptionsSoundPanelEnableDSPs"'),
    ('Sound', 'HardwareDropDown', 'Sound_OutputDriverIndex', 'removed', SNIP, r'"AudioOptionsSoundPanelHardwareDropDown"'),
    ('Sound', 'SoundChannels', 'Sound_NumChannels', 'removed', SNIP, r'"AudioOptionsSoundPanelSoundChannels"'),
    ('Sound', 'SoundQuality', 'Sound_OutputQuality', 'removed', SNIP, r'"AudioOptionsSoundPanelSoundQuality"'),
    ('Sound', 'MasterVolume', 'Sound_MasterVolume', 'wired', API, r'key == "sound_mastervolume"'),
    ('Sound', 'SoundVolume', 'Sound_SFXVolume', 'wired', API, r'\{"sound_sfxvolume",\s+"effectsvolume"\}'),
    ('Sound', 'MusicVolume', 'Sound_MusicVolume', 'wired', API, r'key == "sound_musicvolume"'),
    ('Sound', 'AmbienceVolume', 'Sound_AmbienceVolume', 'wired', API, r'key == "sound_ambiencevolume"'),
]
CVAR_API = [r'\{"RegisterCVar",\s+lua_RegisterCVar\}', r'\{"GetCVarInfo",\s+lua_GetCVarInfo\}',
            r'\{"GetCVarDefault",\s+lua_GetCVarDefault\}', r'\{"GetCVarMin",\s+lua_GetCVarMin\}',
            r'\{"GetCVarMax",\s+lua_GetCVarMax\}', r'\{"GetCVarBool",\s+lua_GetCVarBool\}']


def main():
    texts = {}
    items, missing = [], 0
    for panel, control, cvar, status, rel, rx in ENTRIES:
        text = texts.setdefault(rel, (ROOT / rel).read_text(errors='replace'))
        ok = re.search(rx, text) is not None
        missing += not ok
        items.append({'panel': panel, 'control': control, 'cvar': cvar, 'status': status, 'evidence': rel if ok else None})
    api_text = texts.setdefault(API, (ROOT / API).read_text(errors='replace'))
    api_ok = [rx for rx in CVAR_API if re.search(rx, api_text)]
    report = {
        'tool': 'tools/options_cvar_census.py',
        'controls': len(items),
        'accounted': len(items) - missing,
        'byStatus': {s: sum(1 for i in items if i['status'] == s and i['evidence']) for s in ('wired', 'api', 'removed')},
        'cvarApi': f'{len(api_ok)}/{len(CVAR_API)}',
        'items': items,
        'liveTest': 'nothing here is tested on the console',
    }
    (ROOT / 'tools/tests/fixtures' / 'OPTIONS_CVAR_CENSUS_REPORT.json').write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({k: report[k] for k in ('controls', 'accounted', 'byStatus', 'cvarApi')}))
    for i in items:
        if not i['evidence']:
            print('MISSING', i['panel'], i['control'], i['cvar'])
    return 1 if missing or len(api_ok) != len(CVAR_API) else 0


if __name__ == '__main__':
    sys.exit(main())
