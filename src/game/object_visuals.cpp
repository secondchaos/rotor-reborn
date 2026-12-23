#include "game/object_visuals.hpp"

#include <cctype>
#include <cmath>
#include <map>

namespace rcsc {
namespace {

/// Frame rate of mesh flip book animations (water, splash, glow ...).
constexpr float kFramesPerSecond = 8.0f;

bool isMarkerMesh(const std::string& name) {
    return name == "MDL_HPADARRW" || name == "MDL_HPADMIST" || name == "MDL_MIST";
}

/// "MDL_AWATERB" -> base "WATERB", frame 0. Returns false if not a frame name.
bool splitFrameName(const std::string& name, std::string& base, int& frame) {
    if (name.size() < 7 || !name.starts_with("MDL_")) return false;
    char letter = name[4];
    if (letter < 'A' || letter > 'D') return false;
    base = name.substr(5);
    frame = letter - 'A';
    return true;
}

} // namespace

EntityVisual classifyEntityMeshes(const Entity& entity) {
    EntityVisual visual;
    // First pass: find bases that occur with at least two frame letters.
    std::map<std::string, int> baseCount;
    for (const auto& m : entity.meshes) {
        std::string base;
        int frame = 0;
        if (splitFrameName(m.name, base, frame)) ++baseCount[base];
    }
    std::map<std::string, int> groupIndex;
    for (const auto& m : entity.meshes) {
        MeshInfo info;
        info.mesh = &m;
        std::string base;
        int frame = 0;
        if (isMarkerMesh(m.name)) {
            info.role = MeshRole::TargetMarker;
        } else if (m.name == "MDL_POP") {
            info.role = MeshRole::Effect;
        } else if (m.name.starts_with("MDL_NUM")) {
            info.role = MeshRole::Number;
            std::string digits = m.name.substr(7);
            info.number = digits.empty() ? 0 : std::atoi(digits.c_str());
        } else if (m.name.ends_with("_CAPPED") || m.name.starts_with("MDL_FUSELAGEA") || m.name == "MDL_XXX") {
            info.role = MeshRole::Hidden;
        } else if (splitFrameName(m.name, base, frame) && baseCount[base] >= 2) {
            info.role = MeshRole::AnimationFrame;
            auto [it, inserted] = groupIndex.try_emplace(base, visual.frameGroupCount);
            if (inserted) {
                ++visual.frameGroupCount;
                visual.framesPerGroup.push_back(0);
            }
            info.frameGroup = it->second;
            info.frameIndex = visual.framesPerGroup[static_cast<size_t>(it->second)]++;
        }
        visual.meshes.push_back(info);
    }
    return visual;
}

std::vector<const Mesh*> visibleMeshes(const EntityVisual& visual, const VisualState& state) {
    std::vector<const Mesh*> out;
    bool hasEffect = false;
    for (const auto& m : visual.meshes) hasEffect |= m.role == MeshRole::Effect;
    for (const auto& m : visual.meshes) {
        switch (m.role) {
        case MeshRole::Part:
            if (!(state.popping && hasEffect)) out.push_back(m.mesh);
            break;
        case MeshRole::AnimationFrame: {
            int frames = visual.framesPerGroup[static_cast<size_t>(m.frameGroup)];
            int current = static_cast<int>(std::floor(state.time * kFramesPerSecond)) % std::max(frames, 1);
            if (m.frameIndex == current) out.push_back(m.mesh);
            break;
        }
        case MeshRole::TargetMarker:
            if (state.isTarget) out.push_back(m.mesh);
            break;
        case MeshRole::Effect:
            if (state.popping) out.push_back(m.mesh);
            break;
        case MeshRole::Number:
            if (m.number == state.number) out.push_back(m.mesh);
            break;
        case MeshRole::Hidden: break;
        }
    }
    return out;
}

} // namespace rcsc
