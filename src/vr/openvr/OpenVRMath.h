#pragma once

#include "MathTypes.h"

#include <openvr.h>

namespace uvr::openvr {

inline vr::HmdMatrix34_t toOpenVRMatrix(const Pose& pose) {
    const Mat34 mat = poseToMat34(pose);
    vr::HmdMatrix34_t out{};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            out.m[row][col] = mat.m[static_cast<size_t>(row)][static_cast<size_t>(col)];
        }
    }
    return out;
}

inline Pose fromOpenVRMatrix(const vr::HmdMatrix34_t& m) {
    Mat34 mat{};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            mat.m[static_cast<size_t>(row)][static_cast<size_t>(col)] = m.m[row][col];
        }
    }
    return mat34ToPose(mat);
}

} // namespace uvr::openvr
