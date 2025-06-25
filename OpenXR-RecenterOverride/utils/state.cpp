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
using namespace xr::math;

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
            GetAudioOut()->Execute(feedback::Event::Captured);
            return true;
        }
        ErrorLog("pose of hmd in reference space not valid. locationFlags: %d\n", location.locationFlags);
    } else {
        ErrorLog("unable to locate view space in local reference space\n");
    }
    GetAudioOut()->Execute(feedback::Event::Error);
    return false;
}

bool OverridePosition::ChangeTranslation(XrVector3f modification) {
    TraceLoggingWrite(g_traceProvider,
                      "ChangeTranslation",
                      TLArg(modification.z, "Fwd Modification"),
                      TLArg(-modification.y, "Down Modification"),
                      TLArg(-modification.x, "Right Modification"));

    XrPosef adjustment{{Quaternion::Identity()}, modification};
    if (m_UpsideDown) {
        adjustment.position.y = -adjustment.position.y;
    }
    m_TargetPose = Pose::Multiply(adjustment, m_TargetPose);
    TraceLoggingWrite(
        g_traceProvider, "ChangeTranslation", TLArg(xr::ToString(this->m_TargetPose).c_str(), "Target"));
    return true;
}

bool OverridePosition::ChangeRotation(float radian) {
    TraceLoggingWrite(g_traceProvider, "ChangeRotation", TLArg(radian, "Radian"));
    XrPosef adjustment{Pose::Identity()};
    const float direction = radian * (m_UpsideDown ? -1.0f : 1.0f);
    StoreXrQuaternion(&adjustment.orientation, DirectX::XMQuaternionRotationRollPitchYaw(0.0f, direction, 0.0f));
    
   m_TargetPose = Pose::Multiply(adjustment, m_TargetPose);
    TraceLoggingWrite(
        g_traceProvider, "ChangeRotation", TLArg(direction, "Direction"), TLArg(xr::ToString(this->m_TargetPose).c_str(), "Target"));
    return true;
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
