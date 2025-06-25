// Copyright (c) 2025 rublev
// All Rights Reserved


#pragma once

#include "framework/dispatch.gen.h"

namespace openxr_api_layer {

    const std::string LayerPrettyName = "OpenXR-RecenterOverride";
    const std::string LayerName = LAYER_NAME;
    const std::string VersionString = "Unreleased (0.0.0)";

    // Singleton accessor.
    OpenXrApi* GetInstance();

    // The handle of the dll
    extern HMODULE dllModule;

    // The path where the DLL is loaded from (eg: to load data files).
    extern std::filesystem::path dllHome;

    // The path that is writable (eg: to store logs).
    extern std::filesystem::path localAppData;

    extern const std::vector<std::string> blockedExtensions;
    extern const std::vector<std::string> implicitExtensions;

} // namespace openxr_api_layer
