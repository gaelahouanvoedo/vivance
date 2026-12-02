#include "afl/renderer/DynamicResolution.hpp"

#include <algorithm>
#include <cmath>

namespace afl {

namespace {
float quantize(float scale) { return std::round(scale / DynamicResolution::kStep) * DynamicResolution::kStep; }
}  // namespace

void DynamicResolution::configure(bool enabled, float maxScale, double targetMs) {
    max_ = std::clamp(quantize(maxScale), kMinScale, 1.0f);
    target_ = std::max(targetMs, 1.0);
    if (!enabled || !enabled_) {
        scale_ = max_;           // activée : on part du plafond ; coupée : on y revient
        average_ = -1.0;
        cooldown_ = 1.0;
    }
    enabled_ = enabled;
    scale_ = std::min(scale_, max_);
}

float DynamicResolution::update(double frameMs, double dt) {
    if (!enabled_) return scale_ = max_;
    if (frameMs <= 0.0) return scale_;
    average_ = average_ < 0.0 ? frameMs : average_ * 0.9 + frameMs * 0.1;
    cooldown_ -= std::max(dt, 0.0);
    if (cooldown_ > 0.0) return scale_;
    if (average_ > target_ * 0.95 && scale_ > kMinScale + 1e-4f) {
        // Trop lent : un pas plus bas (deux si on est très loin du compte).
        const float steps = average_ > target_ * 1.3 ? 2.0f : 1.0f;
        scale_ = std::max(kMinScale, quantize(scale_ - kStep * steps));
        cooldown_ = 1.0;
        average_ *= 0.85;  // le prochain jugement porte surtout sur les images à la nouvelle échelle
    } else if (average_ < target_ * 0.75 && scale_ < max_ - 1e-4f) {
        scale_ = std::min(max_, quantize(scale_ + kStep));
        cooldown_ = 2.0;
        average_ *= 1.1;
    }
    return scale_;
}

}  // namespace afl
