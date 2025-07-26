// Copyright (c) 2025 rublev
// All Rights Reserved


#pragma once

// Uncomment below the graphics frameworks used by the layer.

#define XR_USE_GRAPHICS_API_D3D11
// #define XR_USE_GRAPHICS_API_D3D12

// Standard library.
#include <algorithm>
#include <cstdarg>
#include <ctime>
#include <deque>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <memory>
#include <optional>
#include <memory>
#include <map>
#include <set>

#define _USE_MATH_DEFINES
#include <cmath>

using namespace std::chrono_literals;

// Windows header files.
#define WIN32_LEAN_AND_MEAN             // Exclude rarely-used stuff from Windows headers
#include <windows.h>
#include <io.h>
#include <unknwn.h>
#include <wrl.h>
#include <wil/resource.h>
#include <traceloggingactivity.h>
#include <traceloggingprovider.h>

using Microsoft::WRL::ComPtr;

#pragma comment(lib, "winmm.lib")

// Graphics APIs.
#include <dxgiformat.h>
#ifdef XR_USE_GRAPHICS_API_D3D11
#include <d3d11_4.h>
#endif
#ifdef XR_USE_GRAPHICS_API_D3D12
#include <d3d12.h>
#endif
#include <d3dcompiler.h>

// OpenXR + Windows-specific definitions.
#define XR_NO_PROTOTYPES
#define XR_USE_PLATFORM_WIN32
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

// OpenXR loader interfaces.
#include <loader_interfaces.h>

// OpenXR/DirectX utilities.
#include <XrError.h>
#include <XrMath.h>
#include <XrSide.h>
#include <XrStereoView.h>
#include <XrToString.h>
#include <DirectXCollision.h>
#include <DirectXTex.h>

// FMT formatter.
#include <fmt/format.h>

#if defined(XR_USE_GRAPHICS_API_D3D11) || defined(XR_USE_GRAPHICS_API_D3D12)
// Utilities framework.
#include <utils/graphics.h>
#endif

#include <utils/inputs.h>
#include <utils/outputs.h>
#include <utils/state.h>

// Helpers for ComPtr manipulation.

template <typename T>
inline T* get(const ComPtr<T>& object) {
    return object.Get();
}

template <typename T>
inline T** set(ComPtr<T>& object) {
    return object.ReleaseAndGetAddressOf();
}