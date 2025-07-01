// Copyright (c) 2025 rublev
// All Rights Reserved


#include "pch.h"

#include "log.h"
#include "inputs.h"

namespace xr {

    using namespace openxr_api_layer::utils::inputs;

    static inline std::string ToString(MotionControllerButton button) {
        switch (button) {
        case MotionControllerButton::Select:
            return "Select";
        case MotionControllerButton::Menu:
            return "Menu";
        case MotionControllerButton::Squeeze:
            return "Squeeze";
        case MotionControllerButton::ThumbstickClick:
            return "ThumbstickClick";
        };

        return "";
    }

} // namespace xr

namespace {

    using namespace openxr_api_layer::log;
    using namespace openxr_api_layer::utils;
    using namespace general;
    using namespace state;
    using namespace inputs;
    using namespace feedback;
    using namespace xr::math;

    struct FrameworkActions {
        XrActionSet actionSet{XR_NULL_HANDLE};
        XrAction aimAction{XR_NULL_HANDLE};
        XrAction selectAction{XR_NULL_HANDLE};
        XrAction menuAction{XR_NULL_HANDLE};
        XrAction squeezeAction{XR_NULL_HANDLE};
        XrAction thumbstickClickAction{XR_NULL_HANDLE};
        XrAction thumbstickPositionAction{XR_NULL_HANDLE};
        XrAction hapticAction{XR_NULL_HANDLE};
        bool isOpenComposite{false};
    };

    struct ForwardDispatch {
        PFN_xrWaitFrame xrWaitFrame{nullptr};
        PFN_xrBeginFrame xrBeginFrame{nullptr};
        PFN_xrAttachSessionActionSets xrAttachSessionActionSets{nullptr};
        PFN_xrSyncActions xrSyncActions{nullptr};
    };

    struct InputFramework : IInputFramework {
        InputFramework(const XrInstanceCreateInfo& instanceInfo,
                       XrInstance instance,
                       PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr_,
                       const XrSessionCreateInfo& sessionInfo,
                       XrSession session,
                       const FrameworkActions& frameworkActions,
                       PFN_xrSuggestInteractionProfileBindings xrSuggestInteractionProfileBindings_,
                       const ForwardDispatch& forwardDispatch,
                       InputMethod methods)
            : m_instance(instance), xrGetInstanceProcAddr(xrGetInstanceProcAddr_), m_session(session),
              m_frameworkActions(frameworkActions),
              xrSuggestInteractionProfileBindings(xrSuggestInteractionProfileBindings_),
              m_forwardDispatch(forwardDispatch) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(
                local, "InputFramework_Create", TLXArg(session, "Session"), TLArg((int)methods, "InputMethods"));

            CHECK_XRCMD(
                xrGetInstanceProcAddr(instance, "xrPollEvent", reinterpret_cast<PFN_xrVoidFunction*>(&xrPollEvent)));
            CHECK_XRCMD(xrGetInstanceProcAddr(instance,
                                              "xrGetCurrentInteractionProfile",
                                              reinterpret_cast<PFN_xrVoidFunction*>(&xrGetCurrentInteractionProfile)));
            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrLocateSpace", reinterpret_cast<PFN_xrVoidFunction*>(&xrLocateSpace)));
            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrGetActionStateBoolean", reinterpret_cast<PFN_xrVoidFunction*>(&xrGetActionStateBoolean)));
            CHECK_XRCMD(xrGetInstanceProcAddr(instance,
                                              "xrGetActionStateVector2f",
                                              reinterpret_cast<PFN_xrVoidFunction*>(&xrGetActionStateVector2f)));
            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrApplyHapticFeedback", reinterpret_cast<PFN_xrVoidFunction*>(&xrApplyHapticFeedback)));
            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrStringToPath", reinterpret_cast<PFN_xrVoidFunction*>(&xrStringToPath)));
            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrPathToString", reinterpret_cast<PFN_xrVoidFunction*>(&xrPathToString)));

            CHECK_XRCMD(xrStringToPath(m_instance, "/user/hand/left", &m_sidePath[Hands::Left]));
            CHECK_XRCMD(xrStringToPath(m_instance, "/user/hand/right", &m_sidePath[Hands::Right]));

            // Create the necessary action spaces for motion controller tracking.
            if (m_frameworkActions.aimAction != XR_NULL_HANDLE) {
                PFN_xrCreateActionSpace xrCreateActionSpace;
                CHECK_XRCMD(xrGetInstanceProcAddr(
                    instance, "xrCreateActionSpace", reinterpret_cast<PFN_xrVoidFunction*>(&xrCreateActionSpace)));

                XrActionSpaceCreateInfo actionSpaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
                actionSpaceInfo.action = m_frameworkActions.aimAction;
                actionSpaceInfo.poseInActionSpace = Pose::Identity();
                actionSpaceInfo.subactionPath = m_sidePath[Hands::Left];
                CHECK_XRCMD(xrCreateActionSpace(m_session, &actionSpaceInfo, &m_aimActionSpace[Hands::Left]));
                actionSpaceInfo.subactionPath = m_sidePath[Hands::Right];
                CHECK_XRCMD(xrCreateActionSpace(m_session, &actionSpaceInfo, &m_aimActionSpace[Hands::Right]));
            }

            TraceLoggingWriteStop(local, "InputFramework_Create", TLPArg(this, "InputFramework"));
        }

        ~InputFramework() override {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFramework_Destroy", TLXArg(m_session, "Session"));

            PFN_xrDestroySpace xrDestroySpace;
            if (XR_SUCCEEDED(xrGetInstanceProcAddr(
                    m_instance, "xrDestroySpace", reinterpret_cast<PFN_xrVoidFunction*>(&xrDestroySpace)))) {
                for (uint32_t side = 0; side < Hands::Count; side++) {
                    if (m_aimActionSpace[side] != XR_NULL_HANDLE) {
                        xrDestroySpace(m_aimActionSpace[side]);
                    }
                }
            }

            TraceLoggingWriteStop(local, "InputFramework_Destroy");
        }

        XrSession getSessionHandle() const override {
            return m_session;
        }

        void setSessionData(std::unique_ptr<IInputSessionData> sessionData) override {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local,
                                   "InputFramework_SetSessionData",
                                   TLXArg(m_session, "Session"),
                                   TLPArg(sessionData.get(), "SessionData"));

            m_sessionData = std::move(sessionData);

            TraceLoggingWriteStop(local, "InputFramework_SetSessionData");
        }

        IInputSessionData* getSessionDataPtr() const override {
            return m_sessionData.get();
        }

        void blockApplicationInput(bool blocked) override {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(
                local, "InputFramework_BlockApplicationInput", TLXArg(m_session, "Session"), TLArg(blocked, "Blocked"));

            m_blockApplicationInputs = blocked;

            TraceLoggingWriteStop(local, "InputFramework_BlockApplicationInput");
        }

        XrSpaceLocationFlags locateMotionController(uint32_t side, XrSpace baseSpace, XrPosef& pose) const {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(
                local, "InputFramework_LocateMotionController", TLXArg(m_session, "Session"), TLArg(side, "Side"));

            if (side >= Hands::Count) {
                throw std::runtime_error("Invalid hand");
            }

            if (m_aimActionSpace[side] == XR_NULL_HANDLE) {
                throw std::runtime_error(
                    "Motion controller tracking is not available (did you specify MotionControllerSpatial methods?)");
            }

            if (!m_wasActionSetsAttached) {
                return 0;
            }

            // Prevent error before the first frame.
            XrSpaceLocationFlags locationFlags = 0;
            if (m_currentFrameTime) {
                XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
                CHECK_XRCMD(xrLocateSpace(m_aimActionSpace[side], baseSpace, m_currentFrameTime, &location));
                if (Pose::IsPoseValid(location.locationFlags)) {
                    pose = location.pose;
                } else {
                    pose = Pose::Identity();
                }

                locationFlags = location.locationFlags;
            }

            TraceLoggingWriteStop(
                local, "InputFramework_LocateMotionController", TLArg(locationFlags, "LocationFlags"));

            return locationFlags;
        }

        XrSpace getMotionControllerSpace(uint32_t side) const {
            if (side >= Hands::Count) {
                throw std::runtime_error("Invalid hand");
            }

            return m_aimActionSpace[side];
        }

        bool getMotionControllerButtonState(uint32_t side, MotionControllerButton button) const {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local,
                                   "InputFramework_GetMotionControllerButtonState",
                                   TLXArg(m_session, "Session"),
                                   TLArg(side, "Side"),
                                   TLArg(xr::ToString(button).c_str(), "Button"));

            if (side >= Hands::Count) {
                throw std::runtime_error("Invalid hand");
            }

            XrAction action;
            switch (button) {
            case MotionControllerButton::Select:
                action = m_frameworkActions.selectAction;
                break;
            case MotionControllerButton::Menu:
                action = m_frameworkActions.menuAction;
                break;
            case MotionControllerButton::Squeeze:
                action = m_frameworkActions.squeezeAction;
                break;
            case MotionControllerButton::ThumbstickClick:
                action = m_frameworkActions.thumbstickClickAction;
                break;
            default:
                throw std::runtime_error("Invalid button");
            }

            if (action == XR_NULL_HANDLE) {
                throw std::runtime_error("Motion controller buttons are not available (did you specify the "
                                         "MotionControllerButtons input method?)");
            }

            if (!m_wasActionSetsAttached) {
                return false;
            }

            XrActionStateGetInfo actionInfo{XR_TYPE_ACTION_STATE_GET_INFO};
            actionInfo.action = action;
            actionInfo.subactionPath = m_sidePath[side];

            XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
            CHECK_XRCMD(xrGetActionStateBoolean(m_session, &actionInfo, &state));

            TraceLoggingWriteStop(local,
                                  "InputFramework_GetMotionControllerButtonState",
                                  TLArg(!!state.isActive, "IsActive"),
                                  TLArg(!!state.currentState, "State"));

            return state.isActive && state.currentState;
        }

        XrVector2f getMotionControllerThumbstickState(uint32_t side) const {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local,
                                   "InputFramework_GetMotionControllerThumbstickState",
                                   TLXArg(m_session, "Session"),
                                   TLArg(side, "Side"));

            if (side >= Hands::Count) {
                throw std::runtime_error("Invalid hand");
            }

            if (m_frameworkActions.thumbstickPositionAction == XR_NULL_HANDLE) {
                throw std::runtime_error("Motion controller buttons are not available (did you specify the "
                                         "MotionControllerButtons input method?)");
            }

            if (!m_wasActionSetsAttached) {
                return {0, 0};
            }

            XrActionStateGetInfo actionInfo{XR_TYPE_ACTION_STATE_GET_INFO};
            actionInfo.action = m_frameworkActions.thumbstickPositionAction;
            actionInfo.subactionPath = m_sidePath[side];

            XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
            CHECK_XRCMD(xrGetActionStateVector2f(m_session, &actionInfo, &state));

            TraceLoggingWriteStart(
                local,
                "InputFramework_GetMotionControllerThumbstickState",
                TLArg(!!state.isActive, "IsActive"),
                TLArg(fmt::format("x:{}, y:{}", state.currentState.x, state.currentState.y).c_str(), "State"));

            if (state.isActive) {
                return state.currentState;
            }
            return {0, 0};
        }

        void pulseMotionControllerHaptics(uint32_t side, float strength) const {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local,
                                   "InputFramework_PulseMotionControllerHaptics",
                                   TLXArg(m_session, "Session"),
                                   TLArg(side, "Side"),
                                   TLArg(strength, "Strength"));

            if (side >= Hands::Count) {
                throw std::runtime_error("Invalid hand");
            }

            if (m_frameworkActions.hapticAction == XR_NULL_HANDLE) {
                throw std::runtime_error("Motion controller haptics is not available (did you specify the "
                                         "MotionControllerHaptics input method?)");
            }

            if (!m_wasActionSetsAttached) {
                return;
            }

            XrHapticActionInfo hapticInfo{XR_TYPE_HAPTIC_ACTION_INFO};
            hapticInfo.action = m_frameworkActions.hapticAction;
            hapticInfo.subactionPath = m_sidePath[side];

            XrHapticVibration hapticVibration{XR_TYPE_HAPTIC_VIBRATION};
            hapticVibration.amplitude = std::clamp(strength, FLT_EPSILON, 1.f);

            // Let the runtime decide what is best.
            hapticVibration.duration = XR_MIN_HAPTIC_DURATION;
            hapticVibration.frequency = XR_FREQUENCY_UNSPECIFIED;

            CHECK_XRCMD(
                xrApplyHapticFeedback(m_session, &hapticInfo, reinterpret_cast<XrHapticBaseHeader*>(&hapticVibration)));

            TraceLoggingWriteStop(local, "InputFramework_PulseMotionControllerHaptics");
        }

        void updateNeedPollEvent(bool needPollEvent) {
            m_needPollEvent = needPollEvent;
        }

        XrResult xrWaitFrame_subst(XrSession session, const XrFrameWaitInfo* frameWaitInfo, XrFrameState* frameState) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFramework_WaitFrame", TLXArg(session, "Session"));

            const XrResult result = m_forwardDispatch.xrWaitFrame(session, frameWaitInfo, frameState);
            if (XR_SUCCEEDED(result)) {
                std::unique_lock lock(m_frameMutex);

                m_waitedFrameTime.push_back(frameState->predictedDisplayTime);
            }

            TraceLoggingWriteStop(local,
                                  "InputFramework_WaitFrame",
                                  TLArg(xr::ToCString(result), "Result"),
                                  TLArg(frameState->predictedDisplayTime, "PredictedDisplayTime"));

            return result;
        }

        XrResult xrBeginFrame_subst(XrSession session, const XrFrameBeginInfo* frameBeginInfo) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFramework_BeginFrame", TLXArg(session, "Session"));

            const XrResult result = m_forwardDispatch.xrBeginFrame(session, frameBeginInfo);
            if (XR_SUCCEEDED(result)) {
                std::unique_lock lock(m_frameMutex);

                if (m_frameworkActions.actionSet != XR_NULL_HANDLE) {
                    TraceLoggingWriteTagged(local,
                                            "InputFramework_BeginFrame_State",
                                            TLArg(m_wasActionSetsAttached, "WasActionSetsAttached"),
                                            TLArg(m_needPollEvent, "NeedPollEvent"),
                                            TLArg(m_frameworkActions.isOpenComposite, "IsOpenComposite"),
                                            TLArg(m_isInteractionProfileValid, "IsInteractionProfileValid"));

                    // If the application doesn't use motion controller at all, we need to attach our actionset
                    // ourselves...
                    //
                    // Quirk: OpenComposite waits for an interaction profile to be reported before finishing
                    // initialization of its action system.
                    if (!m_wasActionSetsAttached &&
                        (!m_frameworkActions.isOpenComposite || m_isInteractionProfileValid)) {
                        TraceLoggingWriteTagged(local, "InputFramework_BeginFrame_SetupFrameworkActionSet");

                        // Make sure our bindings are complete. We only submit suggestions for the interaction profiles
                        // in the core spec, and hope runtimes do the right thing for implicit remapping.
                        const char* coreInteractionProfiles[] = {"/interaction_profiles/khr/simple_controller",
                                                                 "/interaction_profiles/htc/vive_controller",
                                                                 "/interaction_profiles/microsoft/motion_controller",
                                                                 "/interaction_profiles/oculus/touch_controller",
                                                                 "/interaction_profiles/valve/index_controller"};
                        for (const auto& interationProfile : coreInteractionProfiles) {
                            XrInteractionProfileSuggestedBinding bindings{
                                XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
                            CHECK_XRCMD(xrStringToPath(m_instance, interationProfile, &bindings.interactionProfile));
                            const XrResult suggestResult = xrSuggestInteractionProfileBindings(m_instance, &bindings);
                            if (XR_FAILED(suggestResult)) {
                                TraceLoggingWriteTagged(
                                    local,
                                    "InputFramework_BeginFrame_SuggestInteractionProfileBindings_Error",
                                    TLArg(xr::ToString(suggestResult).c_str(), "Result"));
                                ErrorLog(fmt::format("Could not suggest framework's bindings for {}: {}\n",
                                                     interationProfile,
                                                     xr::ToCString(suggestResult)));
                            }
                        }

                        XrSessionActionSetsAttachInfo attachInfo{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
                        const XrResult attachResult = xrAttachSessionActionSets_subst(session, &attachInfo);
                        if (XR_FAILED(attachResult)) {
                            TraceLoggingWriteTagged(local,
                                                    "InputFramework_BeginFrame_AttachSessionActionSets_Error",
                                                    TLArg(xr::ToString(attachResult).c_str(), "Result"));
                            ErrorLog(fmt::format("Could not attach framework's actionset for session: {}\n",
                                                 xr::ToCString(attachResult)));
                        }
                    }

                    if (m_wasActionSetsAttached) {
                        // ...and to synchronize actions ourselves.
                        // If the application does not poll for events, we need to do it ourselves to avoid the
                        // session remaining stuck in the non-focused state (which will make xrSyncActions() fail).
                        if (m_needPollEvent) {
                            TraceLoggingWriteTagged(local, "InputFramework_BeginFrame_PollEvent");

                            while (true) {
                                XrEventDataBuffer buf{XR_TYPE_EVENT_DATA_BUFFER};
                                if (xrPollEvent(m_instance, &buf) != XR_SUCCESS) {
                                    break;
                                }
                            }
                        }

                        TraceLoggingWriteTagged(local, "InputFramework_BeginFrame_SyncFrameworkActions");
                        XrActionsSyncInfo syncInfo{XR_TYPE_ACTIONS_SYNC_INFO};
                        XrActiveActionSet frameworkActionSet{m_frameworkActions.actionSet, XR_NULL_PATH};
                        syncInfo.activeActionSets = &frameworkActionSet;
                        syncInfo.countActiveActionSets = 1;
                        CHECK_XRCMD(m_forwardDispatch.xrSyncActions(session, &syncInfo));

                        // Dump the interaction profiles for tracing.
                        XrInteractionProfileState leftState{XR_TYPE_INTERACTION_PROFILE_STATE};
                        CHECK_XRCMD(xrGetCurrentInteractionProfile(m_session, m_sidePath[xr::Side::Left], &leftState));
                        XrInteractionProfileState rightState{XR_TYPE_INTERACTION_PROFILE_STATE};
                        CHECK_XRCMD(
                            xrGetCurrentInteractionProfile(m_session, m_sidePath[xr::Side::Right], &rightState));
                        TraceLoggingWriteTagged(local,
                                                "InputFramework_BeginFrame_CurrentInteractionProfiles",
                                                TLArg(getXrPath(leftState.interactionProfile).c_str(), "Left"),
                                                TLArg(getXrPath(rightState.interactionProfile).c_str(), "Right"));

                        m_isInteractionProfileValid = leftState.interactionProfile != XR_NULL_PATH ||
                                                      rightState.interactionProfile != XR_NULL_PATH;
                    }
                }

                // We keep track of the current frame time in order to query the tracking information for that frame.
                m_currentFrameTime = m_waitedFrameTime.front();
                m_waitedFrameTime.pop_front();
            }

            TraceLoggingWriteStop(local, "InputFramework_BeginFrame", TLArg(xr::ToCString(result), "Result"));

            return result;
        }

        XrResult xrAttachSessionActionSets_subst(XrSession session, const XrSessionActionSetsAttachInfo* attachInfo) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFramework_AttachSessionActionSets", TLXArg(session, "Session"));

            if (attachInfo->type != XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            XrSessionActionSetsAttachInfo chainAttachInfo = *attachInfo;

            // Inject our actionset.
            std::vector<XrActionSet> actionSets(chainAttachInfo.actionSets,
                                                chainAttachInfo.actionSets + chainAttachInfo.countActionSets);
            if (m_frameworkActions.actionSet != XR_NULL_HANDLE) {
                TraceLoggingWriteTagged(local,
                                        "InputFramework_AttachSessionActionSets_Inject",
                                        TLXArg(m_frameworkActions.actionSet, "ActionSet"),
                                        TLArg(chainAttachInfo.countActionSets, "OldCount"),
                                        TLArg(chainAttachInfo.countActionSets + 1, "NewCount"));
                actionSets.push_back(m_frameworkActions.actionSet);
            }
            chainAttachInfo.actionSets = actionSets.data();
            chainAttachInfo.countActionSets = static_cast<uint32_t>(actionSets.size());

            const XrResult result = m_forwardDispatch.xrAttachSessionActionSets(session, &chainAttachInfo);
            if (XR_SUCCEEDED(result)) {
                m_wasActionSetsAttached = true;
            }

            TraceLoggingWriteStop(
                local, "InputFramework_AttachSessionActionSets", TLArg(xr::ToCString(result), "Result"));

            return result;
        }

        XrResult xrSyncActions_subst(XrSession session, const XrActionsSyncInfo* syncInfo) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFramework_SyncActions", TLXArg(session, "Session"));

            if (syncInfo->type != XR_TYPE_ACTIONS_SYNC_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            XrResult result = XR_SUCCESS;
            if (!m_blockApplicationInputs) {
                result = m_forwardDispatch.xrSyncActions(session, syncInfo);
            } else {
                TraceLoggingWriteTagged(local, "InputFramework_SyncActions_Block");
            }

            TraceLoggingWriteStop(local, "InputFramework_SyncActions", TLArg(xr::ToCString(result), "Result"));

            return result;
        }

        const std::string getXrPath(XrPath path) {
            if (path == XR_NULL_PATH) {
                return "<null>";
            }

            char buf[XR_MAX_PATH_LENGTH];
            uint32_t count;
            CHECK_XRCMD(xrPathToString(m_instance, path, sizeof(buf), &count, buf));
            std::string str;
            str.assign(buf, count - 1);
            return str;
        }

        const XrInstance m_instance;
        const PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr;
        const XrSession m_session;
        const FrameworkActions m_frameworkActions;
        const PFN_xrSuggestInteractionProfileBindings xrSuggestInteractionProfileBindings;
        const ForwardDispatch& m_forwardDispatch;

        std::unique_ptr<IInputSessionData> m_sessionData;

        bool m_blockApplicationInputs{false};
        XrPath m_sidePath[Hands::Count]{{XR_NULL_PATH}, {XR_NULL_PATH}};
        XrSpace m_aimActionSpace[Hands::Count]{{XR_NULL_HANDLE}, {XR_NULL_HANDLE}};
        bool m_wasActionSetsAttached{false};
        bool m_needPollEvent{false};
        bool m_isInteractionProfileValid{false};

        std::mutex m_frameMutex;
        std::deque<XrTime> m_waitedFrameTime;
        XrTime m_currentFrameTime{0};

        PFN_xrPollEvent xrPollEvent{nullptr};
        PFN_xrGetCurrentInteractionProfile xrGetCurrentInteractionProfile{nullptr};
        PFN_xrLocateSpace xrLocateSpace{nullptr};
        PFN_xrGetActionStateBoolean xrGetActionStateBoolean{nullptr};
        PFN_xrGetActionStateVector2f xrGetActionStateVector2f{nullptr};
        PFN_xrApplyHapticFeedback xrApplyHapticFeedback{nullptr};
        PFN_xrStringToPath xrStringToPath{nullptr};
        PFN_xrPathToString xrPathToString{nullptr};
    };

    struct InputFrameworkFactory : IInputFrameworkFactory {
        InputFrameworkFactory(const XrInstanceCreateInfo& instanceInfo,
                              XrInstance instance,
                              PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr_,
                              InputMethod methods)
            : m_instanceInfo(instanceInfo), m_instance(instance), xrGetInstanceProcAddr(xrGetInstanceProcAddr_),
              m_methods(methods) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFrameworkFactory_Create", TLArg((int)methods, "InputMethods"));

            {
                std::unique_lock lock(factoryMutex);
                if (factory) {
                    throw std::runtime_error("There can only be one InputFramework factory");
                }
                factory = this;
            }

            // Detect OpenComposite so we can apply the delayed actionset quirk.
            m_frameworkActions.isOpenComposite =
                std::string_view(instanceInfo.applicationInfo.applicationName).substr(0, 14) == "OpenComposite_";

            // Deep-copy the instance extensions strings.
            m_instanceExtensions.reserve(m_instanceInfo.enabledExtensionCount);
            for (uint32_t i = 0; i < m_instanceInfo.enabledExtensionCount; i++) {
                m_instanceExtensions.push_back(m_instanceInfo.enabledExtensionNames[i]);
                m_instanceExtensionsArray.push_back(m_instanceExtensions.back().c_str());
            }
            m_instanceInfo.enabledExtensionNames = m_instanceExtensionsArray.data();

            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrStringToPath", reinterpret_cast<PFN_xrVoidFunction*>(&xrStringToPath)));
            CHECK_XRCMD(xrGetInstanceProcAddr(
                instance, "xrPathToString", reinterpret_cast<PFN_xrVoidFunction*>(&xrPathToString)));

            // When using motion controllers, create the necessary actions tied to the instance.
            if ((methods & InputMethod::MotionControllerSpatial) == InputMethod::MotionControllerSpatial ||
                (methods & InputMethod::MotionControllerButtons) == InputMethod::MotionControllerButtons ||
                (methods & InputMethod::MotionControllerHaptics) == InputMethod::MotionControllerHaptics) {
                PFN_xrCreateActionSet xrCreateActionSet;
                CHECK_XRCMD(xrGetInstanceProcAddr(
                    instance, "xrCreateActionSet", reinterpret_cast<PFN_xrVoidFunction*>(&xrCreateActionSet)));
                PFN_xrCreateAction xrCreateAction;
                CHECK_XRCMD(xrGetInstanceProcAddr(
                    instance, "xrCreateAction", reinterpret_cast<PFN_xrVoidFunction*>(&xrCreateAction)));

                XrActionSetCreateInfo actionSetInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
                strcpy(actionSetInfo.actionSetName, "input_framework");
                strcpy(actionSetInfo.localizedActionSetName, "Input Framework");
                // TODO: Need to investigate whether this can work in all applications.
                actionSetInfo.priority = 0;
                CHECK_XRCMD(xrCreateActionSet(m_instance, &actionSetInfo, &m_frameworkActions.actionSet));

                XrPath subactionPaths[Hands::Count];
                CHECK_XRCMD(xrStringToPath(m_instance, "/user/hand/left", &subactionPaths[Hands::Left]));
                CHECK_XRCMD(xrStringToPath(m_instance, "/user/hand/right", &subactionPaths[Hands::Right]));

                if ((methods & InputMethod::MotionControllerSpatial) == InputMethod::MotionControllerSpatial) {
                    XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                    strcpy(actionInfo.actionName, "aim");
                    actionInfo.actionType = XR_ACTION_TYPE_POSE_INPUT;
                    strcpy(actionInfo.localizedActionName, "Aim");
                    actionInfo.subactionPaths = subactionPaths;
                    actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                    CHECK_XRCMD(
                        xrCreateAction(m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.aimAction));
                }

                if ((methods & InputMethod::MotionControllerButtons) == InputMethod::MotionControllerButtons) {
                    {
                        XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                        strcpy(actionInfo.actionName, "select");
                        actionInfo.actionType = XR_ACTION_TYPE_BOOLEAN_INPUT;
                        strcpy(actionInfo.localizedActionName, "Select");
                        actionInfo.subactionPaths = subactionPaths;
                        actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                        CHECK_XRCMD(xrCreateAction(
                            m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.selectAction));
                    }
                    {
                        XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                        strcpy(actionInfo.actionName, "menu");
                        actionInfo.actionType = XR_ACTION_TYPE_BOOLEAN_INPUT;
                        strcpy(actionInfo.localizedActionName, "Menu");
                        actionInfo.subactionPaths = subactionPaths;
                        actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                        CHECK_XRCMD(
                            xrCreateAction(m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.menuAction));
                    }
                    {
                        XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                        strcpy(actionInfo.actionName, "squeeze");
                        actionInfo.actionType = XR_ACTION_TYPE_BOOLEAN_INPUT;
                        strcpy(actionInfo.localizedActionName, "Squeeze");
                        actionInfo.subactionPaths = subactionPaths;
                        actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                        CHECK_XRCMD(xrCreateAction(
                            m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.squeezeAction));
                    }
                    {
                        XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                        strcpy(actionInfo.actionName, "thumbstick_click");
                        actionInfo.actionType = XR_ACTION_TYPE_BOOLEAN_INPUT;
                        strcpy(actionInfo.localizedActionName, "Thumbstick Click");
                        actionInfo.subactionPaths = subactionPaths;
                        actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                        CHECK_XRCMD(xrCreateAction(
                            m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.thumbstickClickAction));
                    }
                    {
                        XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                        strcpy(actionInfo.actionName, "thumbstick_position");
                        actionInfo.actionType = XR_ACTION_TYPE_VECTOR2F_INPUT;
                        strcpy(actionInfo.localizedActionName, "Thumbstick Position");
                        actionInfo.subactionPaths = subactionPaths;
                        actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                        CHECK_XRCMD(xrCreateAction(
                            m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.thumbstickPositionAction));
                    }
                }

                if ((methods & InputMethod::MotionControllerHaptics) == InputMethod::MotionControllerHaptics) {
                    XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
                    strcpy(actionInfo.actionName, "vibration");
                    actionInfo.actionType = XR_ACTION_TYPE_VIBRATION_OUTPUT;
                    strcpy(actionInfo.localizedActionName, "Vibration");
                    actionInfo.subactionPaths = subactionPaths;
                    actionInfo.countSubactionPaths = static_cast<uint32_t>(std::size(subactionPaths));
                    CHECK_XRCMD(
                        xrCreateAction(m_frameworkActions.actionSet, &actionInfo, &m_frameworkActions.hapticAction));
                }
            }

            // xrCreateSession(), xrDestroySession() and xrSuggestInteractionProfileBindings() function pointers are
            // chained.

            TraceLoggingWriteStop(local, "InputFrameworkFactory_Create", TLPArg(this, "InputFrameworkFactory"));
        }

        ~InputFrameworkFactory() override {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFrameworkFactory_Destroy");

            PFN_xrDestroyAction xrDestroyAction;
            if (XR_SUCCEEDED(xrGetInstanceProcAddr(
                    m_instance, "xrDestroyAction", reinterpret_cast<PFN_xrVoidFunction*>(&xrDestroyAction)))) {
                if (m_frameworkActions.aimAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.aimAction);
                }
                if (m_frameworkActions.selectAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.selectAction);
                }
                if (m_frameworkActions.menuAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.menuAction);
                }
                if (m_frameworkActions.squeezeAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.squeezeAction);
                }
                if (m_frameworkActions.thumbstickClickAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.thumbstickClickAction);
                }
                if (m_frameworkActions.thumbstickPositionAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.thumbstickPositionAction);
                }
                if (m_frameworkActions.hapticAction != XR_NULL_HANDLE) {
                    xrDestroyAction(m_frameworkActions.hapticAction);
                }
            }

            if (m_frameworkActions.actionSet != XR_NULL_HANDLE) {
                PFN_xrDestroyActionSet xrDestroyActionSet;
                if (XR_SUCCEEDED(xrGetInstanceProcAddr(m_instance,
                                                       "xrDestroyActionSet",
                                                       reinterpret_cast<PFN_xrVoidFunction*>(&xrDestroyActionSet)))) {
                    xrDestroyActionSet(m_frameworkActions.actionSet);
                }
            }

            {
                std::unique_lock lock(factoryMutex);

                factory = nullptr;
            }

            TraceLoggingWriteStop(local, "InputFrameworkFactory_Destroy");
        }

        void xrGetInstanceProcAddr_post(XrInstance instance, const char* name, PFN_xrVoidFunction* function) override {
            const std::string_view functionName(name);
            if (functionName == "xrCreateSession") {
                xrCreateSession = reinterpret_cast<PFN_xrCreateSession>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookCreateSession);
            } else if (functionName == "xrDestroySession") {
                xrDestroySession = reinterpret_cast<PFN_xrDestroySession>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookDestroySession);
            } else if (functionName == "xrPollEvent") {
                xrPollEvent = reinterpret_cast<PFN_xrPollEvent>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookPollEvent);
            } else if (functionName == "xrSuggestInteractionProfileBindings") {
                xrSuggestInteractionProfileBindings =
                    reinterpret_cast<PFN_xrSuggestInteractionProfileBindings>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookSuggestInteractionProfileBindings);
            } else if (functionName == "xrWaitFrame") {
                m_forwardDispatch.xrWaitFrame = reinterpret_cast<PFN_xrWaitFrame>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookWaitFrame);
            } else if (functionName == "xrBeginFrame") {
                m_forwardDispatch.xrBeginFrame = reinterpret_cast<PFN_xrBeginFrame>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookBeginFrame);
            } else if (functionName == "xrAttachSessionActionSets") {
                m_forwardDispatch.xrAttachSessionActionSets =
                    reinterpret_cast<PFN_xrAttachSessionActionSets>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookAttachSessionActionSets);
            } else if (functionName == "xrSyncActions") {
                m_forwardDispatch.xrSyncActions = reinterpret_cast<PFN_xrSyncActions>(*function);
                *function = reinterpret_cast<PFN_xrVoidFunction>(hookSyncActions);
            }
        }

        XrResult xrPollEvent_subst(XrInstance instance, XrEventDataBuffer* eventData) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFrameworkFactory_xrPollEvent");

            const XrResult result = xrPollEvent(instance, eventData);
            if (XR_SUCCEEDED(result)) {
                m_needPollEvent = false;
            }

            TraceLoggingWriteStop(local, "InputFrameworkFactory_xrPollEvent", TLArg(xr::ToCString(result), "Result"));

            return result;
        }

        IInputFramework* getInputFramework(XrSession session) override {
            std::unique_lock lock(m_sessionsMutex);

            auto it = m_sessions.find(session);
            if (it == m_sessions.end()) {
                throw std::runtime_error("No session found");
            }

            return it->second.get();
        }

        XrResult xrCreateSession_subst(XrInstance instance, const XrSessionCreateInfo* createInfo, XrSession* session) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFrameworkFactory_CreateSession");

            const XrResult result = xrCreateSession(instance, createInfo, session);
            if (XR_SUCCEEDED(result)) {
                std::unique_lock lock(m_sessionsMutex);

                m_sessions.insert_or_assign(
                    *session,
                    std::move(std::make_unique<InputFramework>(m_instanceInfo,
                                                               m_instance,
                                                               xrGetInstanceProcAddr,
                                                               *createInfo,
                                                               *session,
                                                               m_frameworkActions,
                                                               hookSuggestInteractionProfileBindings,
                                                               m_forwardDispatch,
                                                               m_methods)));
            }

            TraceLoggingWriteStop(local,
                                  "InputFrameworkFactory_CreateSession",
                                  TLArg(xr::ToCString(result), "Result"),
                                  TLXArg(*session, "Session"));

            return result;
        }

        XrResult xrDestroySession_subst(XrSession session) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFrameworkFactory_DestroySession", TLXArg(session, "Session"));

            {
                std::unique_lock lock(m_sessionsMutex);

                auto it = m_sessions.find(session);
                if (it != m_sessions.end()) {
                    m_sessions.erase(it);
                }
            }
            const XrResult result = xrDestroySession(session);

            TraceLoggingWriteStop(
                local, "InputFrameworkFactory_DestroySession", TLArg(xr::ToCString(result), "Result"));

            return result;
        }

        XrResult xrSuggestInteractionProfileBindings_subst(
            XrInstance instance, const XrInteractionProfileSuggestedBinding* suggestedBindings) {
            TraceLocalActivity(local);
            TraceLoggingWriteStart(local, "InputFrameworkFactory_SuggestInteractionProfileBindings");

            if (suggestedBindings->type != XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            XrInteractionProfileSuggestedBinding chainSuggestedBindings = *suggestedBindings;

            // Inject our bindings into the relevant interaction profiles.
            std::vector<XrActionSuggestedBinding> updatedBindings(chainSuggestedBindings.suggestedBindings,
                                                                  chainSuggestedBindings.suggestedBindings +
                                                                      chainSuggestedBindings.countSuggestedBindings);
            const std::string& interationProfile = getXrPath(suggestedBindings->interactionProfile);
            TraceLoggingWriteTagged(local,
                                    "InputFrameworkFactory_SuggestInteractionProfileBindings",
                                    TLArg(interationProfile.c_str(), "InteractionProfile"));
            static struct InteractionProfileCapabilities {
                const char* interactionProfile;
                bool hasAimPose{false};
                bool hasHaptic{false};
                std::string selectPath;
                std::string menuPath;
                std::string squeezePath;
                std::string thumbstickPath;
            } interactionProfileTable[] = {
                // clang-format off
                //                                                       Aim?   Hapt?  Select.           Menu.              Squeeze.          Thumbstick.
                {"/interaction_profiles/khr/simple_controller",          true,  true,  "/input/select",  "/input/menu",     "",               ""},
                {"/interaction_profiles/htc/vive_controller",            true,  true,  "/input/trigger", "/input/menu",     "/input/squeeze", "/input/trackpad"},
                {"/interaction_profiles/microsoft/motion_controller",    true,  true,  "/input/trigger", "/input/menu",     "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/oculus/touch_controller",        true,  true,  "/input/trigger", "left/input/menu", "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/valve/index_controller",         true,  true,  "/input/trigger", "/input/a/click",  "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/hp/mixed_reality_controller",    true,  true,  "/input/trigger", "/input/menu",     "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/bytedance/pico_neo3_controller", true,  true,  "/input/trigger", "/input/menu",     "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/bytedance/pico4_controller",     true,  true,  "/input/trigger", "left/input/menu", "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/facebook/touch_controller_pro",  true,  true,  "/input/trigger", "left/input/menu", "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/htc/vive_cosmos_controller",     true,  true,  "/input/trigger", "left/input/menu", "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/htc/vive_focus3_controller",     true,  true,  "/input/trigger", "left/input/menu", "/input/squeeze", "/input/thumbstick"},
                {"/interaction_profiles/microsoft/hand_interaction",     true,  false, "/input/select",   "",               "/input/squeeze", ""},
                {""} // Catch-all
                // clang-format on
            };

            struct InteractionProfileCapabilities capabilities;
            for (uint32_t i = 0; i < std::size(interactionProfileTable); i++) {
                if (interationProfile == interactionProfileTable[i].interactionProfile) {
                    capabilities = interactionProfileTable[i];
                    break;
                }
            }

            const auto injectLeftRightBinding = [&](XrAction action, const std::string& path) {
                if (action == XR_NULL_HANDLE) {
                    return;
                }

                XrPath leftActionPath = XR_NULL_PATH;
                XrPath rightActionPath = XR_NULL_PATH;
                if (startsWith(path, "left/")) {
                    CHECK_XRCMD(
                        xrStringToPath(m_instance, ("/user/hand/left" + path.substr(4)).c_str(), &leftActionPath));
                } else if (startsWith(path, "right/")) {
                    CHECK_XRCMD(
                        xrStringToPath(m_instance, ("/user/hand/right" + path.substr(5)).c_str(), &rightActionPath));
                } else {
                    CHECK_XRCMD(xrStringToPath(m_instance, ("/user/hand/left" + path).c_str(), &leftActionPath));
                    CHECK_XRCMD(xrStringToPath(m_instance, ("/user/hand/right" + path).c_str(), &rightActionPath));
                }
                if (leftActionPath != XR_NULL_PATH) {
                    TraceLoggingWriteTagged(local,
                                            "InputFrameworkFactory_SuggestInteractionProfileBindings_Inject",
                                            TLArg("Left", "Side"),
                                            TLArg(path.c_str(), "ActionPath"));
                    updatedBindings.push_back({action, leftActionPath});
                }
                if (rightActionPath != XR_NULL_PATH) {
                    TraceLoggingWriteTagged(local,
                                            "InputFrameworkFactory_SuggestInteractionProfileBindings_Inject",
                                            TLArg("Right", "Side"),
                                            TLArg(path.c_str(), "ActionPath"));
                    updatedBindings.push_back({action, rightActionPath});
                }
            };

            // Choose bindings based on the capabilities of the interaction profile.
            if (capabilities.hasAimPose) {
                injectLeftRightBinding(m_frameworkActions.aimAction, "/input/aim/pose");
            }
            if (!capabilities.selectPath.empty()) {
                injectLeftRightBinding(m_frameworkActions.selectAction, capabilities.selectPath);
            }
            if (!capabilities.menuPath.empty()) {
                injectLeftRightBinding(m_frameworkActions.menuAction, capabilities.menuPath);
            }
            if (!capabilities.squeezePath.empty()) {
                injectLeftRightBinding(m_frameworkActions.squeezeAction, capabilities.squeezePath);
            }
            if (!capabilities.thumbstickPath.empty()) {
                injectLeftRightBinding(m_frameworkActions.thumbstickClickAction,
                                       capabilities.thumbstickPath + "/click");
                injectLeftRightBinding(m_frameworkActions.thumbstickPositionAction, capabilities.thumbstickPath);
            }
            if (capabilities.hasHaptic) {
                injectLeftRightBinding(m_frameworkActions.hapticAction, "/output/haptic");
            }

            chainSuggestedBindings.suggestedBindings = updatedBindings.data();
            chainSuggestedBindings.countSuggestedBindings = static_cast<uint32_t>(updatedBindings.size());

            const XrResult result = xrSuggestInteractionProfileBindings(instance, &chainSuggestedBindings);

            TraceLoggingWriteStop(local,
                                  "InputFrameworkFactory_SuggestInteractionProfileBindings",
                                  TLArg(xr::ToCString(result), "Result"));

            return result;
        }

        XrResult xrWaitFrame_subst(XrSession session, const XrFrameWaitInfo* frameWaitInfo, XrFrameState* frameState) {
            InputFramework* inputFramework = static_cast<InputFramework*>(getInputFramework(session));
            inputFramework->updateNeedPollEvent(m_needPollEvent);
            return inputFramework->xrWaitFrame_subst(session, frameWaitInfo, frameState);
        }

        XrResult xrBeginFrame_subst(XrSession session, const XrFrameBeginInfo* frameBeginInfo) {
            return static_cast<InputFramework*>(getInputFramework(session))
                ->xrBeginFrame_subst(session, frameBeginInfo);
        }

        XrResult xrAttachSessionActionSets_subst(XrSession session, const XrSessionActionSetsAttachInfo* attachInfo) {
            return static_cast<InputFramework*>(getInputFramework(session))
                ->xrAttachSessionActionSets_subst(session, attachInfo);
        }

        XrResult xrSyncActions_subst(XrSession session, const XrActionsSyncInfo* syncInfo) {
            return static_cast<InputFramework*>(getInputFramework(session))->xrSyncActions_subst(session, syncInfo);
        }

        const std::string getXrPath(XrPath path) {
            if (path == XR_NULL_PATH) {
                return "<null>";
            }

            char buf[XR_MAX_PATH_LENGTH];
            uint32_t count;
            CHECK_XRCMD(xrPathToString(m_instance, path, sizeof(buf), &count, buf));
            std::string str;
            str.assign(buf, count - 1);
            return str;
        }

        const XrInstance m_instance;
        const PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr;
        const InputMethod m_methods;
        XrInstanceCreateInfo m_instanceInfo;
        std::vector<std::string> m_instanceExtensions;
        std::vector<const char*> m_instanceExtensionsArray;

        std::mutex m_sessionsMutex;
        std::unordered_map<XrSession, std::unique_ptr<InputFramework>> m_sessions;

        FrameworkActions m_frameworkActions;

        PFN_xrCreateSession xrCreateSession{nullptr};
        PFN_xrDestroySession xrDestroySession{nullptr};
        PFN_xrPollEvent xrPollEvent{nullptr};
        PFN_xrSuggestInteractionProfileBindings xrSuggestInteractionProfileBindings{nullptr};
        PFN_xrStringToPath xrStringToPath{nullptr};
        PFN_xrPathToString xrPathToString{nullptr};
        ForwardDispatch m_forwardDispatch;
        bool m_needPollEvent{true};

        static inline std::mutex factoryMutex;
        static inline InputFrameworkFactory* factory{nullptr};

        static XrResult hookCreateSession(XrInstance instance,
                                          const XrSessionCreateInfo* createInfo,
                                          XrSession* session) {
            return factory->xrCreateSession_subst(instance, createInfo, session);
        }

        static XrResult hookDestroySession(XrSession session) {
            return factory->xrDestroySession_subst(session);
        }

        static XrResult hookPollEvent(XrInstance instance, XrEventDataBuffer* eventData) {
            return factory->xrPollEvent_subst(instance, eventData);
        }

        static XrResult hookSuggestInteractionProfileBindings(
            XrInstance instance, const XrInteractionProfileSuggestedBinding* suggestedBindings) {
            return factory->xrSuggestInteractionProfileBindings_subst(instance, suggestedBindings);
        }

        static XrResult hookWaitFrame(XrSession session,
                                      const XrFrameWaitInfo* frameWaitInfo,
                                      XrFrameState* frameState) {
            return factory->xrWaitFrame_subst(session, frameWaitInfo, frameState);
        }

        static XrResult hookBeginFrame(XrSession session, const XrFrameBeginInfo* frameBeginInfo) {
            return factory->xrBeginFrame_subst(session, frameBeginInfo);
        }

        static XrResult hookAttachSessionActionSets(XrSession session,
                                                    const XrSessionActionSetsAttachInfo* attachInfo) {
            return factory->xrAttachSessionActionSets_subst(session, attachInfo);
        }

        static XrResult hookSyncActions(XrSession session, const XrActionsSyncInfo* syncInfo) {
            return factory->xrSyncActions_subst(session, syncInfo);
        }
    };

} // namespace

namespace openxr_api_layer::utils::inputs {
    std::shared_ptr<IInputFrameworkFactory> createInputFrameworkFactory(const XrInstanceCreateInfo& instanceInfo,
                                                                        XrInstance instance,
                                                                        PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr,
                                                                        InputMethod methods) {
        return std::make_shared<InputFrameworkFactory>(instanceInfo, instance, xrGetInstanceProcAddr, methods);
    }

    
    bool KeyboardInput::GetKeyState(const Cfg key, bool& isRepeat) {
        const auto it = m_ShortCuts.find(key);
        if (it == m_ShortCuts.end()) {
            ErrorLog("%s(%d): unable to find key\n", __FUNCTION__, key);
            return false;
        }
        return UpdateKeyState(it->second.first, it->second.second, isRepeat);
    }

    bool KeyboardInput::AreAllKeysReleased(const Cfg key) const {
        const auto it = m_ShortCuts.find(key);
        if (it == m_ShortCuts.end()) {
            ErrorLog("%s(%d): unable to find key\n", __FUNCTION__, key);
            return true;
        }
        return std::ranges::none_of(it->second.first, [](const int vk) { return GetAsyncKeyState(vk) < 0; });
    }

    bool KeyboardInput::UpdateKeyState(const std::set<int>& vkKeySet,
                                       const std::set<int>& vkExclusionSet,
                                       bool& isRepeat) {
        const bool isPressed =
            vkKeySet.size() > 0 &&
            std::ranges::all_of(vkKeySet, [](const int vk) { return GetAsyncKeyState(vk) < 0; }) &&
            std::ranges::none_of(vkExclusionSet, [](const int vk) { return GetAsyncKeyState(vk) < 0; });
        auto keyState = m_KeyStates.find(vkKeySet);
        const auto now = std::chrono::steady_clock::now();
        if (m_KeyStates.end() == keyState) {
            // remember keyState for next call
            keyState = m_KeyStates.insert({vkKeySet, {false, now}}).first;
        }
        const auto lastToggleTime = isPressed != keyState->second.first ? now : keyState->second.second;
        const auto prevState = std::exchange(keyState->second, {isPressed, lastToggleTime});
        isRepeat = isPressed && prevState.first && (now - prevState.second) > m_KeyRepeatDelay;
        if (isRepeat) {
            // reset toggle time for next repetition
            keyState->second.second = now;
        }
        return isPressed && (!prevState.first || isRepeat);
    }

    bool KeyboardInput::Init() {
        bool success = true;
        const std::set<Cfg> activities{Cfg::KeyApply,
                                       Cfg::KeyCapture,
                                       Cfg::KeyForward,
                                       Cfg::KeyBack,
                                       Cfg::KeyUp,
                                       Cfg::KeyDown,
                                       Cfg::KeyRight,
                                       Cfg::KeyLeft,
                                       Cfg::KeyRotRight,
                                       Cfg::KeyRotLeft,
                                       Cfg::KeyFastModifier,
                                       Cfg::KeyOverlay,
                                       Cfg::KeySaveConfig,
                                       Cfg::KeySaveConfigApp,
                                       Cfg::KeyReloadConfig};
        const std::set<int> modifiers{VK_CONTROL, VK_SHIFT, VK_MENU};
        std::string errors;

        for (const Cfg& activity : activities) {
            std::set<int> shortcut;
            if (GetConfig()->GetShortcut(activity, shortcut)) {
                // modifiers not included in the shortcut (or in fast_modifiers for manipulation keys) are put in the
                // exclusion list
                std::set<int> modifiersNotSet;
                for (const int& modifier : modifiers) {
                    std::set<int> fastModifiers;
                    if ((m_Manipulators.contains(activity) &&
                         GetConfig()->GetShortcut(Cfg::KeyFastModifier, fastModifiers) &&
                         fastModifiers.contains(modifier)) ||
                        shortcut.contains(modifier)) {
                        continue;
                    }
                    modifiersNotSet.insert(modifier);
                }

                m_ShortCuts[activity] = {shortcut, modifiersNotSet};
            } else {
                success = false;
            }
        }
        return success;
    }

    void InputHandler::HandleKeyboardInput(const XrTime time) {
        bool isRepeat{false};
        if (m_Input.GetKeyState(Cfg::KeyApply, isRepeat) && !isRepeat) {
            GetAudioOut()->Execute(feedback::Event::Recenter);
            m_ActivationTriggered = true;
        }
        if (m_Input.GetKeyState(Cfg::KeyForward, isRepeat)) {
            ChangePos(Direction::Fwd);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyBack, isRepeat)) {
            ChangePos(Direction::Back);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyUp, isRepeat)) {
            ChangePos(Direction::Up);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyDown, isRepeat)) {
            ChangePos(Direction::Down);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyRight, isRepeat)) {
            ChangePos(Direction::Right);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyLeft, isRepeat)) {
            ChangePos(Direction::Left);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyRotRight, isRepeat)) {
            ChangePos(Direction::RotRight);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyRotLeft, isRepeat)) {
            ChangePos(Direction::RotLeft);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_Input.GetKeyState(Cfg::KeyCapture, isRepeat) && !isRepeat) {
            GetState()->m_Target.CaptureHmdPosition(time);
            m_ActivationTriggered = m_RecenterOnManipulation;
        }
        if (m_ActivationTriggered && m_Input.AreAllKeysReleased(Cfg::KeyApply) &&
            m_Input.AreAllKeysReleased(Cfg::KeyForward) && m_Input.AreAllKeysReleased(Cfg::KeyBack) &&
            m_Input.AreAllKeysReleased(Cfg::KeyUp) && m_Input.AreAllKeysReleased(Cfg::KeyDown) &&
            m_Input.AreAllKeysReleased(Cfg::KeyRight) && m_Input.AreAllKeysReleased(Cfg::KeyLeft) &&
            m_Input.AreAllKeysReleased(Cfg::KeyRotRight) && m_Input.AreAllKeysReleased(Cfg::KeyRotLeft) &&
            m_Input.AreAllKeysReleased(Cfg::KeyFastModifier) && m_Input.AreAllKeysReleased(Cfg::KeyCapture)) {
            ToggleActive();
            m_ActivationTriggered = false;
        }

        if (m_Input.GetKeyState(Cfg::KeyCapture, isRepeat) && !isRepeat) {
            GetState()->m_Target.CaptureHmdPosition(time);
        }
        if (m_Input.GetKeyState(Cfg::KeyOverlay, isRepeat) && !isRepeat) {
            ToggleOverlay();
        }
        if (m_Input.GetKeyState(Cfg::KeySaveConfig, isRepeat) && !isRepeat) {
            SaveConfig(time, false);
        }
        if (m_Input.GetKeyState(Cfg::KeySaveConfigApp, isRepeat) && !isRepeat) {
            SaveConfig(time, true);
        }
        if (m_Input.GetKeyState(Cfg::KeyReloadConfig, isRepeat) && !isRepeat) {
            ReloadConfig(time);
        }
    }

    bool InputHandler::Init(const std::string& application) {
        m_Application = application;
        GetConfig()->GetBool(Cfg::OnManipulation, m_RecenterOnManipulation);
        return m_Input.Init();
    }

    void InputHandler::ToggleActive() {
        GetState()->m_Action = CurrentAction::StartOverride;
    }

    void InputHandler::ToggleOverlay() const {
        // TODO: implement toggle in layer
        if (GetState()->m_OverlayEnabled) {
            ErrorLog("overlay is deactivated in config file and cannot be activated\n");
            return;
        }
        GetState()->m_OverlayActive = !GetState()->m_OverlayActive;
    }

    void InputHandler::ChangePos(const Direction dir) {
        float amountModifier = 0.1f;
        if (bool isRepeat{false}; m_Input.GetKeyState(Cfg::KeyFastModifier, isRepeat)) {
            amountModifier = 1.0f;
        }
        if (Direction::RotLeft != dir && Direction::RotRight != dir) {
            const float amount = amountModifier * 0.01f;
            const XrVector3f direction{Direction::Left == dir    ? amount
                                       : Direction::Right == dir ? -amount
                                                                 : 0.0f,
                                       Direction::Up == dir     ? amount
                                       : Direction::Down == dir ? -amount
                                                                : 0.0f,
                                       Direction::Fwd == dir    ? amount
                                       : Direction::Back == dir ? -amount
                                                                : 0.0f};
            GetState()->m_Target.ChangeTranslation(direction);
        } else {
            const float angle = amountModifier * (Direction::RotRight == dir ? -angleToRadian : angleToRadian);
            GetState()->m_Target.ChangeRotation(angle);
        }
        GetAudioOut()->Execute(Direction::Up == dir      ? Event::Up
                               : Direction::Down == dir    ? Event::Down
                               : Direction::Fwd == dir     ? Event::Forward
                               : Direction::Back == dir    ? Event::Back
                               : Direction::Left == dir    ? Event::Left
                               : Direction::Right == dir   ? Event::Right
                               : Direction::RotLeft == dir ? Event::RotLeft
                                                           : Event::RotRight);
    }

    void InputHandler::ReloadConfig(XrTime time) {;
        GetState()->m_OverrideActive = false;
        GetState()->m_OverlayActive = false;
        GetState()->m_OverlayEnabled = true;
        GetState()->m_OverlayActive = false;

        
        bool success = GetConfig()->Init(m_Application);
        if (!GetAudioOut()->Init())
            success = false;
        if (!m_Input.Init()) 
            success = false;
        GetState()->m_Target.Reset();
        if (!GetState()->m_Target.Init(time)) 
            success = false;
        
        GetAudioOut()->Execute(!success ? Event::Error : Event::Load);
    }

    void InputHandler::SaveConfig(XrTime time, bool forApp) {
        ErrorLog("saving of target position disabled\n");
        GetAudioOut()->Execute(Event::Error);
        return;
        GetState()->m_Target.SaveTargetPose(time);
        GetConfig()->WriteConfig(forApp);
    }

} // namespace openxr_api_layer::utils::inputs

std::unique_ptr<InputHandler> g_input = nullptr;

InputHandler* GetInput() {
    if (!g_input) {
        g_input = std::make_unique<InputHandler>();
    }
    return g_input.get();
}