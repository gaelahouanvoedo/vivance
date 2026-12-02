#pragma once

// Pose d'un personnage assemblé utile à la prise des objets (live/HeldProps), dans son repère en mètres : mode vie
// (LiveMode::updateGrip) et photos de contrôle des prises (--prises).

#include "cas/CharacterAssembly.hpp"
#include "live/HeldProps.hpp"

namespace afl::game::live {

inline BodyPose bodyPoseOf(const cas::CharacterAssembly& body, float height) {
    BodyPose pose;
    pose.scale = std::max(body.scale(), 0.05f);
    pose.height = height;
    const auto meters = [&](const char* name) -> std::optional<glm::vec3> {
        if (const auto p = body.joint(name)) return *p * pose.scale;
        return std::nullopt;
    };
    const auto palm = [&](char side) -> std::optional<glm::mat4> {
        auto frame = body.palmFrame(side);
        if (frame) (*frame)[3] = glm::vec4(glm::vec3((*frame)[3]) * pose.scale, 1.0f);
        return frame;
    };
    pose.palmLeft = palm('l');
    pose.palmRight = palm('r');
    pose.chest = meters("spine_03");
    pose.handLeft = meters("hand_l");
    pose.handRight = meters("hand_r");
    pose.middleRight = meters("middle_01_r");
    return pose;
}

}  // namespace afl::game::live
