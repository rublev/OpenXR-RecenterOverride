// Copyright (c) 2025 rublev
// All Rights Reserved


#pragma once

namespace openxr_api_layer {

    XrResult XRAPI_CALL xrGetInstanceProcAddr(XrInstance instance, const char* name, PFN_xrVoidFunction* function);
    XrResult XRAPI_CALL xrDestroyInstance(XrInstance instance);
    XrResult XRAPI_CALL xrCreateApiLayerInstance(const XrInstanceCreateInfo* instanceCreateInfo,
                                                 const struct XrApiLayerCreateInfo* apiLayerInfo,
                                                 XrInstance* instance);

} // namespace openxr_api_layer
