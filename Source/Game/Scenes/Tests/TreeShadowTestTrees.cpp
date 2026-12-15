#include "Game/Scenes/Tests/TreeShadowTestTrees.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Procedural/TreeGenerator.h"
#include "Engine/Graphics/Procedural/TreeType.h"
#include "Engine/Graphics/Vegetation/VegetationTreeMesh.h"

namespace {
    /// @brief 変種の数（前の半分がコナラ、後ろの半分がスギ）と、使う LOD の段の数。
    constexpr std::uint32_t kVariantCount = 4;
    constexpr std::size_t kLodCount = 3;
    /// @brief 変種ごとの種（決まった形にする）。
    constexpr std::uint32_t kFirstSeed = 700;
} // namespace

std::optional<TreeShadowTestTrees> TryCreateTreeShadowTestTrees(Engine::GraphicsDevice& device) {
    TreeShadowTestTrees trees;
    for (std::uint32_t variant = 0; variant < kVariantCount; ++variant) {
        const Engine::TreeType type = Engine::MakeTreeTypePreset(variant < kVariantCount / 2 ? Engine::TreeTypePreset::Konara : Engine::TreeTypePreset::Sugi);
        const Engine::TreeModelData tree = Engine::GenerateTree(type, kFirstSeed + variant);
        const float height = static_cast<float>(tree.m_stats.m_height);
        Engine::VegetationMeshVariant bark;
        Engine::VegetationMeshVariant leaves;
        for (std::size_t lod = 0; lod < kLodCount; ++lod) {
            if (tree.m_lods[lod].has_value()) {
                const Engine::TreeMeshLod& data = *tree.m_lods[lod];
                bark.m_lodMeshes[lod] = Engine::CreateVegetationTreeMesh(device, data, 0, data.m_barkAliveIndexCount, height);
                leaves.m_lodMeshes[lod] = Engine::CreateVegetationTreeMesh(device, data, data.m_barkIndexCount, data.m_cardAliveIndexCount, height);
            }
            // 形の無い段は、1 つ細かい段の形を使う
            if (bark.m_lodMeshes[lod] == nullptr && lod > 0) {
                bark.m_lodMeshes[lod] = bark.m_lodMeshes[lod - 1];
            }
            if (leaves.m_lodMeshes[lod] == nullptr && lod > 0) {
                leaves.m_lodMeshes[lod] = leaves.m_lodMeshes[lod - 1];
            }
            if (bark.m_lodMeshes[lod] == nullptr || leaves.m_lodMeshes[lod] == nullptr) {
                return std::nullopt;
            }
        }
        trees.m_bark.push_back(std::move(bark));
        trees.m_leaves.push_back(std::move(leaves));
    }
    return trees;
}
