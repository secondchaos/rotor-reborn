#pragma once
// Decides which meshes of a multi-mesh entity are drawn.
//
// Entities often contain more than one mesh. Observed conventions in the
// original data:
//   * animation frames: MDL_A<name>, MDL_B<name>, MDL_C<name> (water, splash,
//     glow, flags, flies, ...) - one frame is visible at a time
//   * target markers: MDL_HPADARRW (arrow above a landing pad), MDL_HPADMIST /
//     MDL_MIST (mist column above a hover pad) - shown while the object is the
//     current target
//   * effect meshes: MDL_POP (balloon burst), MDL_NUM0..5 (checkpoint
//     numbers), alternative versions (MDL_*_CAPPED)
//   * everything else is a part of the object (balloon + basket, tractor +
//     tyres, bird body + wings) and drawn together.
#include <string>
#include <vector>

#include "assets/model.hpp"

namespace rcsc {

enum class MeshRole { Part, AnimationFrame, TargetMarker, Effect, Number, Hidden };

struct MeshInfo {
    const Mesh* mesh = nullptr;
    MeshRole role = MeshRole::Part;
    int frameGroup = -1; ///< index of the animation group (AnimationFrame)
    int frameIndex = 0;  ///< position inside the group
    int number = -1;     ///< for Number meshes
};

struct EntityVisual {
    std::vector<MeshInfo> meshes;
    int frameGroupCount = 0;
    std::vector<int> framesPerGroup;
};

EntityVisual classifyEntityMeshes(const Entity& entity);

/// State of one placed object that influences what is drawn.
struct VisualState {
    float time = 0;          ///< seconds since level start
    bool isTarget = false;   ///< current mission target (shows markers)
    bool popping = false;    ///< show the burst mesh instead of the parts
    int number = -1;         ///< checkpoint number to display
};

/// Returns the meshes to draw for an entity in the given state.
std::vector<const Mesh*> visibleMeshes(const EntityVisual& visual, const VisualState& state);

} // namespace rcsc
