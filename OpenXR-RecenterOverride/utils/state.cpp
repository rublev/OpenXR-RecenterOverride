// Copyright (c) 2025 rublev

#include "pch.h"

#include "state.h"
using namespace openxr_api_layer::utils::state;

void OverridePosition::Init() {
    // TODO: implement
}

XrPosef& OverridePosition::GetPose() {
    return m_TargetPose;
}

std::unique_ptr<OverrideState> g_state = nullptr;

OverrideState* GetState() {
    if (!g_state) {
        g_state = std::make_unique<OverrideState>();
    }
    return g_state.get();
}
