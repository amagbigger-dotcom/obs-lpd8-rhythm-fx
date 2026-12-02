#pragma once

#include <array>
#include <string>
#include <vector>

namespace obs_rhythm_fx::filter {

struct EffectDescriptor {
    int id;
    const char *codeName;
    const char *displayName;
    std::array<const char *, 4> paramNames;
    std::array<float, 4> defaultParams;
};

class EffectRegistry {
public:
    static constexpr int kEffectCount = 16;
    static const std::array<EffectDescriptor, kEffectCount> &allEffects();
    static const EffectDescriptor &getEffect(int id);
};

} // namespace obs_rhythm_fx::filter
