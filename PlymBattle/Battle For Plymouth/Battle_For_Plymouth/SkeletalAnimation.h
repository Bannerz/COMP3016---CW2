#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>
#include <assimp/scene.h>

class SkeletalAnimation {
public:
    static constexpr unsigned maxJoints = 48; // Matches the palette in basic.vert.
    using Palette = std::array<aiMatrix4x4, maxJoints>;

    struct VertexWeights {
        std::array<unsigned, 4> joints{};
        std::array<float, 4> weights{};
    };

private:
    struct Node {
        unsigned parent;
        aiMatrix4x4 rest;
        aiVector3D scale, position;
        aiQuaternion rotation;
        const aiNodeAnim* channel = nullptr;
    };

    struct Joint {
        unsigned node;
        aiMatrix4x4 inverseBind;
    };

    std::vector<Node> nodes;
    std::vector<Joint> joints;
    std::vector<aiMatrix4x4> globals;
    aiMatrix4x4 inverseMesh;
    double ticksPerSecond = 1.0;
    double duration = 0.0;

    template <typename Key, typename Value, typename Interpolate>
    static Value sample(const Key* keys, unsigned count, double time, const Value& rest, Interpolate interpolate)
    {
        if (!count) return rest;
        if (time <= keys[0].mTime) return keys[0].mValue;
        const Key* next = std::upper_bound(keys, keys + count, time,
            [](double t, const Key& key) { return t < key.mTime; });
        if (next == keys + count) return keys[count - 1].mValue;
        const Key* previous = next - 1;
        const auto fraction = static_cast<float>((time - previous->mTime) / (next->mTime - previous->mTime));
        return interpolate(previous->mValue, next->mValue, fraction);
    }

    void addNodes(const aiNode& source, unsigned parent, const aiMatrix4x4& parentGlobal,
        unsigned meshIndex, std::unordered_map<std::string, unsigned>& names)
    {
        const auto index = static_cast<unsigned>(nodes.size());
        names.emplace(source.mName.C_Str(), index);
        Node node{};
        node.parent = parent;
        node.rest = source.mTransformation;
        node.rest.Decompose(node.scale, node.rotation, node.position);
        nodes.push_back(node);

        const aiMatrix4x4 global = parentGlobal * node.rest;
        for (unsigned i = 0; i < source.mNumMeshes; ++i) {
            if (source.mMeshes[i] == meshIndex) inverseMesh = aiMatrix4x4(global).Inverse();
        }
        for (unsigned i = 0; i < source.mNumChildren; ++i) {
            addNodes(*source.mChildren[i], index, global, meshIndex, names);
        }
    }

public:
    // Channel pointers belong to the Assimp importer kept alive by MapPreview.
    bool load(const aiScene& scene, unsigned meshIndex)
    {
        const aiMesh& mesh = *scene.mMeshes[meshIndex];
        if (!mesh.HasBones() || !scene.HasAnimations() || mesh.mNumBones > maxJoints) return false;
        const aiAnimation& clip = *scene.mAnimations[0];
        if (clip.mDuration <= 0.0 || !clip.mNumChannels) return false;
        duration = clip.mDuration;
        ticksPerSecond = clip.mTicksPerSecond > 0.0 ? clip.mTicksPerSecond : 1.0;

        std::unordered_map<std::string, unsigned> names;
        addNodes(*scene.mRootNode, 0, aiMatrix4x4{}, meshIndex, names);
        for (unsigned i = 0; i < clip.mNumChannels; ++i) {
            const aiNodeAnim* channel = clip.mChannels[i];
            const auto node = names.find(channel->mNodeName.C_Str());
            if (node != names.end()) nodes[node->second].channel = channel;
        }
        for (unsigned i = 0; i < mesh.mNumBones; ++i) {
            const aiBone& bone = *mesh.mBones[i];
            const auto node = names.find(bone.mName.C_Str());
            if (node == names.end()) return false;
            joints.push_back({node->second, bone.mOffsetMatrix});
        }
        globals.resize(nodes.size());
        return true;
    }

    static std::vector<VertexWeights> vertexWeights(const aiMesh& mesh)
    {
        std::vector<VertexWeights> vertices(mesh.mNumVertices);
        for (unsigned joint = 0; joint < mesh.mNumBones; ++joint) {
            const aiBone& bone = *mesh.mBones[joint];
            for (unsigned i = 0; i < bone.mNumWeights; ++i) {
                const auto& weight = bone.mWeights[i];
                auto& vertex = vertices[weight.mVertexId];
                const auto weakest = std::min_element(vertex.weights.begin(), vertex.weights.end());
                if (weight.mWeight > *weakest) {
                    vertex.joints[weakest - vertex.weights.begin()] = joint;
                    *weakest = weight.mWeight;
                }
            }
        }
        for (auto& vertex : vertices) {
            const auto& w = vertex.weights;
            const float total = w[0] + w[1] + w[2] + w[3];
            if (total > 0.0f) for (float& weight : vertex.weights) weight /= total;
        }
        return vertices;
    }

    unsigned jointCount() const { return static_cast<unsigned>(joints.size()); }

    void pose(double seconds, Palette& palette)
    {
        const double time = std::fmod(seconds * ticksPerSecond, duration);
        const auto lerp = [](const aiVector3D& a, const aiVector3D& b, float t) { return a + (b - a) * t; };
        const auto slerp = [](const aiQuaternion& a, const aiQuaternion& b, float t) {
            aiQuaternion q;
            aiQuaternion::Interpolate(q, a, b, t);
            return q.Normalize();
        };

        for (unsigned i = 0; i < nodes.size(); ++i) {
            const Node& node = nodes[i];
            aiMatrix4x4 local = node.rest;
            if (const auto* track = node.channel) {
                const auto scale = sample(track->mScalingKeys, track->mNumScalingKeys, time, node.scale, lerp);
                const auto rotation = sample(track->mRotationKeys, track->mNumRotationKeys, time, node.rotation, slerp);
                const auto position = sample(track->mPositionKeys, track->mNumPositionKeys, time, node.position, lerp);
                // Build T * R * S so the imported scale stays in the node's axes.
                aiMatrix4x4 scaling, translation;
                aiMatrix4x4::Scaling(scale, scaling);
                aiMatrix4x4::Translation(position, translation);
                local = translation * aiMatrix4x4(rotation.GetMatrix()) * scaling;
            }
            globals[i] = i == 0 ? local : globals[node.parent] * local;
        }
        for (unsigned i = 0; i < joints.size(); ++i) {
            const Joint& joint = joints[i];
            palette[i] = inverseMesh * globals[joint.node] * joint.inverseBind;
        }
    }
};
