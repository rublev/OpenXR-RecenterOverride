// Copyright (c) 2025 rublev
#pragma once

namespace openxr_api_layer::utils::state {

    enum class CurrentAction { None = 0, StartOverride, IssueRecenter, WaitForRecenter, EndOverride };

    class OverridePosition {
      public:
        void Init();
        XrPosef& GetPose();

        XrSpace m_StageSpace{XR_NULL_HANDLE};

      private:
        XrPosef m_StageToLocal{xr::math::Pose::Identity()};
        XrPosef m_TargetPose{xr::math::Pose::Identity()};
    };

    struct OverrideState {
        bool m_OverrideActive{false};
        CurrentAction m_Action{CurrentAction::None};
        bool m_OverlayEnabled{true};
        bool m_OverlayActive{false};
        bool m_CaptureHmdPos{false};
        OverridePosition m_Target;
    };
} // namespace openxr_api_layer::utils::state

// Singleton accessor.
openxr_api_layer::utils::state::OverrideState* GetState();