#include "MathTypes.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace uvr {
namespace {

constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kRadToDeg = 180.0f / std::numbers::pi_v<float>;

Eigen::Quaternionf toEigen(const Quat& q) {
    Eigen::Quaternionf eq(q.w, q.x, q.y, q.z);
    if (eq.squaredNorm() < 1e-12f) {
        return Eigen::Quaternionf::Identity();
    }
    return eq.normalized();
}

Quat fromEigen(const Eigen::Quaternionf& eq) {
    Eigen::Quaternionf n = (eq.squaredNorm() < 1e-12f) ? Eigen::Quaternionf::Identity() : eq.normalized();
    // Canonicalize hemisphere so w >= 0 for consistent serialization and comparisons.
    if (n.w() < 0.0f) {
        n.coeffs() = -n.coeffs();
    }
    return Quat{n.w(), n.x(), n.y(), n.z()};
}

Eigen::Vector3f toEigen(const Vec3& v) {
    return Eigen::Vector3f(v.x, v.y, v.z);
}

Vec3 fromEigen(const Eigen::Vector3f& v) {
    return Vec3{v.x(), v.y(), v.z()};
}

Eigen::Isometry3f toIsometry(const Pose& pose) {
    Eigen::Isometry3f iso = Eigen::Isometry3f::Identity();
    iso.linear() = toEigen(pose.orientation).toRotationMatrix();
    iso.translation() = toEigen(pose.position);
    return iso;
}

Pose fromIsometry(const Eigen::Isometry3f& iso) {
    Pose p;
    p.position = fromEigen(iso.translation());
    p.orientation = fromEigen(Eigen::Quaternionf(iso.rotation()));
    return p;
}

} // namespace

Quat normalize(const Quat& q) {
    return fromEigen(toEigen(q));
}

Quat eulerDegreesToQuat(const EulerDegrees& deg) {
    const Eigen::AngleAxisf ry(deg.yawY * kDegToRad, Eigen::Vector3f::UnitY());
    const Eigen::AngleAxisf rx(deg.pitchX * kDegToRad, Eigen::Vector3f::UnitX());
    const Eigen::AngleAxisf rz(deg.rollZ * kDegToRad, Eigen::Vector3f::UnitZ());
    // Intrinsic YXZ order: R = Ry(yaw) * Rx(pitch) * Rz(roll).
    // Keeps Yaw and Roll continuous across [-180, +180] with zero +-90 degree flip.
    return fromEigen(Eigen::Quaternionf(ry * rx * rz));
}

EulerDegrees quatToEulerDegrees(const Quat& q) {
    // Direct extraction for R = Ry(yaw) * Rx(pitch) * Rz(roll):
    //   R(0,2) =  sin(yaw) * cos(pitch)
    //   R(2,2) =  cos(yaw) * cos(pitch)
    //   R(1,2) = -sin(pitch)
    //   R(1,0) =  cos(pitch) * sin(roll)
    //   R(1,1) =  cos(pitch) * cos(roll)
    const Eigen::Matrix3f r = toEigen(q).toRotationMatrix();
    const float sp = std::clamp(-r(1, 2), -1.0f, 1.0f);
    const float pitch = std::asin(sp);

    float yaw = 0.0f;
    float roll = 0.0f;
    if (std::abs(sp) < 0.99999f) {
        yaw = std::atan2(r(0, 2), r(2, 2));
        roll = std::atan2(r(1, 0), r(1, 1));
    } else {
        // Straight up/down gimbal pole: preserve yaw from column 0, zero roll.
        yaw = std::atan2(-r(2, 0), r(0, 0));
        roll = 0.0f;
    }

    return EulerDegrees{
        pitch * kRadToDeg,
        yaw * kRadToDeg,
        roll * kRadToDeg,
    };
}

Mat34 poseToMat34(const Pose& pose) {
    const Eigen::Isometry3f iso = toIsometry(pose);
    const Eigen::Matrix4f m = iso.matrix();
    Mat34 out;
    for (size_t row = 0; row < 3; ++row) {
        for (size_t col = 0; col < 4; ++col) {
            out.m[row][col] = m(static_cast<Eigen::Index>(row), static_cast<Eigen::Index>(col));
        }
    }
    return out;
}

Pose mat34ToPose(const Mat34& mat) {
    Eigen::Matrix3f linear;
    for (size_t row = 0; row < 3; ++row) {
        for (size_t col = 0; col < 3; ++col) {
            linear(static_cast<Eigen::Index>(row), static_cast<Eigen::Index>(col)) = mat.m[row][col];
        }
    }
    // Orthonormalize via polar/SVD projection in case input matrix has slight drift or uniform scale.
    Eigen::JacobiSVD<Eigen::Matrix3f> svd(linear, Eigen::ComputeFullU | Eigen::ComputeFullV);
    Eigen::Matrix3f rot = svd.matrixU() * svd.matrixV().transpose();
    if (rot.determinant() < 0.0f) {
        Eigen::Matrix3f u = svd.matrixU();
        u.col(2) *= -1.0f;
        rot = u * svd.matrixV().transpose();
    }

    Pose out;
    out.position = Vec3{mat.m[0][3], mat.m[1][3], mat.m[2][3]};
    out.orientation = fromEigen(Eigen::Quaternionf(rot));
    return out;
}

Pose invertPose(const Pose& pose) {
    return fromIsometry(toIsometry(pose).inverse());
}

Pose composePose(const Pose& parent, const Pose& child) {
    return fromIsometry(toIsometry(parent) * toIsometry(child));
}

Pose relativePose(const Pose& parentWorld, const Pose& childWorld) {
    return fromIsometry(toIsometry(parentWorld).inverse() * toIsometry(childWorld));
}

Vec3 transformPoint(const Pose& pose, const Vec3& localPoint) {
    return fromEigen(toIsometry(pose) * toEigen(localPoint));
}

Vec3 worldToLocalPoint(const Pose& frameWorld, const Vec3& worldPoint) {
    return fromEigen(toIsometry(frameWorld).inverse() * toEigen(worldPoint));
}

Pose computePanelPoseInFrontOfViewer(const Pose& viewerWorldPose, float distanceMeters, float rightOffsetMeters,
                                     float upOffsetMeters) {
    const Vec3 forwardTip = transformPoint(viewerWorldPose, Vec3{0.0f, 0.0f, -1.0f});
    float fx = forwardTip.x - viewerWorldPose.position.x;
    float fz = forwardTip.z - viewerWorldPose.position.z;
    const float horizLen = std::hypot(fx, fz);
    if (horizLen < 1e-4f) {
        fx = 0.0f;
        fz = -1.0f;
    } else {
        fx /= horizLen;
        fz /= horizLen;
    }

    // Right vector in right-handed Y-up coordinates: forward x up = (fx, 0, fz) x (0, 1, 0) = (-fz, 0, fx).
    const float rx = -fz;
    const float rz = fx;

    const float dist = std::clamp(distanceMeters, 0.25f, 5.0f);
    Pose panel;
    panel.position = Vec3{
        viewerWorldPose.position.x + fx * dist + rx * rightOffsetMeters,
        viewerWorldPose.position.y + upOffsetMeters,
        viewerWorldPose.position.z + fz * dist + rz * rightOffsetMeters,
    };

    // Panel local +Z faces back toward the viewer's position horizontally.
    const float toViewerX = viewerWorldPose.position.x - panel.position.x;
    const float toViewerZ = viewerWorldPose.position.z - panel.position.z;
    const float yawRad = std::atan2(toViewerX, toViewerZ);
    const Eigen::AngleAxisf yawRot(yawRad, Eigen::Vector3f::UnitY());
    panel.orientation = fromEigen(Eigen::Quaternionf(yawRot));
    return panel;
}

} // namespace uvr
