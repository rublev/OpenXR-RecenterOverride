// Copyright (c) 2025 rublev
// All Rights Reserved


#pragma once

#include "general.h"
#include "config.h"

namespace openxr_api_layer::utils::inputs {

    namespace Hands {
        constexpr uint32_t Left = 0;
        constexpr uint32_t Right = 1;
        constexpr uint32_t Count = 2;
    }; // namespace Hands

    // Input methods to use.
    enum class InputMethod {
        // Use the motion controller position and aim.
        MotionControllerSpatial = (1 << 0),

        // Use the motion controller buttons.
        MotionControllerButtons = (1 << 1),

        // Use the motion controller haptics.
        MotionControllerHaptics = (1 << 2),
    };
    DEFINE_ENUM_FLAG_OPERATORS(InputMethod);

    // Common denominator of what is supported on all controllers.
    enum class MotionControllerButton {
        Select = 0,
        Menu,
        Squeeze,
        ThumbstickClick,
    };

    // A container for user session data.
    // This class is meant to be extended by a caller before use with IInputFramework::setSessionData() and
    // IInputFramework::getSessionData().
    struct IInputSessionData {
        virtual ~IInputSessionData() = default;
    };

    // A collection of hooks and utilities to perform inputs in the layer.
    struct IInputFramework {
        virtual ~IInputFramework() = default;

        virtual XrSession getSessionHandle() const = 0;

        virtual void setSessionData(std::unique_ptr<IInputSessionData> sessionData) = 0;
        virtual IInputSessionData* getSessionDataPtr() const = 0;

        virtual void blockApplicationInput(bool blocked) = 0;

        // Can only be called if the MotionControllerSpatial input method was requested.
        virtual XrSpaceLocationFlags locateMotionController(uint32_t side, XrSpace baseSpace, XrPosef& pose) const = 0;
        virtual XrSpace getMotionControllerSpace(uint32_t side) const = 0;

        // Can only be called if the MotionControllerButtons input method was requested.
        virtual bool getMotionControllerButtonState(uint32_t side, MotionControllerButton button) const = 0;
        virtual XrVector2f getMotionControllerThumbstickState(uint32_t side) const = 0;

        // Can only be called if the MotionControllerHaptics input method was requested.
        virtual void pulseMotionControllerHaptics(uint32_t side, float strength) const = 0;

        template <typename SessionData>
        typename SessionData* getSessionData() const {
            return reinterpret_cast<SessionData*>(getSessionDataPtr());
        }
    };

    // A factory to create input frameworks for each session.
    struct IInputFrameworkFactory {
        virtual ~IInputFrameworkFactory() = default;

        // Must be called after chaining to the upstream xrGetInstanceProcAddr() implementation.
        virtual void xrGetInstanceProcAddr_post(XrInstance instance,
                                                const char* name,
                                                PFN_xrVoidFunction* function) = 0;

        virtual IInputFramework* getInputFramework(XrSession session) = 0;
    };

    std::shared_ptr<IInputFrameworkFactory> createInputFrameworkFactory(const XrInstanceCreateInfo& info,
                                                                        XrInstance instance,
                                                                        PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr,
                                                                        InputMethod methods);

    struct OverrideState {
        bool m_OverrideActive{false};
        bool m_OverlayEnabled{true};
        bool m_OverlayActive{false};
        bool m_CaptureHmdPos{false}; 
        XrPosef m_StageToLocal{xr::math::Pose::Identity()};
        XrPosef m_TargetPos{xr::math::Pose::Identity()};
    };

    class KeyboardInput {
      public:
        bool Init();
        bool GetKeyState(Cfg key, bool& isRepeat);

      private:
        bool UpdateKeyState(const std::set<int>& vkKeySet, const std::set<int>& vkExclusionSet, bool& isRepeat);

        std::map<Cfg, std::pair<std::set<int>, std::set<int>>> m_ShortCuts;
        std::map<std::set<int>, std::pair<bool, std::chrono::steady_clock::time_point>> m_KeyStates;
        const std::chrono::milliseconds m_KeyRepeatDelay = 300ms;
    };

    class InputHandler {
      private:
        enum class Direction { Fwd, Back, Up, Down, Left, Right, RotRight, RotLeft };

      public:
        explicit InputHandler(const std::string& application, OverrideState* state) : m_Application(application), m_State(state){};
        bool Init();
        void HandleKeyboardInput(XrTime time);
        void ToggleActive() const;
        void CaptureHmdPos() const;
        void ToggleOverlay() const;
        void ChangePos(Direction dir) const;
        void ReloadConfig() const;
        void SaveConfig(XrTime time, bool forApp) const;

         

      private:
        std::string m_Application;
        OverrideState* m_State;
        KeyboardInput m_Input;
    };

} // namespace openxr_api_layer::utils::inputs
