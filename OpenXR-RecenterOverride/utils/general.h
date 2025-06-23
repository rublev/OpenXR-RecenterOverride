// Copyright (c) 2025 rublev
// All Rights Reserved


#pragma once

namespace xr::math {

    static inline XrVector3f Cross(const XrVector3f& a, const XrVector3f& b) {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x,
        };
    }

} // namespace xr::math

namespace openxr_api_layer::utils::general {

    struct ITimer {
        virtual ~ITimer() = default;

        virtual void start() = 0;
        virtual void stop() = 0;

        virtual uint64_t query() const = 0;
    };

    std::shared_ptr<ITimer> createTimer();

    static inline bool startsWith(const std::string& str, const std::string& substr) {
        return str.find(substr) == 0;
    }

    static inline bool endsWith(const std::string& str, const std::string& substr) {
        const auto pos = str.find(substr);
        return pos != std::string::npos && pos == str.size() - substr.size();
    }

    // Both ray and quadCenter poses must be located using the same base space.
    bool hitTest(const XrPosef& ray, const XrPosef& quadCenter, const XrExtent2Df& quadSize, XrPosef& hitPose);

    // Get UV coordinates for a point on quad.
    XrVector2f getUVCoordinates(const XrVector3f& point, const XrPosef& quadCenter, const XrExtent2Df& quadSize);
    static inline POINT getUVCoordinates(const XrVector3f& point,
                                         const XrPosef& quadCenter,
                                         const XrExtent2Df& quadSize,
                                         const XrExtent2Di& quadPixelSize) {
        const XrVector2f uv = getUVCoordinates(point, quadCenter, quadSize);
        return {static_cast<LONG>(uv.x * quadPixelSize.width), static_cast<LONG>(uv.y * quadPixelSize.height)};
    }

    XrVector3f GetForwardVector(const XrQuaternionf& quaternion, bool inverted);
    XrQuaternionf GetYawRotation(const XrVector3f& forward, float yawAdjustment, bool upsideDown);
    float GetYawAngle(const XrVector3f& forward);

    constexpr float floatPi{static_cast<float>(M_PI)};
    constexpr float angleToRadian{floatPi / 180.0f};

    std::string LastErrorMsg();

} // namespace openxr_api_layer::utils::general
