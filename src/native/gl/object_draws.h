// SPDX-License-Identifier: GPL-3.0-or-later
// TASM2 Quest VR 0.6.9 (warp_objects; the owner: "cars, people and his webs judder" in SpaceWarp's made frames): the game's
// draws of things that move by themselves (people: skinned by their palette; cars and other rigid things: by their world
// matrix), as the GL layer saw them in a frame (gl_layer.h object_frame), so the smoother motion (vr/space_warp.cpp) can draw
// each one again into the headset's motion images with its OWN movement since the last frame instead of the still world's.
// Plain data only (the GL layer fills it, the motion pass and the PC tests read it).
#pragma once

#include <cstdint>

namespace tvr {

constexpr int kObjBones = 54;  // the game's palette (character_vp.glsl MAX_BONE_COUNT on Android): matrices at most

// One vertex attribute as the game's draw read it (its own buffer: the GL layer takes no draw whose vertices are in the
// game's memory).
struct ObjAttrib {
    unsigned buffer = 0;
    int size = 0;
    unsigned type = 0;         // GL_FLOAT, GL_HALF_FLOAT, GL_UNSIGNED_BYTE, ...
    bool normalized = false;
    int stride = 0;
    std::uint64_t offset = 0;  // into the buffer
};

// One of the game's draws of a thing that may move by itself.
struct ObjDraw {
    // what it is: the same thing drawn again (the next frame) has the same of all of these (obj_same_key)
    unsigned program = 0;
    unsigned mode = 0;         // GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN
    bool indexed = false;
    unsigned index_buffer = 0, index_type = 0;
    std::uint64_t index_offset = 0;
    int first = 0, count = 0;  // (first: glDrawArrays's)
    ObjAttrib pos;             // `position` (x, y, z: the model's)
    bool skinned = false;      // people: its palette (BoneMatrices: model to the WORLD), SkinIndices, SkinWeights
    ObjAttrib slots, weights;
    float mask[4] = {1, 1, 1, 1};  // WeightMask
    int bones = 0;             // its palette's matrices (at most kObjBones)
    int bone_at = 0;           // the first of them in the frame's palettes (ObjFrame::bones, 16 floats each)
    float world[16] = {};      // rigid: model to the world (column-major, as the game's shader takes it)
    float root[3] = {};        // where it is (the world, game units): rigid its world's place; skinned its palette's
                               // places' mean
};

// The same thing (not yet where): every field of the key alike.
inline bool obj_same_key(const ObjDraw& a, const ObjDraw& b) {
    return a.program == b.program && a.mode == b.mode && a.indexed == b.indexed && a.index_buffer == b.index_buffer &&
           a.index_type == b.index_type && a.index_offset == b.index_offset && a.first == b.first && a.count == b.count &&
           a.skinned == b.skinned && a.pos.buffer == b.pos.buffer && a.pos.offset == b.pos.offset &&
           a.pos.stride == b.pos.stride && a.pos.type == b.pos.type && a.pos.size == b.pos.size &&
           (!a.skinned || (a.slots.buffer == b.slots.buffer && a.slots.offset == b.slots.offset &&
                           a.weights.buffer == b.weights.buffer && a.weights.offset == b.weights.offset));
}
inline std::uint64_t obj_key_hash(const ObjDraw& d) {
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&](std::uint64_t v) {
        h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    };
    mix(d.program);
    mix(d.mode);
    mix(d.index_buffer);
    mix(d.index_offset);
    mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(d.first)));
    mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(d.count)));
    mix(d.pos.buffer);
    mix(d.pos.offset);
    mix(d.skinned ? 1u : 0u);
    return h;
}

// A frame's draws of such things, as the GL layer kept them (valid until its next frame starts).
struct ObjFrame {
    bool valid = false;        // the option on, a frame of the eyes' camera (3D) whose draws were looked at
    long frame = -1;           // the GL layer's frame count
    const ObjDraw* draws = nullptr;
    int count = 0;
    const float* bones = nullptr;  // the palettes (16 floats a matrix)
    int bone_count = 0;
    // the frame's counts (the log): draws kept; left out because their buffers were written in this frame or the last
    // (CPU-skinned or streamed: last frame's places are gone), of another camera (shadow maps, reflections), too many
    int kept = 0, written = 0, other_camera = 0, too_many = 0;
};

}  // namespace tvr
