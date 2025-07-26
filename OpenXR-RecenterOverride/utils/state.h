// Copyright (c) 2025 rublev
#pragma once

namespace openxr_api_layer::utils::state {

    enum class CurrentAction { None = 0, StartOverride, IssueRecenter, WaitForRecenter, EndOverride };

    class OverridePosition {
      public:
        bool Init(XrTime time);
        void Reset();
        bool CaptureHmdPosition(XrTime time);
        bool SaveTargetPose(const XrTime time) const;
        bool LoadTargetPose(const XrTime time);
        bool ChangeTranslation(XrVector3f modification);
        bool ChangeRotation(float radian);
        
        XrPosef m_Pose{xr::math::Pose::Identity()};
        XrSpace m_StageSpace{XR_NULL_HANDLE};
        XrSpace m_ReferenceSpace{XR_NULL_HANDLE};

    private:
        bool GetStageToLocalSpace(const XrTime time, XrPosef& pose) const;

        bool m_Initialized{false};
        bool m_UpsideDown{false};
    };

    struct SharedState {
        bool m_OverrideActive{false};
        CurrentAction m_Action{CurrentAction::None};
        bool m_OverlayEnabled{true}; // TODO: add config key
        bool m_OverlayActive{false};
        OverridePosition m_Target;
        XrSpace m_ViewSpace{XR_NULL_HANDLE};
    };
} // namespace openxr_api_layer::utils::state

// Singleton accessor.
openxr_api_layer::utils::state::SharedState* GetState();