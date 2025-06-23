// Copyright (c) 2025 rublev
// All Rights Reserved


#include "pch.h"

#include "general.h"

namespace {

    using namespace DirectX;

    // Taken from
    // https://github.com/microsoft/OpenXR-MixedReality/blob/main/samples/SceneUnderstandingUwp/Scene_Placement.cpp
    bool XM_CALLCONV rayIntersectQuad(DirectX::FXMVECTOR rayPosition,
                                      DirectX::FXMVECTOR rayDirection,
                                      DirectX::FXMVECTOR v0,
                                      DirectX::FXMVECTOR v1,
                                      DirectX::FXMVECTOR v2,
                                      DirectX::FXMVECTOR v3,
                                      XrPosef* hitPose,
                                      float& distance) {
        // Not optimal. Should be possible to determine which triangle to test.
        bool hit = TriangleTests::Intersects(rayPosition, rayDirection, v0, v1, v2, distance);
        if (!hit) {
            hit = TriangleTests::Intersects(rayPosition, rayDirection, v3, v2, v0, distance);
        }
        if (hit && hitPose != nullptr) {
            FXMVECTOR hitPosition = XMVectorAdd(rayPosition, XMVectorScale(rayDirection, distance));
            FXMVECTOR plane = XMPlaneFromPoints(v0, v2, v1);

            // p' = p - (n . p + d) * n
            // Project the ray position onto the plane
            float t = XMVectorGetX(XMVector3Dot(plane, rayPosition)) + XMVectorGetW(plane);
            FXMVECTOR projPoint = XMVectorSubtract(rayPosition, XMVectorMultiply(XMVectorSet(t, t, t, 0), plane));

            // From the projected ray position, look towards the hit position and make the plane's normal "up"
            FXMVECTOR forward = XMVectorSubtract(hitPosition, projPoint);
            XMMATRIX virtualToGazeOrientation = XMMatrixLookToRH(hitPosition, forward, plane);
            xr::math::StoreXrPose(hitPose, XMMatrixInverse(nullptr, virtualToGazeOrientation));
        }
        return hit;
    }

} // namespace

namespace openxr_api_layer::utils::general {
    using namespace DirectX;
    using namespace xr::math;

    bool hitTest(const XrPosef& ray, const XrPosef& quadCenter, const XrExtent2Df& quadSize, XrPosef& hitPose) {
        using namespace DirectX;

        // Taken from
        // https://github.com/microsoft/OpenXR-MixedReality/blob/main/samples/SceneUnderstandingUwp/Scene_Placement.cpp

        // Clockwise order
        const float halfWidth = quadSize.width / 2.0f;
        const float halfHeight = quadSize.height / 2.0f;
        auto v0 = XMVectorSet(-halfWidth, -halfHeight, 0, 1);
        auto v1 = XMVectorSet(-halfWidth, halfHeight, 0, 1);
        auto v2 = XMVectorSet(halfWidth, halfHeight, 0, 1);
        auto v3 = XMVectorSet(halfWidth, -halfHeight, 0, 1);
        const auto matrix = xr::math::LoadXrPose(quadCenter);
        v0 = XMVector4Transform(v0, matrix);
        v1 = XMVector4Transform(v1, matrix);
        v2 = XMVector4Transform(v2, matrix);
        v3 = XMVector4Transform(v3, matrix);

        XMVECTOR rayPosition = xr::math::LoadXrVector3(ray.position);

        const auto forward = XMVectorSet(0, 0, -1, 0);
        const auto rotation = xr::math::LoadXrQuaternion(ray.orientation);
        XMVECTOR rayDirection = XMVector3Rotate(forward, rotation);

        float distance = 0.0f;
        return rayIntersectQuad(rayPosition, rayDirection, v0, v1, v2, v3, &hitPose, distance);
    }

    // https://gamedev.stackexchange.com/questions/136652/uv-world-mapping-in-shader-with-unity/136720#136720
    XrVector2f getUVCoordinates(const XrVector3f& point, const XrPosef& quadCenter, const XrExtent2Df& quadSize) {
        using namespace xr::math;

        const XrVector3f normal =
            Pose::Multiply(Pose::MakePose(quadCenter.orientation, XrVector3f{}), Pose::Translation({0, 0, 1})).position;

        XrVector3f uDirection, vDirection;
        vDirection = {0, 0, 1};
        if (std::abs(normal.y) < 1.0f) {
            vDirection = Normalize(XrVector3f{0, 1, 0} - normal.y * normal);
        }

        uDirection = Normalize(Cross(normal, vDirection));

        return {
            (-Dot(uDirection, point) + (quadSize.width / 2.f)) / quadSize.width,
            (-Dot(vDirection, point) + (quadSize.height / 2.f)) / quadSize.height,
        };
    }

    XrVector3f GetForwardVector(const XrQuaternionf& quaternion, bool inverted) {
        XrVector3f forward;
        xr::math::StoreXrVector3(&forward,
                                 DirectX::XMVector3Rotate(LoadXrVector3(XrVector3f{0.0f, 0.0f, inverted ? 1.0f : -1.0f}),
                                                          LoadXrQuaternion(quaternion)));
        forward.y = 0;
        return Normalize(forward);
    }

    XrQuaternionf GetYawRotation(const XrVector3f& forward, float yawAdjustment, bool upsideDown) {
        XrQuaternionf rotation{};
        StoreXrQuaternion(&rotation,
                          DirectX::XMQuaternionRotationRollPitchYaw(
                              0.0f, GetYawAngle(forward) + yawAdjustment, upsideDown ? floatPi : 0.0f));
        return rotation;
    }

    float GetYawAngle(const XrVector3f& forward) {
        return atan2f(forward.x, forward.z);
    }

    std::string LastErrorMsg() {
        if (const DWORD error = GetLastError()) {
            LPVOID buffer;
            if (const DWORD bufLen = FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                                   nullptr,
                                                   error,
                                                   MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                                   reinterpret_cast<LPTSTR>(&buffer),
                                                   0,
                                                   nullptr)) {
                const auto lpStr = static_cast<LPCSTR>(buffer);
                const std::string result(lpStr, lpStr + bufLen);
                LocalFree(buffer);
                return std::to_string(error) + " - " + result;
            }
        }
        return "0";
    }

} // namespace openxr_api_layer::utils::general
