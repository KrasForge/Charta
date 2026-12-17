#pragma once

#include "render/Skinning.h"

namespace IKore::render {

enum class ShadowProgram { Static, Skinned };

inline ShadowProgram shadowProgramFor(bool hasBones) noexcept {
    return hasBones ? ShadowProgram::Skinned : ShadowProgram::Static;
}

inline constexpr int kShadowMaxBones = 100;

inline int shadowPaletteUploadCount(int boneCount, int maxBones = kShadowMaxBones) noexcept {
    if (boneCount < 0) return 0;
    return boneCount > maxBones ? maxBones : boneCount;
}

} // namespace IKore::render
