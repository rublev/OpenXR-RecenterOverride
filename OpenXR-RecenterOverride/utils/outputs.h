#pragma once

// Copyright (c) 2025 rublev
#include "general.h"

class KeyboardOutput {
public:
    void Init();
    void SendRecenterCommand() const;
private:
    [[nodiscard]] std::pair<unsigned int, bool> GetScanCode(int vKey) const;
    static bool IsExtended(int vKey);
    static INPUT GenerateInput(const std::pair<unsigned, bool>& scanCode, bool keyUp);
    
    std::set<int> m_RecenterShortcut{};
    int recenterIssued{0};
};