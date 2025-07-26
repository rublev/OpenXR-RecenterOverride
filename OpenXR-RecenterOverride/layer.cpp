// Copyright (c) 2025 rublev
// All Rights Reserved


#include "pch.h"

#include "layer.h"
#include <log.h>
#include <util.h>

namespace openxr_api_layer {

    using namespace log;
    using namespace utils;
    using namespace state;
    using namespace general;
    using namespace inputs;
    using namespace xr::math;

    // Initialize these vectors with arrays of extensions to block and implicitly request for the instance.
    const std::vector<std::string> blockedExtensions = {};
    const std::vector<std::string> implicitExtensions = {};

    const float Colors[][4] = {
        {1.0f, 0.0f, 0.0f, 1.0f},
        {0.0f, 1.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 1.0f, 1.0f},
        {1.0f, 1.0f, 0.0f, 1.0f},
        {0.0f, 1.0f, 1.0f, 1.0f},
        {1.0f, 0.0f, 1.0f, 1.0f},
    };

    // This class implements our API layer.
    class OpenXrLayer : public openxr_api_layer::OpenXrApi {
      public:
        OpenXrLayer() = default;
        ~OpenXrLayer() = default;

        // https://www.khronos.org/registry/OpenXR/specs/1.0/html/xrspec.html#xrGetInstanceProcAddr
        XrResult xrGetInstanceProcAddr(XrInstance instance, const char* name, PFN_xrVoidFunction* function) override {
            TraceLoggingWrite(g_traceProvider,
                              "xrGetInstanceProcAddr",
                              TLXArg(instance, "Instance"),
                              TLArg(name, "Name"),
                              TLArg(m_bypassApiLayer, "Bypass"));

            XrResult result;
            if (!m_bypassApiLayer) {
                result = OpenXrApi::xrGetInstanceProcAddr(instance, name, function);

                // Required to call this method for housekeeping.
                if (m_compositionFrameworkFactory) {
                    m_compositionFrameworkFactory->xrGetInstanceProcAddr_post(instance, name, function);
                }
                if (m_inputFrameworkFactory) {
                    m_inputFrameworkFactory->xrGetInstanceProcAddr_post(instance, name, function);
                }
            } else {
                result = m_xrGetInstanceProcAddr(instance, name, function);
            }

            TraceLoggingWrite(g_traceProvider, "xrGetInstanceProcAddr", TLPArg(*function, "Function"));

            return result;
        }

        // https://www.khronos.org/registry/OpenXR/specs/1.0/html/xrspec.html#xrCreateInstance
        XrResult xrCreateInstance(const XrInstanceCreateInfo* createInfo) override {
            if (createInfo->type != XR_TYPE_INSTANCE_CREATE_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            // Needed to resolve the requested function pointers.
            OpenXrApi::xrCreateInstance(createInfo);

            // Dump the application name, OpenXR runtime information and other useful things for debugging.
            TraceLoggingWrite(g_traceProvider,
                              "xrCreateInstance",
                              TLArg(xr::ToString(createInfo->applicationInfo.apiVersion).c_str(), "ApiVersion"),
                              TLArg(createInfo->applicationInfo.applicationName, "ApplicationName"),
                              TLArg(createInfo->applicationInfo.applicationVersion, "ApplicationVersion"),
                              TLArg(createInfo->applicationInfo.engineName, "EngineName"),
                              TLArg(createInfo->applicationInfo.engineVersion, "EngineVersion"),
                              TLArg(createInfo->createFlags, "CreateFlags"));
            Log(fmt::format("Application: {}\n", createInfo->applicationInfo.applicationName));

            // Here there can be rules to disable the API layer entirely (based on applicationName for example).
            const bool configSuccess = GetConfig()->Init(createInfo->applicationInfo.applicationName);

            // initialize for audible feedback on config read-in
            GetAudioOut()->Init();
            if (!configSuccess)
                GetAudioOut()->Execute(feedback::Event::Error);
           
            bool enabled{false};
            GetConfig()->GetBool(Cfg::Enabled, enabled);
            m_bypassApiLayer = !enabled;

            if (m_bypassApiLayer) {
                Log(fmt::format("{} layer will be bypassed\n", LayerName));
                return XR_SUCCESS;
            }

            GetInput()->Init(createInfo->applicationInfo.applicationName);

            m_KeyboardOut = std::make_unique<KeyboardOutput>(KeyboardOutput());
            m_KeyboardOut->Init();

            for (uint32_t i = 0; i < createInfo->enabledApiLayerCount; i++) {
                TraceLoggingWrite(
                    g_traceProvider, "xrCreateInstance", TLArg(createInfo->enabledApiLayerNames[i], "ApiLayerName"));
            }
            for (uint32_t i = 0; i < createInfo->enabledExtensionCount; i++) {
                TraceLoggingWrite(
                    g_traceProvider, "xrCreateInstance", TLArg(createInfo->enabledExtensionNames[i], "ExtensionName"));
            }

            XrInstanceProperties instanceProperties = {XR_TYPE_INSTANCE_PROPERTIES};
            CHECK_XRCMD(OpenXrApi::xrGetInstanceProperties(GetXrInstance(), &instanceProperties));
            const auto runtimeName = fmt::format("{} {}.{}.{}",
                                                 instanceProperties.runtimeName,
                                                 XR_VERSION_MAJOR(instanceProperties.runtimeVersion),
                                                 XR_VERSION_MINOR(instanceProperties.runtimeVersion),
                                                 XR_VERSION_PATCH(instanceProperties.runtimeVersion));
            TraceLoggingWrite(g_traceProvider, "xrCreateInstance", TLArg(runtimeName.c_str(), "RuntimeName"));
            Log(fmt::format("Using OpenXR runtime: {}\n", runtimeName));

            // Initialize the composition & input framework factories.
            m_compositionFrameworkFactory = graphics::createCompositionFrameworkFactory(
                *createInfo, GetXrInstance(), m_xrGetInstanceProcAddr, graphics::CompositionApi::D3D11);
            m_inputFrameworkFactory =
                createInputFrameworkFactory(*createInfo,
                                                    GetXrInstance(),
                                                    m_xrGetInstanceProcAddr,
                                                    (InputMethod::MotionControllerSpatial |
                                                     InputMethod::MotionControllerButtons));

            // Needed by DirectXTex.
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);

            return XR_SUCCESS;
        }

        // https://www.khronos.org/registry/OpenXR/specs/1.0/html/xrspec.html#xrGetSystem
        XrResult xrGetSystem(XrInstance instance, const XrSystemGetInfo* getInfo, XrSystemId* systemId) override {
            if (getInfo->type != XR_TYPE_SYSTEM_GET_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            TraceLoggingWrite(g_traceProvider,
                              "xrGetSystem",
                              TLXArg(instance, "Instance"),
                              TLArg(xr::ToCString(getInfo->formFactor), "FormFactor"));

            const XrResult result = OpenXrApi::xrGetSystem(instance, getInfo, systemId);
            if (XR_SUCCEEDED(result) && getInfo->formFactor == XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY) {
                static bool wasSystemNameLogged = false;
                if (!wasSystemNameLogged) {
                    XrSystemProperties systemProperties{XR_TYPE_SYSTEM_PROPERTIES};
                    CHECK_XRCMD(OpenXrApi::xrGetSystemProperties(instance, *systemId, &systemProperties));
                    TraceLoggingWrite(g_traceProvider, "xrGetSystem", TLArg(systemProperties.systemName, "SystemName"));
                    Log(fmt::format("Using OpenXR system: {}\n", systemProperties.systemName));
                    wasSystemNameLogged = true;
                }
            }

            TraceLoggingWrite(g_traceProvider, "xrGetSystem", TLArg((int)*systemId, "SystemId"));

            return result;
        }

        XrResult xrCreateSession(XrInstance instance,
                                 const XrSessionCreateInfo* createInfo,
                                 XrSession* session) override {
            Log("xrCreateSession\n");
            if (createInfo->type != XR_TYPE_SESSION_CREATE_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            TraceLoggingWrite(g_traceProvider,
                              "xrCreateSession",
                              TLPArg(instance, "Instance"),
                              TLArg((int)createInfo->systemId, "SystemId"),
                              TLArg(createInfo->createFlags, "CreateFlags"));
            const XrResult result = OpenXrApi::xrCreateSession(instance, createInfo, session);
            if (XR_SUCCEEDED(result)) {
                // create view space
                constexpr XrReferenceSpaceCreateInfo viewSpaceCreateInfo{
                    XR_TYPE_REFERENCE_SPACE_CREATE_INFO, nullptr, XR_REFERENCE_SPACE_TYPE_VIEW, Pose::Identity()};
                if (const XrResult viewResult = xrCreateReferenceSpace(*session, &viewSpaceCreateInfo, &GetState()->m_ViewSpace);
                    XR_FAILED(viewResult)) {
                    ErrorLog(
                        "%s: unable to create reference view space: %s\n", __FUNCTION__, xr::ToCString(viewResult));
                }

                // create reference space.
                constexpr XrReferenceSpaceCreateInfo referenceSpaceCreateInfo{
                    XR_TYPE_REFERENCE_SPACE_CREATE_INFO, nullptr, XR_REFERENCE_SPACE_TYPE_LOCAL, Pose::Identity()};
                if (const XrResult refResult =
                        xrCreateReferenceSpace(*session, &referenceSpaceCreateInfo, &GetState()->m_Target.m_ReferenceSpace);
                    XR_FAILED(refResult)) {
                    ErrorLog(
                        "%s: unable to create reference local space: %s\n", __FUNCTION__, xr::ToCString(refResult));
                }

                // create stage space.
                constexpr XrReferenceSpaceCreateInfo stageSpaceCreateInfo{
                    XR_TYPE_REFERENCE_SPACE_CREATE_INFO, nullptr, XR_REFERENCE_SPACE_TYPE_STAGE, Pose::Identity()};
                if (const XrResult stageResult = xrCreateReferenceSpace(*session, &stageSpaceCreateInfo, &(GetState()->m_Target.m_StageSpace));
                    XR_FAILED(stageResult)) {
                    ErrorLog(
                        "%s: unable to create reference local space: %s\n", __FUNCTION__, xr::ToCString(stageResult));
                }

                TraceLoggingWrite(g_traceProvider, "xrCreateSession", TLPArg(*session, "Session"));
            }

            return result;
        }

        XrResult xrCreateReferenceSpace(XrSession session,
                                        const XrReferenceSpaceCreateInfo* createInfo,
                                        XrSpace* space) override {
            if (createInfo->type != XR_TYPE_REFERENCE_SPACE_CREATE_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }
            TraceLoggingWrite(g_traceProvider,
                              "xrCreateReferenceSpace",
                              TLPArg(session, "Session"),
                              TLArg(xr::ToCString(createInfo->referenceSpaceType), "ReferenceSpaceType"),
                              TLArg(xr::ToString(createInfo->poseInReferenceSpace).c_str(), "PoseInReferenceSpace"));
            if (XR_REFERENCE_SPACE_TYPE_LOCAL == createInfo->referenceSpaceType) {
                // TODO: adjust pose
            }

            const XrResult result = OpenXrApi::xrCreateReferenceSpace(session, createInfo, space);

            DebugLog("xrCreateReferenceSpace: %u type: %d \n", *space, createInfo->referenceSpaceType);
            if (XR_SUCCEEDED(result)) {
                if (XR_REFERENCE_SPACE_TYPE_VIEW == createInfo->referenceSpaceType) {
                    Log("creation of view space detected: %u\n", *space);
                    DebugLog("view pose: %s\n", xr::ToString(createInfo->poseInReferenceSpace).c_str());

                    // memorize view spaces
                    TraceLoggingWrite(g_traceProvider, "xrCreateReferenceSpace", TLArg("View_Space", "Added"));
                    m_ViewSpaces.insert(*space);
                } else if (XR_REFERENCE_SPACE_TYPE_LOCAL == createInfo->referenceSpaceType) {
                    Log("creation of local reference space detected: %u\n", *space);
                    DebugLog("local pose: %s\n", xr::ToString(createInfo->poseInReferenceSpace).c_str());
                    GetState()->m_Target.m_ReferenceSpace = *space;
                }
            }
            TraceLoggingWrite(g_traceProvider, "xrCreateReferenceSpace", TLPArg(*space, "Space"));

            return result;
        }

        XrResult xrLocateViews(XrSession session,
                               const XrViewLocateInfo* viewLocateInfo,
                               XrViewState* viewState,
                               uint32_t viewCapacityInput,
                               uint32_t* viewCountOutput,
                               XrView* views) override {
            if (viewLocateInfo->type != XR_TYPE_VIEW_LOCATE_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            DebugLog("xrLocateViews(%u): %u\n", viewLocateInfo->displayTime, viewLocateInfo->space);
            TraceLoggingWrite(g_traceProvider,
                              "xrLocateViews",
                              TLPArg(session, "Session"),
                              TLArg(xr::ToCString(viewLocateInfo->viewConfigurationType), "ViewConfigurationType"),
                              TLArg(viewLocateInfo->displayTime, "DisplayTime"),
                              TLPArg(viewLocateInfo->space, "Space"),
                              TLArg(viewCapacityInput, "ViewCapacityInput"));
            if (m_EyeOffsets.empty()) {
                // determine eye poses
                const XrViewLocateInfo offsetViewLocateInfo{viewLocateInfo->type,
                                                            nullptr,
                                                            viewLocateInfo->viewConfigurationType,
                                                            viewLocateInfo->displayTime,
                                                            GetState()->m_ViewSpace};

                if (XR_SUCCEEDED(OpenXrApi::xrLocateViews(
                        session, &offsetViewLocateInfo, viewState, viewCapacityInput, viewCountOutput, views))) {
                    for (uint32_t i = 0; i < *viewCountOutput; i++) {
                        m_EyeOffsets.push_back(views[i]);
                    }
                }
            }

            const XrResult result =
                OpenXrApi::xrLocateViews(session, viewLocateInfo, viewState, viewCapacityInput, viewCountOutput, views);
            TraceLoggingWrite(g_traceProvider, "xrLocateViews", TLArg(viewState->viewStateFlags, "ViewStateFlags"));

            if (CurrentAction::StartOverride == GetState()->m_Action) {
                m_OverrideActive = true;
                GetState()->m_Action = CurrentAction::IssueRecenter;
            }

            if (m_OverrideActive) {
                m_OriginalEyePose.clear();
                for (uint32_t i = 0; i < *viewCountOutput; i++) {
                    m_OriginalEyePose.push_back(views[i].pose);
                }

                Log("using target pose: %s\n", xr::ToString(GetState()->m_Target.m_Pose).c_str());
                for (uint32_t i = 0; i < *viewCountOutput; i++) {
                    // apply manipulation
                    views[i].pose = Pose::Multiply(m_EyeOffsets[i].pose, GetState()->m_Target.m_Pose);

                    TraceLoggingWrite(g_traceProvider,
                                      "xrLocateViews",
                                      TLArg(i, "Index"),
                                      TLArg(xr::ToString(views[i].pose).c_str(), "PoseAfter"));
                }
            }
            return result;
        }

        XrResult xrLocateSpace(XrSpace space, XrSpace baseSpace, XrTime time, XrSpaceLocation* location) override {
            if (location->type != XR_TYPE_SPACE_LOCATION) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            DebugLog("xrLocateSpace(%u): %u %u\n", time, space, baseSpace);
            TraceLoggingWrite(g_traceProvider,
                              "xrLocateSpace",
                              TLPArg(space, "Space"),
                              TLPArg(baseSpace, "BaseSpace"),
                              TLArg(time, "Time"));

            // determine original location
            const XrResult result = OpenXrApi::xrLocateSpace(space, baseSpace, time, location);
            if (XR_FAILED(result)) {
                ErrorLog("%s: xrLocateSpace failed: %d\n", __FUNCTION__, result);
                return result;
            }
            if (m_OverrideActive && isViewSpace(space)) {
                // TODO: manipulate view space location
            }

            return result;
        }

        // https://www.khronos.org/registry/OpenXR/specs/1.0/html/xrspec.html#xrEndFrame
        XrResult xrEndFrame(XrSession session, const XrFrameEndInfo* frameEndInfo) override {
            if (frameEndInfo->type != XR_TYPE_FRAME_END_INFO) {
                return XR_ERROR_VALIDATION_FAILURE;
            }

            TraceLoggingWrite(g_traceProvider,
                              "xrEndFrame",
                              TLXArg(session, "Session"),
                              TLArg(frameEndInfo->displayTime, "DisplayTime"),
                              TLArg(frameEndInfo->layerCount, "LayerCount"));

            XrFrameEndInfo chainFrameEndInfo = *frameEndInfo;
            std::vector<const XrCompositionLayerBaseHeader*> layers(
                chainFrameEndInfo.layers, chainFrameEndInfo.layers + chainFrameEndInfo.layerCount);
            XrCompositionLayerQuad overlay{XR_TYPE_COMPOSITION_LAYER_QUAD};
            XrCompositionLayerQuad cursor{XR_TYPE_COMPOSITION_LAYER_QUAD};
            bool needBlockApplicationInput = false;

            std::vector<const XrCompositionLayerBaseHeader*> resetLayers{};
            std::vector<XrCompositionLayerProjection*> resetProjectionLayers{};
            std::vector<std::vector<XrCompositionLayerProjectionView>*> resetViews{};

            for (auto layer : layers) {
                XrCompositionLayerBaseHeader* resetBaseHeader{nullptr};
                if (XR_TYPE_COMPOSITION_LAYER_PROJECTION == layer->type) {
                    auto* projectionLayer = reinterpret_cast<const XrCompositionLayerProjection*>(layer);

                    auto projectionViews = new std::vector<XrCompositionLayerProjectionView>{};
                    resetViews.push_back(projectionViews);
                    projectionViews->resize(projectionLayer->viewCount);
                    memcpy(projectionViews->data(),
                           projectionLayer->views,
                           projectionLayer->viewCount * sizeof(XrCompositionLayerProjectionView));

                    if (m_OverrideActive) {
                        for (uint32_t j = 0; j < projectionLayer->viewCount; j++) {
                            (*projectionViews)[j].pose = m_OriginalEyePose[j];
                        }
                    }
                    // create layer with reset view poses
                    const auto resetProjectionLayer = new XrCompositionLayerProjection{projectionLayer->type,
                                                                                       projectionLayer->next,
                                                                                       projectionLayer->layerFlags,
                                                                                       projectionLayer->space,
                                                                                       projectionLayer->viewCount,
                                                                                       projectionViews->data()};
                    resetProjectionLayers.push_back(resetProjectionLayer);
                    resetBaseHeader = reinterpret_cast<XrCompositionLayerBaseHeader*>(resetProjectionLayer);
                }
                if (resetBaseHeader) {
                    resetLayers.push_back(resetBaseHeader);
                } else {
                    resetLayers.push_back(layer);
                }
            }

            std::vector<XrCompositionLayerProjectionView> viewsForMarker{};

            // Handle the overlay.
            graphics::ICompositionFramework* composition =
                m_compositionFrameworkFactory->getCompositionFramework(session);
            IInputFramework* inputs = m_inputFrameworkFactory->getInputFramework(session);
            if (composition && GetState()->m_OverlayActive) {
                // TODO: refactor/outsource, add D3D12 compatibility?
                ID3D11Device* const device = composition->getCompositionDevice()->getNativeDevice<graphics::D3D11>();
                ID3D11DeviceContext* const context =
                    composition->getCompositionDevice()->getNativeContext<graphics::D3D11>();
                {
                    // draw marker
                    bool addMarker = false;
                    auto lastProjectionLayer = resetProjectionLayers.rbegin();
                    if (lastProjectionLayer != resetProjectionLayers.rend() && *lastProjectionLayer) {
                        // acquire last projection layer data
                        for (uint32_t eye = 0; eye < (*lastProjectionLayer)->viewCount; eye++) {
                            auto lastView = (*lastProjectionLayer)->views[eye];
                            XrCompositionLayerProjectionView view{
                                lastView.type, nullptr, lastView.pose, lastView.fov, lastView.subImage};
                            viewsForMarker.push_back(view);
                        }
                        addMarker = true;
                    }

                    for (size_t eye = 0; eye < viewsForMarker.size(); ++eye) {
                        auto& view = viewsForMarker[eye];
                        const XrRect2Di* viewPort = &view.subImage.imageRect;

                        if (m_MarkerSwapchains.size() <= eye) {
                            // create swapchain for marker
                            XrSwapchainCreateInfo markerInfo{
                                XR_TYPE_SWAPCHAIN_CREATE_INFO,
                                nullptr,
                                0,
                                XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT,
                                composition->getPreferredSwapchainFormatOnApplicationDevice(
                                    XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT),
                                1,
                                static_cast<uint32_t>(viewPort->extent.width),
                                static_cast<uint32_t>(viewPort->extent.height),
                                1,
                                1,
                                1};
                            m_MarkerSwapchains.push_back(composition->createSwapchain(
                                markerInfo, graphics::SwapchainMode::Write | graphics::SwapchainMode::Submit));

                            // create depth texture
                            markerInfo.usageFlags = XR_SWAPCHAIN_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
                            markerInfo.format = DXGI_FORMAT_D32_FLOAT;
                            m_MarkerDepthTexture = composition->getCompositionDevice()->createTexture(markerInfo);
                        }

                        auto markerImage = m_MarkerSwapchains[eye]->acquireImage();
                        ID3D11Texture2D* const rgbTexture =
                            markerImage->getTextureForWrite()->getNativeTexture<graphics::D3D11>();

                        const XrSwapchainCreateInfo& markerSwapchainCreateInfo =
                            m_MarkerSwapchains[eye]->getInfoOnCompositionDevice();

                        // Create an ephemeral render target view for the drawing.
                        ComPtr<ID3D11RenderTargetView> rtv;
                        D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
                        rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                        rtvDesc.Format = static_cast<DXGI_FORMAT>(markerSwapchainCreateInfo.format);
                        rtvDesc.Texture2DArray.ArraySize = 1;
                        rtvDesc.Texture2DArray.FirstArraySlice = -1;
                        rtvDesc.Texture2D.MipSlice = D3D11CalcSubresource(0, 0, 1);
                        CHECK_HRCMD(device->CreateRenderTargetView(rgbTexture, &rtvDesc, set(rtv)));

                        ComPtr<ID3D11DepthStencilView> depthStencil;
                        D3D11_DEPTH_STENCIL_VIEW_DESC depthDesc{};
                        depthDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                        depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
                        depthDesc.Texture2DArray.ArraySize = 1;
                        depthDesc.Texture2DArray.FirstArraySlice = -1;
                        depthDesc.Texture2D.MipSlice = D3D11CalcSubresource(0, 0, 1);
                        CHECK_HRCMD(device->CreateDepthStencilView(
                            m_MarkerDepthTexture->getNativeTexture<graphics::D3D11>(), &depthDesc, set(depthStencil)));

                        context->OMSetRenderTargets(1, rtv.GetAddressOf(), get(depthStencil));

                        const float background[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                        context->ClearRenderTargetView(rtv.Get(), background);

                        xr::math::ViewProjection viewProjection{};
                        viewProjection.Pose = view.pose;
                        viewProjection.Fov = view.fov;
                        viewProjection.NearFar = xr::math::NearFar{0.001f, 100.f};
                        composition->getCompositionDevice()->setViewProjection(viewProjection);

                        D3D11_VIEWPORT viewport{};
                        viewport.TopLeftX = static_cast<float>(viewPort->offset.x);
                        viewport.TopLeftY = static_cast<float>(viewPort->offset.y);
                        viewport.Width = static_cast<float>(viewPort->extent.width);
                        viewport.Height = static_cast<float>(viewPort->extent.height);
                        viewport.MaxDepth = 1.0f;
                        context->RSSetViewports(1, &viewport);

                        context->ClearDepthStencilView(get(depthStencil), D3D11_CLEAR_DEPTH, 1.f, 0);
                        composition->getCompositionDevice()->draw(GetState()->m_Target.m_Pose);

                        ID3D11RenderTargetView* nullRTV = nullptr;
                        context->OMSetRenderTargets(1, &nullRTV, nullptr);

                        m_MarkerSwapchains[eye]->releaseImage();
                        m_MarkerSwapchains[eye]->commitLastReleasedImage();

                        view.subImage = m_MarkerSwapchains[eye]->getSubImage();
                    }
                    if (addMarker) {
                        auto marker = new XrCompositionLayerProjection{
                            XR_TYPE_COMPOSITION_LAYER_PROJECTION,
                            nullptr,
                            (*lastProjectionLayer)->layerFlags | XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT,
                            (*lastProjectionLayer)->space,
                            (*lastProjectionLayer)->viewCount,
                            viewsForMarker.data()};

                        resetLayers.push_back(reinterpret_cast<XrCompositionLayerBaseHeader*>(marker));
                    }
                    
                }
                /* TODO reintegrate and add actual menu functionality
                SessionData* sessionData = composition->getSessionData<SessionData>();

                // First time: initialize the resources for the session.
                if (!sessionData) {
                    // Allocate storage for the state and initialize it.
                    composition->setSessionData(std::move(std::make_unique<SessionData>(*this, composition)));
                    sessionData = composition->getSessionData<SessionData>();
                }

                // Detect option button presses.
                const bool wasOptionButtonPressed = sessionData->wasOptionButtonPressed;
                sessionData->wasOptionButtonPressed =
                    inputs->getMotionControllerButtonState(Hands::Left, (MotionControllerButton::Menu));
                if (sessionData->wasOptionButtonPressed && !wasOptionButtonPressed) {
                    sessionData->overlayVisible = !sessionData->overlayVisible;
                }

                if (sessionData->overlayVisible) {
                    // Draw the overlay content.
                    const XrSwapchainCreateInfo& swapchainInfo =
                        sessionData->overlaySwapchain->getInfoOnCompositionDevice();
                    D3D11_RECT rect1, rect2;
                    graphics::ISwapchainImage* const acquiredImage = sessionData->overlaySwapchain->acquireImage();
                    {
                        ID3D11Texture2D* const surface =
                            acquiredImage->getTextureForWrite()->getNativeTexture<graphics::D3D11>();

                        // Create an ephemeral render target view for the drawing.
                        ComPtr<ID3D11RenderTargetView> rtv;
                        D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
                        rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                        rtvDesc.Format = static_cast<DXGI_FORMAT>(swapchainInfo.format);
                        rtvDesc.Texture2D.MipSlice = D3D11CalcSubresource(0, 0, 1);
                        CHECK_HRCMD(device->CreateRenderTargetView(surface, &rtvDesc, rtv.ReleaseAndGetAddressOf()));

                        // Draw to the surface.
                        // We keep the drawing code very simple for the sake of the exercise, but really any D3D11
                        // technique could be used.
                        ComPtr<ID3D11DeviceContext1> context1;
                        CHECK_HRCMD(context->QueryInterface(context1.ReleaseAndGetAddressOf()));
                        context1->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);

                        const float background[4] = {0.0f, 0.0f, 0.0f, 0.2f};
                        context1->ClearRenderTargetView(rtv.Get(), background);

                        rect1.left = 10;
                        rect1.top = 10;
                        rect1.right = swapchainInfo.width / 2 - 10;
                        rect1.bottom = swapchainInfo.height - 10;
                        context1->ClearView(rtv.Get(), Colors[sessionData->colorIndex1], &rect1, 1);

                        rect2.left = swapchainInfo.width / 2 + 10;
                        rect2.top = 10;
                        rect2.right = swapchainInfo.width - 10;
                        rect2.bottom = swapchainInfo.height - 10;
                        context1->ClearView(rtv.Get(), Colors[sessionData->colorIndex2], &rect2, 1);

                        ID3D11RenderTargetView* nullRTV = nullptr;
                        context1->OMSetRenderTargets(1, &nullRTV, nullptr);

                        sessionData->overlaySwapchain->releaseImage();
                        sessionData->overlaySwapchain->commitLastReleasedImage();
                    }

                    overlay.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                    overlay.subImage = sessionData->overlaySwapchain->getSubImage();

                    // Place the overlay.
                    // - Head-locked, since we are using XR_REFERENCE_SPACE_TYPE_VIEW;
                    // - 1m in front of the user, facing the user (no rotation);
                    // - 0.8m x 0.6m dimensions.
                    overlay.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                    overlay.pose = Pose::Translation({0.0f, 0.0f, -1.0f});
                    overlay.space = GetState()->m_ViewSpace;
                    overlay.size.width = 0.8f;
                    overlay.size.height = 0.6f;

                    // Append our overlay quad layer.
                    resetLayers.push_back(reinterpret_cast<XrCompositionLayerBaseHeader*>(&overlay));

                    // Handle the cursor.
                    XrPosef aimPose;
                    if (Pose::IsPoseValid(
                            inputs->locateMotionController(Hands::Left, GetState()->m_ViewSpace, aimPose))) {
                        // We will draw the cursor if and only if the controller aim hits close to the overlay (up
                        // to 200px on each corner) outside.
                        XrVector2f pixelsPerMeter = {overlay.subImage.imageRect.extent.width / overlay.size.width,
                                                     overlay.subImage.imageRect.extent.height / overlay.size.height};
                        XrPosef hitPose;
                        if (general::hitTest(aimPose,
                                             overlay.pose,
                                             {(overlay.subImage.imageRect.extent.width + 400) / pixelsPerMeter.x,
                                              (overlay.subImage.imageRect.extent.height + 400) / pixelsPerMeter.y},
                                             hitPose)) {
                            cursor.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
                            cursor.subImage = sessionData->cursorSwapchain->getSubImage();
                            cursor.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                            // Cursor position must not be centered on the cursor image, but instead top-left corner
                            // of the cursor image.
                            cursor.size.width = cursor.size.height = 0.1f;
                            cursor.pose.position =
                                hitPose.position + XrVector3f{cursor.size.width / 2.f, -cursor.size.height / 2.f, 0};
                            // Cursor orientation can be two options:
#if 1
                            // 1) We present the cursor facing the camera.
                            cursor.pose.orientation = Quaternion::Identity();
#else
                            // 2) We present the cursor stamped onto the overlay.
                            cursor.pose.orientation = overlay.pose.orientation;
#endif
                            cursor.space = overlay.space;
                            resetLayers.push_back(reinterpret_cast<XrCompositionLayerBaseHeader*>(&cursor));

                            // Block the application from receiving inputs.
                            needBlockApplicationInput = true;

                            // Handle cursor interactions. We do it here because we have all the information we
                            // need, but this code could be moved elsewhere.
                            //
                            // Reuse our hittest result above, and relocate it to be relative to the top-left corner
                            // of our overlay (like we used for drawing rect1 and rect2).
                            const POINT cursorPos = general::getUVCoordinates(
                                hitPose.position, overlay.pose, overlay.size, overlay.subImage.imageRect.extent);

                            // Detect trigger presses.
                            const bool wasTriggeredPressed = sessionData->wasTriggeredPressed;
                            sessionData->wasTriggeredPressed =
                                inputs->getMotionControllerButtonState(Hands::Left, (MotionControllerButton::Select));
                            if (sessionData->wasTriggeredPressed && !wasTriggeredPressed) {
                                // Determine if we clicked either rectangles.
                                if (cursorPos.x > rect1.left && cursorPos.x < rect1.right && cursorPos.y > rect1.top &&
                                    cursorPos.y < rect1.bottom) {
                                    sessionData->colorIndex1 = (sessionData->colorIndex1 + 1) % std::size(Colors);
                                }
                                if (cursorPos.x > rect2.left && cursorPos.x < rect2.right && cursorPos.y > rect2.top &&
                                    cursorPos.y < rect2.bottom) {
                                    sessionData->colorIndex2 = (sessionData->colorIndex2 + 1) % std::size(Colors);
                                }
                            }
                        } else {
                            sessionData->wasTriggeredPressed = false;
                        }
                    }
                }*/
            }

            if (CurrentAction::WaitForRecenter == GetState()->m_Action) {
                if (!m_WaitedForRecenter) {
                    m_WaitedForRecenter = true;
                } else {
                    m_OverrideActive = false;
                    m_WaitedForRecenter = false;
                    GetState()->m_Action = CurrentAction::None;
                }

            }

            // Initialize target position
            GetState()->m_Target.Init(frameEndInfo->displayTime);

            // Handle keyboard input
            GetInput()->HandleKeyboardInput(frameEndInfo->displayTime);

            // Make sure we never leave application inputs blocked for no reason.
            inputs->blockApplicationInput(needBlockApplicationInput);

            XrFrameEndInfo resetFrameEndInfo{chainFrameEndInfo.type,
                                             chainFrameEndInfo.next,
                                             chainFrameEndInfo.displayTime,
                                             chainFrameEndInfo.environmentBlendMode,
                                             static_cast<uint32_t>(resetLayers.size()),
                                             resetLayers.data()};

            const XrResult result = OpenXrApi::xrEndFrame(session, &resetFrameEndInfo);

            // clean up memory
            for (auto projection : resetProjectionLayers) {
                delete projection;
            }
            for (auto views : resetViews) {
                delete views;
            }

            // send recenter command if necessary
            m_KeyboardOut->SendRecenterCommand();

            return result;
        }

      private:
        struct SessionData : graphics::ICompositionSessionData {
            SessionData(OpenXrApi& openxr, graphics::ICompositionFramework* composition) : m_openxr(openxr) {
                // Create a swapchain for the overlay.
                XrSwapchainCreateInfo overlaySwapchainInfo{XR_TYPE_SWAPCHAIN_CREATE_INFO};
                overlaySwapchainInfo.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
                overlaySwapchainInfo.arraySize = 1;
                overlaySwapchainInfo.width = 512;
                overlaySwapchainInfo.height = 512;
                overlaySwapchainInfo.format =
                    composition->getPreferredSwapchainFormatOnApplicationDevice(overlaySwapchainInfo.usageFlags);
                overlaySwapchainInfo.mipCount = overlaySwapchainInfo.sampleCount = overlaySwapchainInfo.faceCount = 1;
                overlaySwapchain = composition->createSwapchain(
                    overlaySwapchainInfo, graphics::SwapchainMode::Write | graphics::SwapchainMode::Submit);

                // Create the cursor.
                {
                    ID3D11Device* const device =
                        composition->getCompositionDevice()->getNativeDevice<graphics::D3D11>();

                    auto image = std::make_unique<DirectX::ScratchImage>();
                    CHECK_HRCMD(DirectX::LoadFromWICFile(
                        (dllHome / L"cursor.png").c_str(), DirectX::WIC_FLAGS_NONE, nullptr, *image));

                    ComPtr<ID3D11Resource> cursorTexture;
                    CHECK_HRCMD(DirectX::CreateTexture(
                        device, image->GetImages(), 1, image->GetMetadata(), cursorTexture.ReleaseAndGetAddressOf()));

                    XrSwapchainCreateInfo cursorSwapchainInfo{XR_TYPE_SWAPCHAIN_CREATE_INFO};
                    cursorSwapchainInfo.createFlags = XR_SWAPCHAIN_CREATE_STATIC_IMAGE_BIT;
                    cursorSwapchainInfo.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
                    cursorSwapchainInfo.arraySize = 1;
                    cursorSwapchainInfo.format = static_cast<int64_t>(image->GetMetadata().format);
                    cursorSwapchainInfo.width = static_cast<int32_t>(image->GetMetadata().width);
                    cursorSwapchainInfo.height = static_cast<int32_t>(image->GetMetadata().height);
                    cursorSwapchainInfo.mipCount = cursorSwapchainInfo.sampleCount = cursorSwapchainInfo.faceCount = 1;
                    cursorSwapchain = composition->createSwapchain(
                        cursorSwapchainInfo, graphics::SwapchainMode::Write | graphics::SwapchainMode::Submit);

                    // Draw our static content.
                    graphics::ISwapchainImage* const acquiredImage = cursorSwapchain->acquireImage();
                    {
                        ID3D11DeviceContext* const context =
                            composition->getCompositionDevice()->getNativeContext<graphics::D3D11>();
                        ID3D11Texture2D* const surface =
                            acquiredImage->getTextureForWrite()->getNativeTexture<graphics::D3D11>();

                        context->CopyResource(surface, cursorTexture.Get());
                    }
                    cursorSwapchain->releaseImage();
                    cursorSwapchain->commitLastReleasedImage();
                    
                }
            }

            std::shared_ptr<graphics::ISwapchain> overlaySwapchain;
            bool overlayVisible{false};
            std::shared_ptr<graphics::ISwapchain> cursorSwapchain;
            bool wasTriggeredPressed{false};
            bool wasOptionButtonPressed{false};
            uint32_t colorIndex1{0};
            uint32_t colorIndex2{1};

          private:
            OpenXrApi& m_openxr;
        };

        bool isViewSpace(XrSpace space) const {
            return m_ViewSpaces.contains(space);
        }

        std::vector<std::shared_ptr<graphics::ISwapchain>> m_MarkerSwapchains;
        std::shared_ptr<graphics::IGraphicsTexture> m_MarkerDepthTexture;

        bool m_bypassApiLayer{false};

        bool m_OverrideActive{false};
        bool m_WaitedForRecenter{false};

        std::set<XrSpace> m_ViewSpaces{};
        std::vector<XrView> m_EyeOffsets{};
        std::vector<XrPosef> m_OriginalEyePose;
        
        std::unique_ptr<KeyboardOutput> m_KeyboardOut{};

        std::shared_ptr<graphics::ICompositionFrameworkFactory> m_compositionFrameworkFactory;
        std::shared_ptr<IInputFrameworkFactory> m_inputFrameworkFactory;
    };

    // This method is required by the framework to instantiate your OpenXrApi implementation.
    OpenXrApi* GetInstance() {
        if (!g_instance) {
            g_instance = std::make_unique<OpenXrLayer>();
        }
        return g_instance.get();
    }

} // namespace openxr_api_layer

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH:
        TraceLoggingRegister(openxr_api_layer::log::g_traceProvider);
        break;

    case DLL_PROCESS_DETACH:
        TraceLoggingUnregister(openxr_api_layer::log::g_traceProvider);
        break;

    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        break;
    }
    return TRUE;
}
