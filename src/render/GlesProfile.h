#pragma once

#include <string>

namespace IKore::render {

enum class GlProfile { DesktopGL, GLES3, GLES2 };

struct RenderCaps {
    GlProfile profile = GlProfile::DesktopGL;
    int glslVersion = 330;
    bool es = false;
    bool instancing = true;
    bool floatTextures = true;
};

inline RenderCaps selectRenderCaps(bool mobile, int glesMajor = 3) noexcept {
    if (!mobile) return RenderCaps{GlProfile::DesktopGL, 330, false, true, true};
    if (glesMajor >= 3) return RenderCaps{GlProfile::GLES3, 300, true, true, true};
    return RenderCaps{GlProfile::GLES2, 100, true, false, false};
}

inline std::string shaderVersionDirective(const RenderCaps& caps) {
    if (!caps.es) return "#version 330 core";
    return caps.glslVersion >= 300 ? "#version 300 es" : "#version 100";
}

inline const char* profileName(GlProfile profile) noexcept {
    switch (profile) {
        case GlProfile::DesktopGL: return "DesktopGL";
        case GlProfile::GLES3: return "GLES3";
        case GlProfile::GLES2: return "GLES2";
    }
    return "Unknown";
}

} // namespace IKore::render
