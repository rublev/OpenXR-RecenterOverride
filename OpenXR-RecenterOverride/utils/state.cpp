// Copyright (c) 2025 rublev

#include "pch.h"

#include "state.h"

#include "layer.h"
#include "log.h"
#include "util.h"

using namespace openxr_api_layer;
using namespace log;
using namespace utils;
using namespace state;
using namespace general;

bool OverridePosition::Init() {
    // TODO: implement, reset members, initialize
    bool success{true};
    if (!GetConfig()->GetBool(Cfg::UpsideDown, m_UpsideDown)) {
        success = false;
    }
    return success;
}

bool OverridePosition::CaptureHmdPosition(XrTime time) {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION, nullptr};
    if (XR_SUCCEEDED(
            GetInstance()->xrLocateSpace(GetState()->m_ViewSpace, GetState()->m_ReferenceSpace, time, &location))) {
        if (xr::math::Pose::IsPoseValid(location.locationFlags)) {
            Log("captured hmd pose: %s\n", xr::ToString(location.pose).c_str());
            // project forward and right vector of view onto 'floor plane'
            const XrVector3f forward = GetForwardVector(location.pose.orientation, true);

            // calculate orientation parallel to floor
            location.pose.orientation = GetYawRotation(forward, 0.0, m_UpsideDown);

            GetState()->m_Target.GetPose() = location.pose;
            TraceLoggingWrite(g_traceProvider,
                              "CaptureHmdPosition",
                              TLArg(xr::ToString(GetState()->m_Target.GetPose()).c_str(), "Hmd Pose"));
            return true;
        }
        ErrorLog("pose of hmd in reference space not valid. locationFlags: %d\n", location.locationFlags);

    } else {
        ErrorLog("unable to locate local reference space in stage reference space\n");
    }
    return false;
}

XrPosef& OverridePosition::GetPose() {
    return m_TargetPose;
}

std::unique_ptr<SharedState> g_state = nullptr;

SharedState* GetState() {
    if (!g_state) {
        g_state = std::make_unique<SharedState>();
    }
    return g_state.get();
}
