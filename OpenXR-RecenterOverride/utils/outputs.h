#pragma once

// Copyright (c) 2025 rublev
#include "general.h"

class KeyboardOutput {
public:
    explicit KeyboardOutput(openxr_api_layer::utils::general::OverrideState* state,
                            openxr_api_layer::utils::inputs::InputHandler* input)
        : m_State(state), m_Input(input){};
    void Init();
    void SendRecenterCommand() const;
private:
    [[nodiscard]] std::pair<unsigned int, bool> GetScanCode(int vKey) const;
    static bool IsExtended(int vKey);
    static INPUT GenerateInput(const std::pair<unsigned, bool>& scanCode, bool keyUp);

    openxr_api_layer::utils::general::OverrideState* m_State;
    openxr_api_layer::utils::inputs::InputHandler* m_Input;
    std::set<int> m_RecenterShortcut{};
    int recenterIssued{0};
};