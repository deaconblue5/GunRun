// SPDX-License-Identifier: GPL-3.0-only
#include "slug_shader_names.h"
#include <cassert>
#include <string_view>

int main() {
    using namespace neogecomp;
    const std::vector<recomp::FeatureInfo> features{SlugShaderFeature()};
    const auto &shader = features.front();
    recomp::Ini ini("");
    assert(recomp::FeatureValues(ini, features).front() == 0);
    assert(shader.choices.back() == "Your own");
    const char *legacy[] = {"off", "crt", "crt-lottes", "crt-royale", "crt-guest", "crt-light",
                            "scanlines-light", "scanlines-strong", "scanlines-ossc", "scanlines-dark",
                            "xbrz", "scalefx", "your-own", "crt-newpixie", "sharp-bilinear", "bilinear", "bicubic"};
    for (size_t i = 0; i < std::size(legacy); ++i) {
        ini.set("features", "shader", std::to_string(i));
        assert(shader.ids.at(recomp::FeatureValues(ini, features).front()) == legacy[i]);
    }
    ini.set("features", "shader", "12");
    ini.set("shader", "own", "custom.slangp");
    ini.set("features", "shader_id", "lola-retro");
    const int choice = recomp::FeatureValues(ini, features).front();
    assert(shader.choices.at(choice) == "Lola Retro");
    assert(std::string_view(kSlugShaders[choice].file) == "lola-retro/lola-retro.slangp");
    recomp::SetFeature(ini, features, 0, kYourOwnShader);
    assert(ini.get("features", "shader") == "12");
    assert(ini.get("shader", "own") == "custom.slangp");
    recomp::SetFeature(ini, features, 0, choice);
    assert(ini.get("features", "shader_id") == "lola-retro");
    assert(recomp::FeatureValues(ini, features).front() == choice);
}
