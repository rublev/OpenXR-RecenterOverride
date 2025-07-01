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

bool OverridePosition ::Init(XrTime time) {
    bool success{true};
    if (m_Initialized)
        return success;
    m_Pose = Pose::Identity();
    if (!GetConfig()->GetBool(Cfg::UpsideDown, m_UpsideDown)) {
        success = false;
    }
    if (!LoadTargetPose(time)) {
        success = false;
    }
    m_Initialized = true;
    return success;
}

void OverridePosition ::Reset() {
    m_Initialized = false;
}

bool OverridePosition::CaptureHmdPosition(XrTime time) {
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION, nullptr};
    if (XR_SUCCEEDED(
            GetInstance()->xrLocateSpace(GetState()->m_ViewSpace, m_ReferenceSpace, time, &location))) {
        if (xr::math::Pose::IsPoseValid(location.locationFlags)) {
            Log("captured hmd pose: %s\n", xr::ToString(location.pose).c_str());
            // project forward and right vector of view onto 'floor plane'
            const XrVector3f forward = GetForwardVector(location.pose.orientation, true);

            // calculate orientation parallel to floor
            location.pose.orientation = GetYawRotation(forward, 0.0, m_UpsideDown);

            m_Pose = location.pose;
            TraceLoggingWrite(g_traceProvider,
                              "CaptureHmdPosition",
                              TLArg(xr::ToString(m_Pose).c_str(), "Hmd Pose"));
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

bool OverridePosition::SaveTargetPose(const XrTime time) const {
    XrPosef stageToLocal{Pose::Identity()};
    if (!GetStageToLocalSpace(time, stageToLocal)) {
        ErrorLog("%s: unable to determine local to stage pose\n", __FUNCTION__);
        return false;
    }
    const XrPosef refPosInStageSpace = Pose::Multiply(m_Pose, Pose::Invert(stageToLocal));

    GetConfig()->SetValue(Cfg::PosX, refPosInStageSpace.position.x);
    GetConfig()->SetValue(Cfg::PosY, refPosInStageSpace.position.y);
    GetConfig()->SetValue(Cfg::PosZ, refPosInStageSpace.position.z);
    GetConfig()->SetValue(Cfg::PosA, refPosInStageSpace.orientation.w);
    GetConfig()->SetValue(Cfg::PosB, refPosInStageSpace.orientation.x);
    GetConfig()->SetValue(Cfg::PosC, refPosInStageSpace.orientation.y);
    GetConfig()->SetValue(Cfg::PosD, refPosInStageSpace.orientation.z);
    return true;
}

bool OverridePosition::LoadTargetPose(const XrTime time) {
    bool success = true;
    XrPosef stageToLocal{Pose::Identity()};
    if (success && !GetStageToLocalSpace(time, stageToLocal)) {
        ErrorLog("%s: unable to determine local to stage pose\n", __FUNCTION__);
        return false;
    }

    XrPosef refPose;
    auto ReadValue = [&success](Cfg key, float& value) {
        if (!GetConfig()->GetFloat(key, value)) {
            success = false;
        }
    };
    ReadValue(Cfg::PosX, refPose.position.x);
    ReadValue(Cfg::PosY, refPose.position.y);
    ReadValue(Cfg::PosZ, refPose.position.z);
    ReadValue(Cfg::PosA, refPose.orientation.w);
    ReadValue(Cfg::PosB, refPose.orientation.x);
    ReadValue(Cfg::PosC, refPose.orientation.y);
    ReadValue(Cfg::PosD, refPose.orientation.z);
    if (success && !Quaternion::IsNormalized(refPose.orientation)) {
        Log("rotation values are invalid (%s) in config file, using default target pose instead\n",
            xr::ToString(refPose).c_str());
        refPose = Pose::Identity();
        success = false;
    }
    if (success)
        Log("target pose successfully loaded from config file\n");
    TraceLoggingWrite(g_traceProvider, "LoadReferencePose", TLArg(xr::ToString(refPose).c_str(), "LoadedPose"));
    Log("loading of target pose from config file is disabled. Defaulting to identity pose\n");
    refPose = Pose::Identity();
    m_Pose = Pose::Multiply(refPose, stageToLocal);
    Log("target pose set: %s\n", xr::ToString(m_Pose).c_str());
    TraceLoggingWrite(g_traceProvider, "LoadReferencePose", TLArg(xr::ToString(m_Pose).c_str(), "TargetPose"));

    return success;
}

bool OverridePosition::ChangeTranslation(XrVector3f modification) {
    TraceLoggingWrite(g_traceProvider,
                      "ChangeTranslation",
                      TLArg(modification.z, "Fwd Modification"),
                      TLArg(-modification.y, "Down Modification"),
                      TLArg(-modification.x, "Right Modification"));

    XrPosef adjustment{{Quaternion::Identity()}, modification};
    m_Pose = Pose::Multiply(adjustment, m_Pose);
    TraceLoggingWrite(
        g_traceProvider, "ChangeTranslation", TLArg(xr::ToString(this->m_Pose).c_str(), "Target"));
    return true;
}

bool OverridePosition::ChangeRotation(float radian) {
    TraceLoggingWrite(g_traceProvider, "ChangeRotation", TLArg(radian, "Radian"));
    XrPosef adjustment{Pose::Identity()};
    const float direction = radian * (m_UpsideDown ? -1.0f : 1.0f);
    StoreXrQuaternion(&adjustment.orientation, DirectX::XMQuaternionRotationRollPitchYaw(0.0f, direction, 0.0f));
    
   m_Pose = Pose::Multiply(adjustment, m_Pose);
    TraceLoggingWrite(
        g_traceProvider, "ChangeRotation", TLArg(direction, "Direction"), TLArg(xr::ToString(this->m_Pose).c_str(), "Target"));
    return true;
}

bool OverridePosition:: GetStageToLocalSpace(const XrTime time, XrPosef& pose) const {
    if (m_StageSpace == XR_NULL_HANDLE) {
        ErrorLog("%s: stage space not initialized\n", __FUNCTION__);
        GetAudioOut()->Execute(feedback::Event::Error);
        return false;
    }

    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION, nullptr};
    if (XR_SUCCEEDED(GetInstance()->xrLocateSpace(m_StageSpace, m_ReferenceSpace, time, &location))) {
        if (Pose::IsPoseValid(location.locationFlags)) {
            Log("local space to stage space: %s\n", xr::ToString(location.pose).c_str());
            pose = location.pose;
            TraceLoggingWrite(
                g_traceProvider, "LocateLocalInStageSpace", TLArg(xr::ToString(pose).c_str(), "StageToLocalPose"));
            return true;
        }
        ErrorLog("pose of local space in stage space not valid. locationFlags: %d\n", location.locationFlags);
    } else {
        ErrorLog("unable to locate local reference space in stage reference space\n");
    }
    return false;
}

std::unique_ptr<SharedState> g_state = nullptr;

SharedState* GetState() {
    if (!g_state) {
        g_state = std::make_unique<SharedState>();
    }
    return g_state.get();
}
