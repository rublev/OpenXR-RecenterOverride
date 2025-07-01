// Copyright (c) 2025 rublev
#include "pch.h"

#include "outputs.h"
#include "log.h"
#include <playsoundapi.h>

#include "layer.h"
#include "resource.h"

using namespace openxr_api_layer;
using namespace log;
using namespace utils;
using namespace general;
using namespace state;

void KeyboardOutput::Init() {
    GetConfig()->GetShortcut(Cfg::KeyRecenter, m_RecenterShortcut);
}

void KeyboardOutput::SendRecenterCommand() const {
    if (CurrentAction::IssueRecenter == GetState()->m_Action) {
        std::vector<INPUT> inputs;
        std::vector<std::pair<unsigned, bool>> scanCodes;
        for (const int vKey : m_RecenterShortcut) {
            scanCodes.push_back(GetScanCode(vKey));
        }
        for (const auto& scanCode : scanCodes)
        {
            inputs.push_back(GenerateInput(scanCode, false));
        }
        for (auto it = scanCodes.rbegin(); it != scanCodes.rend(); ++it) {
            inputs.push_back(GenerateInput(*it, true));
        }

        if (inputs.size() != SendInput(static_cast<unsigned int>(inputs.size()), inputs.data(), sizeof(INPUT))) {
            ErrorLog("%s: unable to call SendInput: %s\n", __FUNCTION__, LastErrorMsg());
            GetAudioOut()->Execute(feedback::Event::Error);
        }
        GetState()->m_Action = CurrentAction::WaitForRecenter;
    }
}

std::pair<unsigned int, bool> KeyboardOutput::GetScanCode(const int vKey) const {
    bool extended = IsExtended(vKey);
    unsigned int scanCode = MapVirtualKey(vKey, MAPVK_VK_TO_VSC_EX);
    if (0 == scanCode) {
        ErrorLog("%s: unable to get scan code for virtual key: %d\n", __FUNCTION__, vKey);
    } else if (extended) {
        scanCode |= KF_EXTENDED;
    }
    if (CHAR name[1024]; GetKeyNameText(scanCode << 16, name, 128) > 0) {
        Log("pressing recenter key: %s\n", name);
    } else {
        ErrorLog("%s: error calling GetKeyNameText for vKey (%d), scanCode (%d): %s\n",
                 __FUNCTION__,
                 vKey,
                 scanCode,
                 LastErrorMsg());
    }
    return std::pair<unsigned int, bool>{scanCode, extended};
}

bool KeyboardOutput::IsExtended(const int vKey) {
    switch (vKey) {
    case VK_LEFT:
    case VK_UP:
    case VK_RIGHT:
    case VK_DOWN:
    case VK_RCONTROL:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_APPS:
    case VK_PRIOR:
    case VK_NEXT:
    case VK_END:
    case VK_HOME:
    case VK_INSERT:
    case VK_DELETE:
    case VK_DIVIDE:
    case VK_NUMLOCK:
        return true;
    default:
        return false;
    }
}

INPUT KeyboardOutput::GenerateInput(const std::pair<unsigned, bool>& scanCode, const bool keyUp) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wScan = scanCode.first;
    input.ki.dwFlags = KEYEVENTF_SCANCODE;
    if (scanCode.second) {
        input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }
    if (keyUp) {
        input.ki.dwFlags |= KEYEVENTF_KEYUP;
    }
    return input;
}

#include <playsoundapi.h>


namespace feedback {
    bool AudioOut::Init() {
        const bool success = GetConfig()->GetBool(Cfg::AudioEnabled, m_Enabled);
        Log("audible feedback %sabled\n", m_Enabled ? "en" : "dis");

        m_SoundResources[Event::Error] = WAV_ERROR;
        m_SoundResources[Event::Load] = WAV_LOADED;
        m_SoundResources[Event::Save] = WAV_SAVED;
        m_SoundResources[Event::Recenter] = WAV_RECENTER;
        m_SoundResources[Event::Captured] = WAV_CAPTURED;
        m_SoundResources[Event::Up] = WAV_UP;
        m_SoundResources[Event::Down] = WAV_DOWN;
        m_SoundResources[Event::Forward] = WAV_FORWARD;
        m_SoundResources[Event::Back] = WAV_BACK;
        m_SoundResources[Event::Left] = WAV_LEFT;
        m_SoundResources[Event::Right] = WAV_RIGHT;
        m_SoundResources[Event::RotLeft] = WAV_ROT_LEFT;
        m_SoundResources[Event::RotRight] = WAV_ROT_RIGHT;

        return success;
    }

    void AudioOut::Execute(const Event feedback) {
        if (!m_Enabled)
            return;
        if (const auto soundResource = m_SoundResources.find(feedback); m_SoundResources.end() != soundResource) {
            if (!PlaySound(nullptr, 0, 0) || !PlaySound(MAKEINTRESOURCE(soundResource->second),
                                                        openxr_api_layer::dllModule,
                                                        SND_RESOURCE | SND_ASYNC))

            {
                ErrorLog("%s: unable to play sound (%d : % d): %s\n",
                         __FUNCTION__,
                         soundResource->first,
                         soundResource->second,
                         LastErrorMsg().c_str());
            }
        } else {
            ErrorLog("%s: unknown feedback identifier: %d\n", __FUNCTION__, feedback);
        }
    }
} // namespace Feedback

std::unique_ptr<feedback::AudioOut> g_AudioOut = nullptr;

feedback::AudioOut* GetAudioOut() {
    if (!g_AudioOut) {
        g_AudioOut = std::make_unique<feedback::AudioOut>();
    }
    return g_AudioOut.get();
}
