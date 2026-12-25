"""Replay PS4 menu port ownership followed by miniaudio device initialization."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
menu = (root / 'src/ui/game_select_screen.cpp').read_text()
menu = menu[menu.index('class MenuSound {'):menu.index('\n} // namespace\nbool GameSelectScreen::choose')]
test = r'''
#include <thread>
#include <atomic>
#include <chrono>
#include <fstream>
#include <cassert>
#include <algorithm>
#include <vector>
#include <cstring>
#include <iostream>
#include <cstdint>
#include "platform/ps4/ps4_platform.hpp"
#include "miniaudio.h"
#include <orbis/_types/errors.h>

#include <orbis/_types/audio_out.h>
constexpr int ORBIS_USER_SERVICE_USER_ID_SYSTEM=255;
int initCode=0, inits=0, opened=0, drained=0, closed=0, format=0, gameWrites=0;
int menuWrites=0;
bool failMenu=false;
int sceAudioOutInit() { ++inits;return initCode; }
int sceAudioOutOpen(int user,int type,int index,int frames,int rate,int fmt) {
    assert(!format && user==255 && !type && !index && frames==256 && rate==48000);
    if(failMenu && fmt==1)return -1;
    format=fmt;
    ++opened;
    return 12;
}
int sceAudioOutOutput(int port,const void* src) {
    assert(port==12 && format);
    if(!src)++drained;
    else if(format==1) {
        auto* grain=static_cast<const int16_t*>(src);
        for(int i=0;i<256;++i)assert(grain[2*i]==grain[2*i+1]);
        ++menuWrites;
    } else {
        assert(format==4);
        ++gameWrites;
    }
    return 0;
}
int sceAudioOutClose(int port) {
    assert(port==12 && format && drained==closed+1);
    format=0;
    ++closed;
    return 0;
}
void ma_channel_map_init_standard(ma_standard_channel_map,ma_channel*,size_t,ma_uint32) {}
namespace wowee::platform::ps4 {
void registerCrashReportingThread(const char*) {}
void reportBootStage(const char*) {}
}
#include "platform/ps4/audio_backend_ps4.cpp"
namespace wowee::core {
std::string resolveRelativeAssetPath(const std::string& path) {return path;}
}
namespace wowee::ui {
''' + menu + r'''
}
int main(int argc,char** argv) {
    assert(argc==2);
    using wowee::ui::MenuSound;
    std::string mode=argv[1];
    ma_backend_callbacks cb{};
    wowee::platform::ps4::miniaudioBackendCallbacks(cb);
    if(mode=="already")initCode=static_cast<int32_t>(0x8026000eU);
    if(mode=="retry")initCode=static_cast<int32_t>(0x8026000cU);
    failMenu=mode=="port-failure";
    if(mode!="direct") {
        {
            MenuSound menu;
            menu.play(MenuSound::Press);
        }
        assert(format==0 && opened==closed && inits==1);
        if(mode=="retry" || failMenu)assert(!opened);
        else assert(menuWrites==28);
    }
    if(mode=="retry") {
        assert(cb.onContextInit(nullptr,nullptr,&cb)==MA_FAILED_TO_INIT_BACKEND);
        assert(inits==2 && !opened);
        initCode=0;
    }
    for(int i=0;i<2;++i) {
        assert(cb.onContextInit(nullptr,nullptr,&cb)==MA_SUCCESS);
        ma_device_config config{};
        config.deviceType=ma_device_type_playback;
        ma_device_descriptor desc{};
        assert(cb.onDeviceInit(nullptr,&config,&desc,nullptr)==MA_SUCCESS);
        assert(desc.format==ma_format_f32 && desc.channels==2 && desc.sampleRate==48000);
        assert(cb.onDeviceStart(nullptr)==MA_SUCCESS);
        float grain[512]{};
        ma_uint32 wrote=0;
        assert(cb.onDeviceWrite(nullptr,grain,256,&wrote)==MA_SUCCESS && wrote==256);
        assert(cb.onDeviceStop(nullptr)==MA_SUCCESS);
        assert(cb.onDeviceUninit(nullptr)==MA_SUCCESS);
        assert(cb.onContextUninit(nullptr)==MA_SUCCESS);
    }
    assert(gameWrites==2 && opened==closed && opened==drained && !format);
    assert(inits==(mode=="retry"?3:1));
    std::cout<<"PASS audio handoff "<<mode<<"\n";
}
'''

with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    (tmp / 'orbis/_types').mkdir(parents=True)
    for header in ['AudioOut.h', 'UserService.h']:
        (tmp / 'orbis' / header).touch()
    errors = tmp / 'orbis/_types/errors.h'
    sdk = os.environ.get('OO_PS4_TOOLCHAIN')
    formats = tmp / 'orbis/_types/audio_out.h'
    if sdk:
        formats.write_bytes((Path(sdk) / 'include/orbis/_types/audio_out.h').read_bytes())
        errors.write_bytes((Path(sdk) / 'include/orbis/_types/errors.h').read_bytes())
    else:
        formats.write_text('#pragma once\nconstexpr int ORBIS_AUDIO_OUT_PORT_TYPE_MAIN=0, '
                           'ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO=1, '
                           'ORBIS_AUDIO_OUT_PARAM_FORMAT_FLOAT_STEREO=4;\n')
        errors.write_text('#define ORBIS_AUDIO_OUT_ERROR_ALREADY_INIT 0x8026000Eu\n')
    (tmp / 'test.cpp').write_text(test)
    subprocess.run([os.environ.get('CXX','c++'), '-std=c++20', '-O0', '-pthread',
                    '-I'+str(tmp), '-Iinclude', '-Isrc', '-Iextern', str(tmp / 'test.cpp'),
                    'src/core/logger.cpp', '-o', str(tmp / 'test')], cwd=root, check=True)
    for scenario in ['normal', 'already', 'retry', 'port-failure', 'direct']:
        subprocess.run([str(tmp / 'test'), scenario], cwd=root, check=True, timeout=10)
