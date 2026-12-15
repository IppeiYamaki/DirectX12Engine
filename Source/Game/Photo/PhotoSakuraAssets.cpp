#include "Game/Photo/PhotoSakuraAssets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MeshPrimitives.h"
#include "Engine/Graphics/Procedural/GrassClumpMesh.h"
#include "Engine/Graphics/Procedural/TreeGenerator.h"
#include "Engine/Graphics/Procedural/TreeType.h"
#include "Engine/Graphics/Terrain/TerrainHeightField.h"
#include "Engine/Graphics/Terrain/TerrainMeshSet.h"
#include "Engine/Graphics/Terrain/TerrainSurfaceMaps.h"
#include "Engine/Graphics/Terrain/TerrainTexelMap.h"
#include "Engine/Graphics/Vegetation/VegetationScatter.h"
#include "Engine/Graphics/VertexTypes.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace {
    /// @brief 近くの地形の点の数（1 辺）と枡の大きさ（m）。160 m 四方。
    constexpr std::uint32_t kNearSampleCount = 321;
    constexpr float kNearCellSize = 0.5f;
    /// @brief 遠くの地形の点の数（1 辺）と枡の大きさ（m）。1536 m 四方（塊の 32 枡で割り切れる数）。
    constexpr std::uint32_t kFarSampleCount = 385;
    constexpr float kFarCellSize = 4.0f;
    /// @brief 地形の塊の 1 辺の枡の数。
    constexpr std::uint32_t kTerrainChunkCells = 64; // 塊の数（と Mesh の枡）を減らす
    /// @brief 遠くの地形を、近くの地形の範囲で下げる深さ（m）。
    constexpr float kFarTerrainDrop = 0.8f;

    /// @brief 土の円のおよその半径と、草へ移る幅（m）。
    constexpr float kClearingRadius = 6.0f;
    constexpr float kClearingBlend = 1.1f;
    /// @brief 草を置く範囲（ワールドの原点からの半分の幅。m）と密度（1 m² あたりの束）。
    constexpr float kGrassExtent = 78.0f;
    /// @brief 草を全部の密度で置く範囲（m）と、その外に残す割合（遠くは数を減らす）。
    constexpr float kGrassDenseExtent = 46.0f;
    constexpr float kGrassOuterKeep = 0.35f;
    // 草の密度（2026-12-11 に、重さを下げるため 7 割にした。前は 10・14）
    constexpr float kTallGrassDensity = 7.0f;
    constexpr float kShortGrassDensity = 9.8f;
    constexpr std::uint32_t kGrassVariantCount = 4;
    /// @brief 積もった花びらの板の枚数と、桜の根元からの広がり（m）。
    constexpr std::uint32_t kGroundPetalCount = 17000; // 根元に溜まるように、数を増やして内側へ寄せる（段 5 の U4）
    constexpr float kGroundPetalRadius = 7.5f;
    /// @brief 森を置かない範囲（ワールドの原点からの距離。m）と、森の密度（1 m² あたりの本数）。
    /// @brief 花びらが散り始める点の数。
    constexpr std::uint32_t kPetalSpawnPointCount = 16;
    /// @brief 森の縁の半径の、いちばん内側（m）と、ノイズで外へずれる幅（m）。縁から木が高くなりきるまでの幅（m）。
    constexpr float kForestStartRadius = 72.0f;
    constexpr float kForestEdgeWander = 12.0f;
    constexpr float kForestEdgeDepth = 26.0f;
    constexpr float kForestDensity = 0.014f;
    // 森の木の 4 段目（いちばん遠い形。2026-12-11 に森の重さを下げるために足した）: 枝を残す太さ（幹の太さに掛ける）と、葉の塊の枡の倍率
    constexpr double kForestCoarseCut = 0.5;
    constexpr double kForestCoarseClumpScale = 2.0;

    [[nodiscard]] float Smoothstep(float edge0, float edge1, float x) {
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /// @brief 整数の格子の点の 0〜1（決まった式。同じ入力ならいつも同じ）。
    [[nodiscard]] float Hash01(std::int32_t x, std::int32_t y, std::uint32_t seed) {
        std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u + seed * 2147483647u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
    }

    /// @brief なめらかな値のノイズ（0〜1）。
    [[nodiscard]] float ValueNoise(float x, float z, std::uint32_t seed) {
        const float fx = std::floor(x);
        const float fz = std::floor(z);
        const auto ix = static_cast<std::int32_t>(fx);
        const auto iz = static_cast<std::int32_t>(fz);
        const float tx = x - fx;
        const float tz = z - fz;
        const float sx = tx * tx * (3.0f - 2.0f * tx);
        const float sz = tz * tz * (3.0f - 2.0f * tz);
        const float a = Engine::Math::Lerp(Hash01(ix, iz, seed), Hash01(ix + 1, iz, seed), sx);
        const float b = Engine::Math::Lerp(Hash01(ix, iz + 1, seed), Hash01(ix + 1, iz + 1, seed), sx);
        return Engine::Math::Lerp(a, b, sz);
    }

    /// @brief 重ねたノイズ（0〜1）。
    [[nodiscard]] float Fbm(float x, float z, int octaves, std::uint32_t seed) {
        float total = 0.0f;
        float weight = 0.5f;
        float norm = 0.0f;
        for (int octave = 0; octave < octaves; ++octave) {
            total += weight * ValueNoise(x, z, seed + static_cast<std::uint32_t>(octave) * 17u);
            norm += weight;
            weight *= 0.5f;
            x *= 2.03f;
            z *= 2.03f;
        }
        return total / norm;
    }

    /// @brief 尾根のノイズ（0〜1。折れた尾根の形。細かい段は、尾根の上ほど強く効く）。
    [[nodiscard]] float RidgedNoise(float x, float z, int octaves, std::uint32_t seed) {
        float total = 0.0f;
        float weight = 0.55f;
        float previous = 1.0f;
        float norm = 0.0f;
        for (int octave = 0; octave < octaves; ++octave) {
            const float ridge = 1.0f - std::abs(2.0f * ValueNoise(x, z, seed + static_cast<std::uint32_t>(octave) * 13u) - 1.0f);
            const float squared = ridge * ridge;
            total += weight * squared * previous;
            norm += weight;
            previous = std::clamp(squared * 1.6f, 0.0f, 1.0f);
            weight *= 0.5f;
            x *= 2.1f;
            z *= 2.1f;
        }
        return total / norm;
    }

    /// @brief ワールドの (x, z) の大きな地形（丘、ふもと、奥ほど高い山並み）の高さ（m）。
    [[nodiscard]] float BaseHeight(float x, float z) {
        const float radius = std::hypot(x, z);
        const float hills = Smoothstep(16.0f, 70.0f, radius) * std::max(0.0f, Fbm(x * 0.018f, z * 0.018f, 4, 5) - 0.3f) * 8.0f;
        const float foothills = Smoothstep(150.0f, 420.0f, radius) * Fbm(x * 0.006f, z * 0.006f, 5, 9) * 60.0f;
        const float farSide = 0.62f + 0.38f * (radius > 0.0f ? z / radius : 0.0f);
        const float mountains = Smoothstep(380.0f, 720.0f, radius) * (70.0f + 300.0f * RidgedNoise(x * 0.0028f, z * 0.0028f, 6, 77)) * farSide;
        return hills + foothills + mountains;
    }

    /// @brief 近くの地形の高さ（大きな地形に、地面の細かい起伏を足す。たき火のまわりは平らにする）。
    [[nodiscard]] float NearHeight(float x, float z) {
        const float fireDistance = std::hypot(x - kPhotoSakuraFirePosition.x, z - kPhotoSakuraFirePosition.z);
        const float detail = 0.2f * (Fbm(x * 0.9f, z * 0.9f, 3, 21) - 0.5f) + 0.1f * (Fbm(x * 3.1f, z * 3.1f, 2, 27) - 0.5f);
        return BaseHeight(x, z) + detail * Smoothstep(0.9f, 1.7f, fireDistance);
    }

    /// @brief 遠くの地形の高さ（近くの地形の範囲では下げて隠す）。
    [[nodiscard]] float FarHeight(float x, float z) {
        const float box = std::max(std::abs(x), std::abs(z));
        return BaseHeight(x, z) - kFarTerrainDrop * (1.0f - Smoothstep(82.0f, 100.0f, box));
    }

    /// @brief (x, z) の方角で揺らした、土の円の縁の半径（m）。
    [[nodiscard]] float ClearingEdge(float x, float z) {
        return kClearingRadius + 2.4f * (Fbm(x * 0.22f + 7.0f, z * 0.22f + 3.0f, 3, 35) - 0.5f);
    }

    /// @brief 高さの式から、地形 1 枚の高さの場と塊の Mesh を作る（重みの絵は呼ぶ側が塗る）。
    template <typename HeightFunction>
    [[nodiscard]] bool TryCreateTerrain(Engine::GraphicsDevice& device, std::uint32_t sampleCount, float cellSize, HeightFunction height, PhotoSakuraTerrain& out) {
        const float half = static_cast<float>(sampleCount - 1) * cellSize * 0.5f;
        std::vector<float> heights(static_cast<std::size_t>(sampleCount) * sampleCount);
        for (std::uint32_t iz = 0; iz < sampleCount; ++iz) {
            for (std::uint32_t ix = 0; ix < sampleCount; ++ix) {
                heights[static_cast<std::size_t>(iz) * sampleCount + ix] = height(static_cast<float>(ix) * cellSize - half, static_cast<float>(iz) * cellSize - half);
            }
        }
        std::optional<Engine::TerrainHeightField> field = Engine::TerrainHeightField::TryCreate(std::move(heights), sampleCount, sampleCount, cellSize);
        if (!field) {
            return false;
        }
        auto sharedField = std::make_shared<const Engine::TerrainHeightField>(std::move(*field));
        std::optional<Engine::TerrainMeshSet> meshes = Engine::TryCreateTerrainMeshSet(device, *sharedField, kTerrainChunkCells);
        if (!meshes) {
            return false;
        }
        auto surfaceMaps = std::make_shared<Engine::TerrainSurfaceMaps>();
        if (!surfaceMaps->Create(device, sampleCount - 1, sampleCount - 1)) {
            return false;
        }
        out.m_field = std::move(sharedField);
        out.m_meshes = std::make_shared<const Engine::TerrainMeshSet>(std::move(*meshes));
        out.m_surfaceMaps = std::move(surfaceMaps);
        out.m_origin = Engine::Vector3(-half, 0.0f, -half);
        return true;
    }

    /// @brief 4 つの重みを、和が 255 の 1 画素にする（丸めの余りは一番重い層に足す）。
    [[nodiscard]] Engine::TerrainTexel MakeWeightTexel(float a, float b, float c, float d) {
        const float sum = std::max(a + b + c + d, 1.0e-4f);
        std::array<int, 4> values = { static_cast<int>(255.0f * a / sum), static_cast<int>(255.0f * b / sum), static_cast<int>(255.0f * c / sum), static_cast<int>(255.0f * d / sum) };
        const auto largest = std::max_element(values.begin(), values.end());
        *largest += 255 - (values[0] + values[1] + values[2] + values[3]);
        return Engine::TerrainTexel{ static_cast<std::uint8_t>(values[0]), static_cast<std::uint8_t>(values[1]), static_cast<std::uint8_t>(values[2]), static_cast<std::uint8_t>(values[3]) };
    }

    /// @brief 近くの地形の層を塗る（R 草、G 土、B 砂利、A 花びら）。
    [[nodiscard]] bool PaintNearTerrain(const PhotoSakuraTerrain& terrain) {
        const std::uint32_t cells = kNearSampleCount - 1;
        const float half = static_cast<float>(cells) * kNearCellSize * 0.5f;
        std::vector<Engine::TerrainTexel> texels(static_cast<std::size_t>(cells) * cells);
        for (std::uint32_t iz = 0; iz < cells; ++iz) {
            for (std::uint32_t ix = 0; ix < cells; ++ix) {
                const float x = (static_cast<float>(ix) + 0.5f) * kNearCellSize - half;
                const float z = (static_cast<float>(iz) + 0.5f) * kNearCellSize - half;
                const float edge = ClearingEdge(x, z);
                const float bare = 1.0f - Smoothstep(edge, edge + kClearingBlend, std::hypot(x, z));
                // 土の中のまだらな砂利
                const float gravel = bare * Smoothstep(0.54f, 0.68f, Fbm(x * 0.55f + 11.0f, z * 0.55f, 3, 43));
                // 桜の根元のまわりに積もった花びら（根元ほど濃く、外はまだら）
                const float treeDistance = std::hypot(x - kPhotoSakuraTreePosition.x, z - kPhotoSakuraTreePosition.z);
                const float patches = Fbm(x * 0.8f, z * 0.8f + 5.0f, 3, 49);
                const float petals = (1.0f - Smoothstep(1.5f, kGroundPetalRadius, treeDistance + 3.0f * (0.5f - patches))) * Smoothstep(0.25f, 0.5f, patches + 0.25f);
                const float rest = 1.0f - petals;
                texels[static_cast<std::size_t>(iz) * cells + ix] = MakeWeightTexel((1.0f - bare) * rest, (bare - gravel) * rest, gravel * rest, petals);
            }
        }
        return terrain.m_surfaceMaps->GetWeightMap(0).Write(Engine::TerrainTexelRect{ 0, 0, cells, cells }, texels);
    }

    /// @brief 遠くの地形の層を塗る（R 草、G 岩、B 森の地面）。
    [[nodiscard]] bool PaintFarTerrain(const PhotoSakuraTerrain& terrain) {
        const std::uint32_t cells = kFarSampleCount - 1;
        const float half = static_cast<float>(cells) * kFarCellSize * 0.5f;
        std::vector<Engine::TerrainTexel> texels(static_cast<std::size_t>(cells) * cells);
        for (std::uint32_t iz = 0; iz < cells; ++iz) {
            for (std::uint32_t ix = 0; ix < cells; ++ix) {
                const float localX = (static_cast<float>(ix) + 0.5f) * kFarCellSize;
                const float localZ = (static_cast<float>(iz) + 0.5f) * kFarCellSize;
                const float height = terrain.m_field->TryGetHeight(localX, localZ).value_or(0.0f);
                const float up = terrain.m_field->TryGetNormal(localX, localZ).value_or(Engine::Vector3::Up()).y;
                const float rock = std::max(1.0f - Smoothstep(0.52f, 0.70f, up), Smoothstep(270.0f, 330.0f, height));
                // 森の下は暗い地面にする（草の奥が明るい帯にならないように）
                const float forest = std::max(Smoothstep(3.0f, 14.0f, height), Smoothstep(kForestStartRadius - 4.0f, kForestStartRadius + 18.0f, std::hypot(localX - half, localZ - half))) * (1.0f - rock);
                const float grass = std::max(0.0f, 1.0f - rock - forest);
                texels[static_cast<std::size_t>(iz) * cells + ix] = MakeWeightTexel(grass, rock, forest, 0.0f);
            }
        }
        (void)half;
        return terrain.m_surfaceMaps->GetWeightMap(0).Write(Engine::TerrainTexelRect{ 0, 0, cells, cells }, texels);
    }

    /// @brief 手続きの形の添字の範囲を、使う頂点だけの Mesh にする（年齢 1 の形。flipV なら板の UV の上下を Engine の形に直す）。
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateRangeMesh(Engine::GraphicsDevice& device, const Engine::TreeMeshLod& lod, std::uint32_t start, std::uint32_t count, bool flipV) {
        if (count == 0) {
            return nullptr;
        }
        std::vector<std::uint32_t> remap(lod.m_vertices.size(), UINT32_MAX);
        std::vector<Engine::VertexPositionNormalTexture> vertices;
        std::vector<std::uint32_t> indices;
        indices.reserve(count);
        for (std::uint32_t i = start; i < start + count; ++i) {
            const std::uint32_t source = lod.m_indices[i];
            if (remap[source] == UINT32_MAX) {
                remap[source] = static_cast<std::uint32_t>(vertices.size());
                const Engine::TreeVertex& from = lod.m_vertices[source];
                Engine::VertexPositionNormalTexture vertex;
                vertex.m_position = from.m_center + from.m_offset;
                vertex.m_normal = from.m_normal;
                const bool isCard = from.m_kind != 0.0f;
                vertex.m_texCoord = Engine::Vector2(from.m_texCoord.x, flipV && isCard ? 1.0f - from.m_texCoord.y : from.m_texCoord.y);
                vertices.push_back(vertex);
            }
            indices.push_back(remap[source]);
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        return mesh->Create(device, vertices, indices) ? mesh : nullptr;
    }

    /// @brief 桜の型（コナラの型から: 低く太い幹、横へ張る枝、丸く広い冠。葉の代わりに密な花の板）。
    [[nodiscard]] Engine::TreeType MakeSakuraType() {
        using Engine::TreeParam;
        Engine::TreeType type = Engine::MakeTreeTypePreset(Engine::TreeTypePreset::Konara);
        type.Set(TreeParam::TrunkHeight, 6.0);
        type.Set(TreeParam::TrunkRadius, 0.42);
        type.Set(TreeParam::TrunkLean, 6.0);
        type.Set(TreeParam::TrunkInCrown, 0.25);
        type.Set(TreeParam::TrunkFlare, 0.9);
        type.Set(TreeParam::ThickMaxSides, 32.0); // 幹の縦の筋と根元の張りを形に出すので、周りを細かくする
        type.Set(TreeParam::CrownShape, 1.0); // 球
        type.Set(TreeParam::CrownBase, 0.3);
        type.Set(TreeParam::CrownRadius, 6.5);
        type.Set(TreeParam::CrownPoints, 2600.0);
        type.Set(TreeParam::BranchGravity, 0.45);
        type.Set(TreeParam::BranchTwigs, 3.0);
        type.Set(TreeParam::LeafType, 2.0); // 葉なし（花だけ）
        type.Set(TreeParam::LeafZone, 2.6);  // 花を付ける枝先の範囲を広げる
        type.Set(TreeParam::FlowerDensity, 8.0); // 段 5 の U3: 樹冠の穴を減らす（6 から）
        type.Set(TreeParam::FlowerSize, 0.68);
        return type;
    }

    /// @brief 草の束の型を作る（変種ごとに LOD 2 段。遠い段は節を減らす）。
    [[nodiscard]] bool TryCreateGrassType(Engine::GraphicsDevice& device, Engine::GrassClumpDesc desc, std::uint32_t seed, PhotoSakuraPlantType& out) {
        out.m_lodCount = 2;
        for (std::uint32_t variant = 0; variant < kGrassVariantCount; ++variant) {
            PhotoSakuraLodMeshes lods;
            for (std::uint32_t lod = 0; lod < 2; ++lod) {
                Engine::GrassClumpDesc lodDesc = desc;
                lodDesc.m_segments = lod == 0 ? desc.m_segments : 2;
                const std::optional<Engine::TreeMeshLod> clump = Engine::TryGenerateGrassClump(lodDesc, seed + variant);
                if (!clump) {
                    return false;
                }
                lods[lod] = CreateRangeMesh(device, *clump, 0, static_cast<std::uint32_t>(clump->m_indices.size()), false);
                if (lods[lod] == nullptr) {
                    return false;
                }
            }
            out.m_variants.push_back(std::move(lods));
        }
        return true;
    }

    /// @brief 土の円の外に草を散らす。
    /// @param edgeGrass 土の円の縁の内側にも、まばらで背の低い草を置くか（硬い円の境をぼかす。段 5 の U4）
    [[nodiscard]] bool TryScatterGrass(const PhotoSakuraTerrain& terrain, float density, float minScale, float maxScale, std::uint32_t seed, bool edgeGrass,
        PhotoSakuraPlantType& out) {
        const float half = -terrain.m_origin.x;
        Engine::VegetationScatterRule rule;
        rule.m_density = density;
        rule.m_maxSlopeDegrees = 30.0f;
        rule.m_edgeFalloff = 0.04f;
        rule.m_clusterScale = 5.0f;
        rule.m_clusterStrength = 0.15f;
        rule.m_minScale = minScale;
        rule.m_maxScale = maxScale;
        rule.m_groundAlignment = 0.6f;
        rule.m_variantCount = kGrassVariantCount;
        rule.m_seed = seed;
        rule.m_minX = half - kGrassExtent;
        rule.m_maxX = half + kGrassExtent;
        rule.m_minZ = half - kGrassExtent;
        rule.m_maxZ = half + kGrassExtent;
        std::optional<std::vector<Engine::VegetationInstance>> instances = Engine::TryScatterVegetation(*terrain.m_field, nullptr, rule);
        if (!instances) {
            return false;
        }
        std::erase_if(*instances, [half, edgeGrass](const Engine::VegetationInstance& instance) {
            const float x = instance.m_position.x - half;
            const float z = instance.m_position.z - half;
            const float inside = std::hypot(x, z) - (ClearingEdge(x, z) + kClearingBlend * 0.55f);
            if (inside < 0.0f) {
                // 縁の内側は、縁に近いほど多く残す（内へ 1.8 m で無くなる）
                const float keep = edgeGrass ? 0.55f * Smoothstep(-1.8f, 0.0f, inside) : 0.0f;
                return Hash01(static_cast<std::int32_t>(x * 23.0f), static_cast<std::int32_t>(z * 23.0f), 97) >= keep;
            }
            // 遠くは数を減らす（置き場所で決まる値で間引く）
            return std::max(std::abs(x), std::abs(z)) > kGrassDenseExtent && Hash01(static_cast<std::int32_t>(x * 16.0f), static_cast<std::int32_t>(z * 16.0f), 91) > kGrassOuterKeep;
        });
        if (edgeGrass) {
            // 縁の内側の草は、内ほど背を低くする
            for (Engine::VegetationInstance& instance : *instances) {
                const float x = instance.m_position.x - half;
                const float z = instance.m_position.z - half;
                const float inside = std::hypot(x, z) - (ClearingEdge(x, z) + kClearingBlend * 0.55f);
                instance.m_scale *= 0.45f + 0.55f * Smoothstep(-1.8f, 0.0f, inside);
            }
        }
        out.m_instances = std::move(*instances);
        return true;
    }

    /// @brief 石の形を作る（球を、方向で決まるノイズで崩し、法線を面から作り直す）。
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateRockMesh(Engine::GraphicsDevice& device, const Engine::Vector3& radii, std::uint32_t seed) {
        std::optional<Engine::MeshGeometry> geometry = Engine::TryBuildSphereGeometry(1.0f, 28);
        if (!geometry) {
            return nullptr;
        }
        // 割れた面: 向きと距離がばらばらの平面で、球を切った形にする
        constexpr std::int32_t kRockPlaneCount = 13;
        std::array<Engine::Vector3, kRockPlaneCount> planeNormals;
        std::array<float, kRockPlaneCount> planeDistances{};
        for (std::int32_t i = 0; i < kRockPlaneCount; ++i) {
            const float y = Hash01(i, 1, seed) * 2.0f - 1.0f;
            const float angle = Hash01(i, 2, seed) * Engine::Math::kPi * 2.0f;
            const float side = std::sqrt(std::max(0.0f, 1.0f - y * y));
            planeNormals[static_cast<std::size_t>(i)] = Engine::Vector3(std::cos(angle) * side, y, std::sin(angle) * side);
            planeDistances[static_cast<std::size_t>(i)] = 0.66f + 0.34f * Hash01(i, 3, seed);
        }
        for (Engine::VertexPositionNormalTexture& vertex : geometry->m_vertices) {
            const Engine::Vector3 unit = vertex.m_position;
            float cut = 1.08f;
            for (std::size_t i = 0; i < planeNormals.size(); ++i) {
                const float facing = unit.Dot(planeNormals[i]);
                if (facing > 0.01f) {
                    cut = std::min(cut, planeDistances[i] / facing);
                }
            }
            const float bump = cut * (0.95f + 0.1f * Fbm(unit.x * 5.0f + unit.y * 3.7f + 4.0f, unit.z * 5.0f - unit.y * 3.1f + 2.0f, 3, seed));
            vertex.m_position = unit.Scale(radii) * bump;
            vertex.m_normal = Engine::Vector3(0.0f, 0.0f, 0.0f);
        }
        for (std::size_t i = 0; i + 2 < geometry->m_indices.size(); i += 3) {
            auto& a = geometry->m_vertices[geometry->m_indices[i]];
            auto& b = geometry->m_vertices[geometry->m_indices[i + 1]];
            auto& c = geometry->m_vertices[geometry->m_indices[i + 2]];
            const Engine::Vector3 face = (b.m_position - a.m_position).Cross(c.m_position - a.m_position);
            a.m_normal = a.m_normal + face;
            b.m_normal = b.m_normal + face;
            c.m_normal = c.m_normal + face;
        }
        for (Engine::VertexPositionNormalTexture& vertex : geometry->m_vertices) {
            vertex.m_normal = vertex.m_normal.Normalized();
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        return mesh->Create(device, geometry->m_vertices, geometry->m_indices) ? mesh : nullptr;
    }

    /// @brief 石の形と置き場所を作る（地面に沿わせて少し埋める。たき火と幹のすぐそばには置かない）。
    [[nodiscard]] bool TryCreateRocks(Engine::GraphicsDevice& device, const PhotoSakuraTerrain& terrain, PhotoSakuraPlantType& out) {
        const std::array<Engine::Vector3, 4> radii = { Engine::Vector3(0.22f, 0.13f, 0.18f), Engine::Vector3(0.16f, 0.12f, 0.2f), Engine::Vector3(0.26f, 0.16f, 0.21f),
            Engine::Vector3(0.14f, 0.09f, 0.12f) };
        for (std::size_t variant = 0; variant < radii.size(); ++variant) {
            PhotoSakuraLodMeshes lods;
            lods[0] = CreateRockMesh(device, radii[variant], 200u + static_cast<std::uint32_t>(variant) * 7u);
            if (lods[0] == nullptr) {
                return false;
            }
            out.m_variants.push_back(std::move(lods));
        }
        const float half = -terrain.m_origin.x;
        Engine::VegetationScatterRule rule;
        rule.m_density = 1.5f;
        rule.m_maxSlopeDegrees = 35.0f;
        rule.m_edgeFalloff = 0.05f;
        rule.m_clusterScale = 3.0f;
        rule.m_clusterStrength = 0.6f;
        rule.m_minScale = 0.25f;
        rule.m_maxScale = 1.25f;
        rule.m_sinkDepth = 0.05f;
        rule.m_groundAlignment = 1.0f;
        rule.m_variantCount = static_cast<std::uint32_t>(radii.size());
        rule.m_seed = 61;
        rule.m_minX = half - 14.0f;
        rule.m_maxX = half + 14.0f;
        rule.m_minZ = half - 14.0f;
        rule.m_maxZ = half + 14.0f;
        std::optional<std::vector<Engine::VegetationInstance>> instances = Engine::TryScatterVegetation(*terrain.m_field, nullptr, rule);
        if (!instances) {
            return false;
        }
        // 小さい石を多く、大きい石を少なく
        for (std::size_t i = 0; i < instances->size(); ++i) {
            const float size = Hash01(static_cast<std::int32_t>(i), 8, 331);
            (*instances)[i].m_scale *= 0.2f + 0.8f * size * size * size;
        }
        std::erase_if(*instances, [half](const Engine::VegetationInstance& instance) {
            const float x = instance.m_position.x - half;
            const float z = instance.m_position.z - half;
            return std::hypot(x - kPhotoSakuraFirePosition.x, z - kPhotoSakuraFirePosition.z) < 1.1f || std::hypot(x - kPhotoSakuraTreePosition.x, z - kPhotoSakuraTreePosition.z) < 1.0f;
        });
        out.m_instances = std::move(*instances);
        return true;
    }

    /// @brief 積もった花びらの板（地面に沿って寝かせた小さな板。根元ほど多い）を作る。
    [[nodiscard]] bool TryCreateGroundPetals(Engine::GraphicsDevice& device, const PhotoSakuraTerrain& terrain, PhotoSakuraPlantType& out) {
        PhotoSakuraLodMeshes lods;
        lods[0] = Engine::CreatePlaneMesh(device);
        if (lods[0] == nullptr) {
            return false;
        }
        out.m_variants.push_back(std::move(lods));
        const float half = -terrain.m_origin.x;
        out.m_instances.reserve(kGroundPetalCount);
        for (std::uint32_t i = 0; i < kGroundPetalCount; ++i) {
            const auto index = static_cast<std::int32_t>(i);
            const float radius = 0.6f + (kGroundPetalRadius - 0.6f) * std::pow(Hash01(index, 1, 301), 2.3f);
            const float angle = Hash01(index, 2, 303) * Engine::Math::kPi * 2.0f;
            const float x = kPhotoSakuraTreePosition.x + std::cos(angle) * radius;
            const float z = kPhotoSakuraTreePosition.z + std::sin(angle) * radius;
            if (std::hypot(x - kPhotoSakuraFirePosition.x, z - kPhotoSakuraFirePosition.z) < 0.85f) {
                continue;
            }
            const float localX = x + half;
            const float localZ = z + half;
            const std::optional<float> height = terrain.m_field->TryGetHeight(localX, localZ);
            const std::optional<Engine::Vector3> normal = terrain.m_field->TryGetNormal(localX, localZ);
            if (!height || !normal) {
                continue;
            }
            Engine::VegetationInstance instance;
            instance.m_position = Engine::Vector3(localX, *height + 0.012f + 0.012f * Hash01(index, 3, 305), localZ);
            instance.m_yaw = Hash01(index, 4, 307) * Engine::Math::kPi * 2.0f;
            instance.m_scale = 0.06f + 0.05f * Hash01(index, 5, 309);
            instance.m_burnAndTilt = Engine::PackVegetationInstanceBurnAndTilt({ 0.0f, *normal });
            instance.m_packed = Engine::PackVegetationInstanceExtras({ 0, Hash01(index, 6, 311) * 2.0f - 1.0f, Hash01(index, 7, 313), 0 });
            out.m_instances.push_back(instance);
        }
        return true;
    }

    /// @brief 山の森の木を作る（コナラとスギを 3 本ずつ、LOD 4 段で、樹皮と葉を別の Mesh に）。
    /// @note  段 0〜2 は木の生成の 3 段。段 3 は、同じ種で、細い枝を刈る太さ（LodCut2）と葉の塊の枡（LodClump）を上げた型から作った段 2 の形
    ///        （骨組みは同じなので、幹と太い枝と冠の形は段 2 と合う。樹皮の添字は数百〜千ほどになる）。
    [[nodiscard]] bool TryCreateForest(Engine::GraphicsDevice& device, const PhotoSakuraTerrain& terrain, PhotoSakuraAssets& assets) {
        assets.m_forestBark.m_lodCount = 4;
        assets.m_forestLeaves.m_lodCount = 4;
        for (std::uint32_t variant = 0; variant < 6; ++variant) {
            Engine::TreeType type = Engine::MakeTreeTypePreset(variant < 3 ? Engine::TreeTypePreset::Konara : Engine::TreeTypePreset::Sugi);
            // 遠くから見る木なので、葉を大きく多くして、幹の棒が目立たないようにする
            type.Set(Engine::TreeParam::LeafSize, type.Get(Engine::TreeParam::LeafSize) * 1.9);
            type.Set(Engine::TreeParam::LeafPerNode, type.Get(Engine::TreeParam::LeafPerNode) * 1.7);
            if (variant < 3) {
                type.Set(Engine::TreeParam::CrownBase, 0.15);
            }
            const Engine::TreeModelData tree = Engine::GenerateTree(type, 400u + variant);
            Engine::TreeType coarseType = type;
            coarseType.Set(Engine::TreeParam::LodCut2, kForestCoarseCut);
            coarseType.Set(Engine::TreeParam::LodClump, type.Get(Engine::TreeParam::LodClump) * kForestCoarseClumpScale);
            Engine::TreeGenerateOptions coarseOptions;
            coarseOptions.m_buildLods = { false, false, true };
            const Engine::TreeModelData coarseTree = Engine::GenerateTree(coarseType, 400u + variant, coarseOptions);
            PhotoSakuraLodMeshes bark;
            PhotoSakuraLodMeshes leaves;
            for (std::size_t lod = 0; lod < 4; ++lod) {
                const std::optional<Engine::TreeMeshLod>& source = lod < 3 ? tree.m_lods[lod] : coarseTree.m_lods[2];
                if (source.has_value()) {
                    const Engine::TreeMeshLod& data = *source;
                    bark[lod] = CreateRangeMesh(device, data, 0, data.m_barkAliveIndexCount, true);
                    leaves[lod] = CreateRangeMesh(device, data, data.m_barkIndexCount, data.m_cardAliveIndexCount, true);
                }
                // 形の無い段は、1 つ細かい段の形を使う
                if (bark[lod] == nullptr && lod > 0) {
                    bark[lod] = bark[lod - 1];
                }
                if (leaves[lod] == nullptr && lod > 0) {
                    leaves[lod] = leaves[lod - 1];
                }
                if (bark[lod] == nullptr || leaves[lod] == nullptr) {
                    return false;
                }
            }
            assets.m_forestBark.m_variants.push_back(std::move(bark));
            assets.m_forestLeaves.m_variants.push_back(std::move(leaves));
        }
        const float half = -terrain.m_origin.x;
        Engine::VegetationScatterRule rule;
        rule.m_density = kForestDensity;
        rule.m_maxSlopeDegrees = 46.0f;
        rule.m_minHeight = -2.0f; // 平らな所にも森を置く（縁は下で半径で決める）
        rule.m_maxHeight = 290.0f;
        rule.m_edgeFalloff = 0.01f;
        rule.m_clusterScale = 40.0f;
        rule.m_clusterStrength = 0.15f;
        rule.m_minScale = 0.8f;
        rule.m_maxScale = 1.45f;
        rule.m_variantCount = 6;
        rule.m_seed = 83;
        std::optional<std::vector<Engine::VegetationInstance>> instances = Engine::TryScatterVegetation(*terrain.m_field, nullptr, rule);
        if (!instances) {
            return false;
        }
        // 森の縁: 草の終わりより内側から始めて地面の端を隠す。半径をノイズでずらして一直線にせず、縁の木は低くして、奥へ行くほど高くする
        const auto edgeRadius = [](float x, float z) { return kForestStartRadius + kForestEdgeWander * Fbm(x * 0.021f + 3.0f, z * 0.021f + 9.0f, 3, 95); };
        std::erase_if(*instances, [half, &edgeRadius](const Engine::VegetationInstance& instance) {
            const float x = instance.m_position.x - half;
            const float z = instance.m_position.z - half;
            return std::hypot(x, z) < edgeRadius(x, z);
        });
        for (Engine::VegetationInstance& instance : *instances) {
            const float x = instance.m_position.x - half;
            const float z = instance.m_position.z - half;
            instance.m_scale *= 0.55f + 0.45f * Smoothstep(0.0f, kForestEdgeDepth, std::hypot(x, z) - edgeRadius(x, z));
        }
        assets.m_forestLeaves.m_instances = *instances;
        assets.m_forestBark.m_instances = std::move(*instances);
        return true;
    }

    /// @brief 桜の根元から張り出す根の 1 本（幹の周りの角度、張り出す長さ（m）、高さで消える速さ（m）、尾根の鋭さ、ねじれ（ラジアン））。
    struct TrunkRoot final {
        float m_angle;
        float m_length;
        float m_falloff;
        float m_sharpness;
        float m_twist;
    };
    constexpr std::array<TrunkRoot, 5> kTrunkRoots = { {
        { 0.16f, 0.62f, 0.34f, 13.0f, 0.4f },
        { 1.21f, 0.42f, 0.46f, 17.0f, -0.31f },
        { 2.65f, 0.7f, 0.4f, 14.0f, 0.29f },
        { 3.7f, 0.28f, 0.3f, 12.0f, -0.24f },
        { 5.12f, 0.5f, 0.5f, 16.0f, -0.33f },
    } };

    /// @brief 地面を這う根の 1 本（幹の周りの角度（ラジアン）、長さ（m）、付け根の太さ（m）、くねりの強さと位相）。
    struct SurfaceRoot final {
        float m_angle;
        float m_length;
        float m_radius;
        float m_wiggle;
        float m_phase;
    };
    // 根元の張り出し（kTrunkRoots）の向きに合わせて、そこから地面を這わせる
    constexpr std::array<SurfaceRoot, 5> kSurfaceRoots = { {
        { 0.16f, 2.3f, 0.18f, 0.22f, 0.3f },
        { 1.21f, 1.5f, 0.14f, 0.18f, 1.7f },
        { 2.65f, 2.6f, 0.20f, 0.25f, 2.9f },
        { 3.7f, 1.2f, 0.11f, 0.15f, 4.1f },
        { 5.12f, 1.9f, 0.15f, 0.2f, 5.3f },
    } };
    constexpr std::uint32_t kRootSegments = 28;
    constexpr std::uint32_t kRootSides = 10;

    /// @brief 地面を這う根の Mesh（桜の根元が原点。地面の高さに沿って半分ほど埋め、先ほど細くする。UV は周り × 長さ（樹皮の絵））。
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateSurfaceRootMesh(Engine::GraphicsDevice& device, float treeGroundHeight) {
        std::vector<Engine::VertexPositionNormalTexture> vertices;
        std::vector<std::uint32_t> indices;
        for (const SurfaceRoot& root : kSurfaceRoots) {
            const Engine::Vector3 outward(std::cos(root.m_angle), 0.0f, std::sin(root.m_angle));
            const Engine::Vector3 side(-outward.z, 0.0f, outward.x);
            // 道の点（付け根は幹の張り出しの中から始め、少し持ち上げて幹へつなぐ）
            std::array<Engine::Vector3, kRootSegments + 1> centers;
            std::array<float, kRootSegments + 1> radii{};
            for (std::uint32_t i = 0; i <= kRootSegments; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kRootSegments);
                const float along = 0.32f + root.m_length * t;
                const float sway = root.m_wiggle * t * std::sin(t * 5.5f + root.m_phase);
                const Engine::Vector3 flat = outward * along + side * sway;
                const float radius = root.m_radius * std::pow(1.0f - t, 1.3f) + 0.012f;
                const float ground = NearHeight(kPhotoSakuraTreePosition.x + flat.x, kPhotoSakuraTreePosition.z + flat.z) - treeGroundHeight + 0.05f;
                const float lift = 0.12f * (1.0f - t) * (1.0f - t);
                centers[i] = flat + Engine::Vector3(0.0f, ground + radius * 0.2f + lift, 0.0f);
                radii[i] = radius;
            }
            const auto base = static_cast<std::uint32_t>(vertices.size());
            float length = 0.0f;
            for (std::uint32_t i = 0; i <= kRootSegments; ++i) {
                const Engine::Vector3 forward = (centers[std::min(i + 1, kRootSegments)] - centers[i == 0 ? 0 : i - 1]).Normalized();
                const Engine::Vector3 right = forward.Cross(Engine::Vector3::Up()).Normalized();
                const Engine::Vector3 up = right.Cross(forward).Normalized();
                if (i > 0) {
                    length += (centers[i] - centers[i - 1]).Length();
                }
                for (std::uint32_t k = 0; k <= kRootSides; ++k) {
                    const float a = Engine::Math::kPi * 2.0f * static_cast<float>(k) / static_cast<float>(kRootSides);
                    const Engine::Vector3 normal = right * std::cos(a) + up * std::sin(a);
                    Engine::VertexPositionNormalTexture vertex;
                    vertex.m_position = centers[i] + normal * radii[i];
                    vertex.m_normal = normal;
                    vertex.m_texCoord = Engine::Vector2(static_cast<float>(k) / static_cast<float>(kRootSides), length * 1.4f);
                    vertices.push_back(vertex);
                }
            }
            for (std::uint32_t i = 0; i < kRootSegments; ++i) {
                for (std::uint32_t k = 0; k < kRootSides; ++k) {
                    const std::uint32_t a = base + i * (kRootSides + 1) + k;
                    const std::uint32_t b = a + kRootSides + 1;
                    indices.insert(indices.end(), { a, b, a + 1, a + 1, b, b + 1 });
                }
            }
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        return mesh->Create(device, vertices, indices) ? mesh : nullptr;
    }

    /// @brief 桜の幹と太い枝の形を崩す（縦の筋、こぶ、根元の張り出し）。法線は、変えた形から作り直す。
    void ShapeTrunk(const Engine::TreeMeshLod& lod, std::vector<Engine::VertexPositionNormalTexture>& vertices) {
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const Engine::TreeVertex& source = lod.m_vertices[i];
            if (source.m_kind != 0.0f) {
                continue; // 花の板
            }
            const float radius = source.m_offset.Length();
            if (radius <= 1e-4f) {
                continue;
            }
            const Engine::Vector3 direction = source.m_offset * (1.0f / radius);
            const float height = std::max(0.0f, source.m_center.y);
            const float angle = std::atan2(direction.z, direction.x);
            const float thick = Smoothstep(0.05f, 0.22f, radius);
            // 太さのむら: ゆるい楕円と、高さでねじれる起伏
            const float oval = 0.105f * std::cos(2.0f * angle + height * 0.8f);
            const float irregular = 0.056f * std::sin(3.0f * angle - height * 1.9f + 0.7f) + 0.033f * std::sin(7.0f * angle + 0.74f * std::sin(height * 3.0f + angle));
            const Engine::Vector3 surface = source.m_center + direction * radius;
            const float knots = 0.1f * (Fbm(surface.x * 2.3f + surface.y * 1.3f + 11.0f, surface.z * 2.3f - surface.y * 1.1f + 5.0f, 3, 57) - 0.5f);
            // 根: 角度ごとの尾根が、根元で強く張り出し、上へ行くほど細く消える（少しねじれながら幹に入る）
            float rootReach = 0.075f * std::exp(-height / 0.3f);
            const float rootTwist = 1.0f - std::exp(-height / 0.55f);
            for (const TrunkRoot& root : kTrunkRoots) {
                const float ridge = std::exp(-root.m_sharpness * (1.0f - std::cos(angle - (root.m_angle + root.m_twist * rootTwist))));
                rootReach += root.m_length * std::exp(-height / root.m_falloff) * ridge;
            }
            vertices[i].m_position = source.m_center + direction * (radius * (1.0f + thick * (oval + irregular + knots)) + thick * rootReach);
            vertices[i].m_normal = Engine::Vector3(0.0f, 0.0f, 0.0f);
        }

        // 継ぎ目の頂点は同じ位置に 2 つあるので、位置でまとめて法線を足す
        const auto keyOf = [](const Engine::Vector3& p) {
            const auto x = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::round(p.x * 2000.0f)) & 0x1FFFFF);
            const auto y = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::round(p.y * 2000.0f)) & 0x1FFFFF);
            const auto z = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::round(p.z * 2000.0f)) & 0x1FFFFF);
            return x | (y << 21) | (z << 42);
        };
        std::unordered_map<std::uint64_t, Engine::Vector3> normals;
        normals.reserve(vertices.size());
        for (std::size_t i = 0; i + 2 < lod.m_barkAliveIndexCount; i += 3) {
            const std::uint32_t ia = lod.m_indices[i];
            const std::uint32_t ib = lod.m_indices[i + 1];
            const std::uint32_t ic = lod.m_indices[i + 2];
            Engine::Vector3 face = (vertices[ib].m_position - vertices[ia].m_position).Cross(vertices[ic].m_position - vertices[ia].m_position);
            // 面の向きは、元の法線に合わせる
            if (face.Dot(lod.m_vertices[ia].m_normal + lod.m_vertices[ib].m_normal + lod.m_vertices[ic].m_normal) < 0.0f) {
                face = face * -1.0f;
            }
            for (const std::uint32_t index : { ia, ib, ic }) {
                Engine::Vector3& normal = normals[keyOf(vertices[index].m_position)];
                normal = normal + face;
            }
        }
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            if (lod.m_vertices[i].m_kind != 0.0f) {
                continue;
            }
            const auto found = normals.find(keyOf(vertices[i].m_position));
            vertices[i].m_normal = found != normals.end() && found->second.Length() > 1e-8f ? found->second.Normalized() : lod.m_vertices[i].m_normal;
        }
    }
} // namespace

std::optional<PhotoSakuraAssets> TryCreatePhotoSakuraAssets(Engine::GraphicsDevice& device) {
    PhotoSakuraAssets assets;
    std::optional<PhotoSurfaceTextures> dirtSurface = TryCreatePhotoDirtTextures(device);
    std::optional<PhotoSurfaceTextures> barkSurface = TryCreatePhotoBarkTextures(device);
    std::optional<PhotoFireTextures> fireTextures = TryCreatePhotoFireTextures(device);
    if (!dirtSurface || !barkSurface || !fireTextures) {
        return std::nullopt;
    }
    assets.m_fireTextures = std::move(*fireTextures);
    assets.m_dirtSurface = std::move(*dirtSurface);
    assets.m_barkSurface = std::move(*barkSurface);
    if (!TryCreateTerrain(device, kNearSampleCount, kNearCellSize, NearHeight, assets.m_nearTerrain) || !PaintNearTerrain(assets.m_nearTerrain) ||
        !TryCreateTerrain(device, kFarSampleCount, kFarCellSize, FarHeight, assets.m_farTerrain) || !PaintFarTerrain(assets.m_farTerrain)) {
        return std::nullopt;
    }

    // 桜（LOD 0 の形を、樹皮と花の板の 2 つのサブメッシュの Mesh にする）。添字は [樹皮の生きている物 | 樹皮の枯れる物 | 板の生きている物 | 板の枯れる物] で、
    // 年齢 1 の形なので、生きている物だけを描く
    const Engine::TreeModelData tree = Engine::GenerateTree(MakeSakuraType(), 7, Engine::TreeGenerateOptions{ { true, false, false } });
    if (!tree.m_lods[0].has_value()) {
        return std::nullopt;
    }
    const Engine::TreeMeshLod& treeLod = *tree.m_lods[0];
    std::vector<Engine::VertexPositionNormalTexture> treeVertices;
    treeVertices.reserve(treeLod.m_vertices.size());
    for (const Engine::TreeVertex& source : treeLod.m_vertices) {
        Engine::VertexPositionNormalTexture vertex;
        vertex.m_position = source.m_center + source.m_offset;
        vertex.m_normal = source.m_normal;
        vertex.m_texCoord = Engine::Vector2(source.m_texCoord.x, source.m_kind != 0.0f ? 1.0f - source.m_texCoord.y : source.m_texCoord.y);
        treeVertices.push_back(vertex);
    }
    ShapeTrunk(treeLod, treeVertices);
    const Engine::SubMesh treeSubMeshes[] = {
        Engine::SubMesh{ "Bark", 0, treeLod.m_barkAliveIndexCount },
        Engine::SubMesh{ "Blossom", treeLod.m_barkIndexCount, treeLod.m_cardAliveIndexCount },
    };
    auto treeMesh = std::make_shared<Engine::Mesh>();
    if (!treeMesh->Create(device, treeVertices, treeLod.m_indices, treeSubMeshes)) {
        return std::nullopt;
    }
    assets.m_treeMesh = std::move(treeMesh);
    assets.m_treeHeight = static_cast<float>(tree.m_stats.m_height);
    assets.m_treeCrownWidth = static_cast<float>(tree.m_stats.m_crownWidth);
    assets.m_treeGroundHeight = NearHeight(kPhotoSakuraTreePosition.x, kPhotoSakuraTreePosition.z);
    assets.m_rootMesh = CreateSurfaceRootMesh(device, assets.m_treeGroundHeight); // 作れなければ根を出さない
    // 花びらが散り始める点（生きている花の板を、添字の並びで等間隔に選ぶ。板 1 枚は 6 添字）
    const std::uint32_t cardCount = treeLod.m_cardAliveIndexCount / 6;
    for (std::uint32_t i = 0; i < kPetalSpawnPointCount && cardCount > 0; ++i) {
        const std::uint32_t card = static_cast<std::uint32_t>(static_cast<std::uint64_t>(cardCount) * (2u * i + 1u) / (2u * kPetalSpawnPointCount));
        assets.m_petalSpawnPoints.push_back(treeLod.m_vertices[treeLod.m_indices[treeLod.m_barkIndexCount + card * 6]].m_center);
    }

    // 草（背の高い草と低い草を重ねて、地面が見えないくらいに詰める）
    Engine::GrassClumpDesc tall;
    tall.m_minBlades = 8;
    tall.m_maxBlades = 14;
    tall.m_radius = 0.17f;
    tall.m_minHeight = 0.55f;
    tall.m_maxHeight = 1.0f;
    tall.m_width = 0.032f;
    tall.m_bend = 0.55f;
    Engine::GrassClumpDesc low = tall;
    low.m_minBlades = 7;
    low.m_maxBlades = 12;
    low.m_minHeight = 0.28f;
    low.m_maxHeight = 0.55f;
    low.m_width = 0.036f;
    low.m_bend = 0.4f;
    if (!TryCreateGrassType(device, tall, 101, assets.m_tallGrass) || !TryCreateGrassType(device, low, 131, assets.m_shortGrass) ||
        !TryScatterGrass(assets.m_nearTerrain, kTallGrassDensity, 0.75f, 1.3f, 31, false, assets.m_tallGrass) ||
        !TryScatterGrass(assets.m_nearTerrain, kShortGrassDensity, 0.75f, 1.25f, 37, true, assets.m_shortGrass)) {
        return std::nullopt;
    }
    if (!TryCreateRocks(device, assets.m_nearTerrain, assets.m_rocks) || !TryCreateGroundPetals(device, assets.m_nearTerrain, assets.m_petals) ||
        !TryCreateForest(device, assets.m_farTerrain, assets)) {
        return std::nullopt;
    }
    return assets;
}
