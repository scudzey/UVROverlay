#include "InteractionController.h"

#include <gtest/gtest.h>

namespace uvr {
namespace {

OverlayInteractionTarget makeWorldTarget(OverlayId id, Vec3 pos, float width = 1.0f) {
    OverlayInteractionTarget t;
    t.id = id;
    t.state.id = id;
    t.state.anchor = TrackingAnchor::World;
    t.state.widthMeters = width;
    t.state.aspectRatio = 2.0f; // height = width / 2 = 0.5m (halfH = 0.25m)
    t.state.alpha = 0.8f;
    t.state.visible = true;
    t.worldPose = Pose{pos, Quat{}};
    t.state.pose = t.worldPose;
    return t;
}

TEST(InteractionControllerTest, HitTestRespectsWidthAspectAndDepth) {
    const Pose pose{Vec3{0.0f, 1.5f, -1.0f}, Quat{}};
    EXPECT_TRUE(InteractionController::isPointInsideOverlay(pose, 1.0f, 2.0f, Vec3{0.4f, 1.6f, -1.05f}));
    EXPECT_FALSE(InteractionController::isPointInsideOverlay(pose, 1.0f, 2.0f, Vec3{0.6f, 1.5f, -1.0f}));
    EXPECT_FALSE(InteractionController::isPointInsideOverlay(pose, 1.0f, 2.0f, Vec3{0.0f, 1.85f, -1.0f}));
    EXPECT_FALSE(InteractionController::isPointInsideOverlay(pose, 1.0f, 2.0f, Vec3{0.0f, 1.5f, -1.25f}));
}

TEST(InteractionControllerTest, HoverEnterFiresHapticOnCorrectHandOnlyOnce) {
    InteractionController ic;
    auto targets = std::vector{makeWorldTarget(1, Vec3{0.0f, 1.5f, -1.0f})};

    ControllerActionState left{};
    ControllerActionState right{};
    right.poseValid = true;
    right.worldPose = Pose{Vec3{0.1f, 1.5f, -1.0f}, Quat{}};

    auto r1 = ic.update(left, right, targets, nullptr);
    ASSERT_EQ(r1.haptics.size(), 1u);
    EXPECT_EQ(r1.haptics[0].hand, HandSide::Right);

    // Staying inside should not spam haptics every frame.
    auto r2 = ic.update(left, right, targets, nullptr);
    EXPECT_TRUE(r2.haptics.empty());
}

TEST(InteractionControllerTest, GrabPreservesInitialOffsetAndRespectsMoveLock) {
    InteractionController ic;
    auto targets = std::vector{makeWorldTarget(1, Vec3{0.0f, 1.5f, -1.0f})};

    ControllerActionState left{};
    left.poseValid = true;
    left.worldPose = Pose{Vec3{0.2f, 1.5f, -1.0f}, Quat{}};
    left.grabHeld = true;
    ControllerActionState right{};

    // Initial grab: overlay should remain at its initial position (offset preserved).
    auto r1 = ic.update(left, right, targets, nullptr);
    ASSERT_EQ(r1.mutations.size(), 1u);
    ASSERT_TRUE(r1.mutations[0].newPose.has_value());
    EXPECT_NEAR(r1.mutations[0].newPose->position.x, 0.0f, 1e-4f);

    // Move controller +0.5m on X: overlay follows by +0.5m on X.
    left.worldPose.position.x = 0.7f;
    auto r2 = ic.update(left, right, targets, nullptr);
    ASSERT_EQ(r2.mutations.size(), 1u);
    EXPECT_NEAR(r2.mutations[0].newPose->position.x, 0.5f, 1e-4f);

    // Locking movement prevents further grab mutations.
    targets[0].state.moveLocked = true;
    left.worldPose.position.x = 1.2f;
    auto r3 = ic.update(left, right, targets, nullptr);
    EXPECT_TRUE(r3.mutations.empty());
}

TEST(InteractionControllerTest, CycleAnchorDebouncesAndPreservesWorldPose) {
    InteractionController ic;
    OverlayInteractionTarget t = makeWorldTarget(1, Vec3{0.3f, 1.4f, -0.8f});
    t.state.anchor = TrackingAnchor::RightHand; // Next anchor is World!
    std::vector<OverlayInteractionTarget> targets{t};

    ControllerActionState left{};
    left.poseValid = true;
    left.worldPose = Pose{Vec3{0.3f, 1.4f, -0.8f}, Quat{}};
    left.cycleAnchorPressed = true;
    ControllerActionState right{};

    auto r1 = ic.update(left, right, targets, nullptr);
    ASSERT_EQ(r1.mutations.size(), 1u);
    ASSERT_TRUE(r1.mutations[0].newAnchor.has_value());
    EXPECT_EQ(*r1.mutations[0].newAnchor, TrackingAnchor::World);
    ASSERT_TRUE(r1.mutations[0].newPose.has_value());
    EXPECT_NEAR(r1.mutations[0].newPose->position.x, 0.3f, 1e-4f);
    EXPECT_NEAR(r1.mutations[0].newPose->position.y, 1.4f, 1e-4f);
    EXPECT_NEAR(r1.mutations[0].newPose->position.z, -0.8f, 1e-4f);

    // Holding button on next frame must not trigger again.
    auto r2 = ic.update(left, right, targets, nullptr);
    EXPECT_TRUE(r2.mutations.empty());
}

TEST(InteractionControllerTest, AdjustQuadrantsModifyWidthAndAlpha) {
    InteractionController ic;
    auto targets = std::vector{makeWorldTarget(1, Vec3{0.0f, 1.5f, -1.0f}, 1.0f)};

    ControllerActionState left{};
    left.poseValid = true;
    left.worldPose = Pose{Vec3{0.0f, 1.5f, -1.0f}, Quat{}};
    left.adjustPressed = true;
    left.adjustAxis = Vec2{0.8f, 0.8f}; // Top-right: increase width
    ControllerActionState right{};

    auto r1 = ic.update(left, right, targets, nullptr);
    ASSERT_EQ(r1.mutations.size(), 1u);
    ASSERT_TRUE(r1.mutations[0].newWidthMeters.has_value());
    EXPECT_NEAR(*r1.mutations[0].newWidthMeters, 1.05f, 1e-4f);

    // Release and press bottom-left: decrease alpha
    left.adjustPressed = false;
    ic.update(left, right, targets, nullptr);
    left.adjustPressed = true;
    left.adjustAxis = Vec2{-0.8f, -0.8f};
    auto r2 = ic.update(left, right, targets, nullptr);
    ASSERT_EQ(r2.mutations.size(), 1u);
    ASSERT_TRUE(r2.mutations[0].newAlpha.has_value());
    EXPECT_NEAR(*r2.mutations[0].newAlpha, 0.75f, 1e-4f);
}

} // namespace
} // namespace uvr
