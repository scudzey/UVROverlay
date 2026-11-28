#pragma once

#include <array>

namespace uvr {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Unit quaternion (w, x, y, z) representing 3D orientation without gimbal lock.
struct Quat {
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Intrinsic YXZ Euler angles (Yaw -> Pitch -> Roll) in degrees for desktop/VR UI controls.
// Yaw and Roll span [-180, 180] continuously without flipping at +-90; Pitch spans [-89, 89].
struct EulerDegrees {
    float pitchX = 0.0f;
    float yawY = 0.0f;
    float rollZ = 0.0f;
};

// Rigid-body 3D pose in right-handed meters (matches OpenVR / OpenXR conventions).
struct Pose {
    Vec3 position{};
    Quat orientation{};
};

// Row-major 3x4 rigid-body transform matrix for backend marshaling.
struct Mat34 {
    std::array<std::array<float, 4>, 3> m{{
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f, 0.0f},
    }};
};

Quat normalize(const Quat& q);
Quat eulerDegreesToQuat(const EulerDegrees& deg);
EulerDegrees quatToEulerDegrees(const Quat& q);

Mat34 poseToMat34(const Pose& pose);
Pose mat34ToPose(const Mat34& mat);

Pose invertPose(const Pose& pose);
Pose composePose(const Pose& parent, const Pose& child);
Pose relativePose(const Pose& parentWorld, const Pose& childWorld);

Vec3 transformPoint(const Pose& pose, const Vec3& localPoint);
Vec3 worldToLocalPoint(const Pose& frameWorld, const Vec3& worldPoint);

// Computes an upright world pose distanceMeters ahead of viewerWorldPose along horizontal forward,
// optionally shifted right/up in the viewer's horizontal frame, facing directly back toward the viewer.
Pose computePanelPoseInFrontOfViewer(const Pose& viewerWorldPose, float distanceMeters, float rightOffsetMeters = 0.0f,
                                     float upOffsetMeters = 0.0f);

} // namespace uvr
