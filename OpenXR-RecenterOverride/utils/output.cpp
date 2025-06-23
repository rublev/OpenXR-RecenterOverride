// Copyright (c) 2025 rublev
#include "pch.h"

#include "outputs.h"
#include "log.h"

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
