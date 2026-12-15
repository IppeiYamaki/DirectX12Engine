#include "Game/Scenes/Tests/RenderBaselineTerrainView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MeshPrimitives.h"
#include "Engine/Graphics/Procedural/RockGenerator.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Terrain/RiverPath.h"
#include "Engine/Graphics/Terrain/TerrainHeightField.h"
#include "Engine/Graphics/Terrain/TerrainLayers.h"
#include "Engine/Graphics/Terrain/TerrainMeshSet.h"
#include "Engine/Graphics/Terrain/TerrainRiverCarve.h"
#include "Engine/Graphics/Terrain/TerrainSurfaceMaps.h"
#include "Engine/Graphics/Terrain/TerrainTexelMap.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Graphics/Vegetation/VegetationScatter.h"
#include "Engine/Graphics/VertexTypes.h"
#include "Engine/Scene/Components/FireLightComponent.h"
#include "Engine/Scene/Components/FogVolumeComponent.h"
#include "Engine/Scene/Components/TerrainComponent.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/Components/WaterSprayComponent.h"
#include "Engine/Scene/Components/WaterSurface.h"
#include "Engine/Scene/Components/Waterfall.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/WetnessSystem.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    // 値は DemoScene の地形の見本と同じ（DemoScene.cpp の定数と TryCreateMeshes・CreateTerrainSample・CreateStreamFog・CreateWildfire・CreateStreamSpray。
    // DemoScene を消した後は、ここが基準の絵の値の正になる）

    /// @brief 地形（65 × 65 の点、1 m の枡、64 m 四方）の点の数と間隔、置き場所（点 (0, 0) のワールドの位置）、LOD の段を下げる距離、色と粗さ。
    constexpr std::uint32_t kTerrainSampleCount = 65;
    constexpr float kTerrainCellSize = 1.0f;
    constexpr Engine::Vector3 kTerrainPosition(-32.0f, -3.0f, 4.0f);
    constexpr std::array<float, Engine::kTerrainLodCount - 1> kTerrainLodDistances{ 16.0f, 32.0f, 48.0f };
    constexpr Engine::Vector4 kTerrainColor(0.36f, 0.45f, 0.24f, 1.0f);
    constexpr float kTerrainRoughness = 0.95f;

    /// @brief 地形の層（0 草、1 土、2 岩、3 砂利）の絵と、土の色と粗さ、絵 1 枚ぶんの大きさ（m）と高さの混ぜ。
    constexpr std::string_view kTerrainGrassBaseColorPath = "Textures/Terrain/Grass_BaseColor.png";
    constexpr std::string_view kTerrainGrassSurfacePath = "Textures/Terrain/Grass_Surface.png";
    constexpr std::string_view kTerrainRockBaseColorPath = "Textures/Terrain/Rock_BaseColor.png";
    constexpr std::string_view kTerrainRockNormalPath = "Textures/Terrain/Rock_Normal.png";
    constexpr std::string_view kTerrainRockSurfacePath = "Textures/Terrain/Rock_Surface.png";
    constexpr std::string_view kTerrainGravelBaseColorPath = "Textures/Terrain/Gravel_BaseColor.png";
    constexpr std::string_view kTerrainGravelSurfacePath = "Textures/Terrain/Gravel_Surface.png";
    constexpr Engine::Vector3 kTerrainDirtColor(0.44f, 0.34f, 0.24f);
    constexpr float kTerrainDirtRoughness = 0.9f;
    constexpr std::array<float, 4> kTerrainLayerTileSizes{ 3.0f, 3.0f, 4.0f, 1.5f };
    constexpr std::array<float, 4> kTerrainLayerHeightBlends{ 0.6f, 0.3f, 0.7f, 0.8f };

    /// @brief 重みを塗る決まり（砂利は水際からこの幅まで、土は水際の帯と草地のまだら、岩は急な所。法線の y の閾値）。
    constexpr float kTerrainGravelShoreWidth = 0.6f;
    constexpr float kTerrainDirtShoreWidth = 2.1f;
    constexpr float kTerrainDirtPatchStart = 0.72f;
    constexpr float kTerrainDirtPatchFull = 0.9f;
    constexpr float kTerrainRockSlopeStart = 0.906f;
    constexpr float kTerrainRockSlopeFull = 0.743f;
    /// @brief 遠景の色むらと近景の粒（強さと大きさ（m））。
    constexpr float kTerrainColorVariation = 0.08f;
    constexpr float kTerrainColorVariationSize = 18.0f;
    constexpr float kTerrainGrain = 0.35f;
    constexpr float kTerrainGrainSize = 0.15f;
    /// @brief 重ね表示の丸い印（地形のローカルの中心と半径（枡）。縁の 1 枡の黄の線だけ）。
    constexpr float kTerrainOverlayCenterX = 16.0f;
    constexpr float kTerrainOverlayCenterZ = 14.0f;
    constexpr float kTerrainOverlayRadius = 6.0f;
    constexpr Engine::TerrainTexel kTerrainOverlayRim{ 255, 215, 70, 210 };

    /// @brief 小川の制御点（地形のローカルの x と z。奥の上流から手前の下流へ）。水面の幅・中心の深さ・岸の幅（m）と、滝の印（すぐ下流が落ち込み、次の点が淵）。
    struct StreamPoint final {
        float m_x;
        float m_z;
        float m_width;
        float m_depth;
        float m_bankWidth;
        bool m_isWaterfall;
    };
    constexpr std::array<StreamPoint, 7> kStream{ {
        { 50.0f, 68.0f, 2.5f, 0.35f, 3.0f, false },
        { 46.0f, 54.0f, 2.5f, 0.35f, 3.0f, false },
        { 54.0f, 42.0f, 3.0f, 0.4f, 3.5f, false },
        { 45.0f, 31.0f, 3.0f, 0.4f, 3.0f, true },
        { 46.0f, 25.0f, 6.0f, 0.9f, 3.0f, false },
        { 52.0f, 12.0f, 3.0f, 0.4f, 3.5f, false },
        { 48.0f, -4.0f, 3.0f, 0.4f, 3.5f, false },
    } };
    /// @brief 小川の水位（線の上の点の元の高さに足す値）、落ち込みの落差、折れ線の間隔（m）、水面がかかる塊の LOD の段の上限。
    constexpr float kStreamLevelOffset = -0.5f;
    constexpr float kStreamFallDrop = 0.9f;
    constexpr float kStreamSpacing = 1.0f;
    constexpr std::uint32_t kStreamMaxLod = 1;

    /// @brief 滝つぼの水しぶき: 下流へ飛ばす速さ（m/秒）、当たる線の前後の奥行きの半分（m）、当たる線 1 m あたりの毎秒の数（しずく、密なしぶき、泡の輪、霧）。
    constexpr float kSprayForwardSpeed = 1.5f;
    constexpr float kSprayHalfDepth = 0.5f;
    constexpr float kSprayDropletPerMeter = 40.0f;
    constexpr float kSprayCloudPerMeter = 20.0f;
    constexpr float kSprayFoamPerMeter = 1.5f;
    constexpr float kSprayMistPerMeter = 1.0f;

    /// @brief 斜面の野火: 燃える点の数と、線の始まりと終わり（地形のローカルの x と z）と、横の揺れ（m）。
    constexpr std::size_t kWildfirePointCount = 30;
    constexpr float kWildfireStartX = 18.0f;
    constexpr float kWildfireStartZ = 30.0f;
    constexpr float kWildfireEndX = 30.0f;
    constexpr float kWildfireEndZ = 40.0f;
    constexpr float kWildfireWobble = 1.2f;

    /// @brief 原点の近くの燃える点の列（shot12_nearfire.patch。数、最初の点、x と z の間隔、z の段の数）。
    constexpr int kNearFirePointCount = 12;
    constexpr Engine::Vector3 kNearFireStart(-1.5f, 0.05f, 0.5f);
    constexpr float kNearFireSpacingX = 0.25f;
    constexpr float kNearFireSpacingZ = 0.15f;
    constexpr int kNearFireRowCount = 3;

    /// @brief 川霧の箱を置く小川の区間（kStream の点の番号の組）と、箱の横・長さの余り、高さ、地面からの中心の高さ（m）、濃さ、縁のやわらかさ、上への落ち方。
    constexpr std::array<std::array<std::size_t, 2>, 3> kStreamFogSegments{ { { 1, 2 }, { 3, 4 }, { 5, 6 } } };
    constexpr float kStreamFogSideMargin = 8.0f;
    constexpr float kStreamFogLengthMargin = 4.0f;
    constexpr float kStreamFogHeight = 3.0f;
    constexpr float kStreamFogCenterAboveGround = 1.0f;
    constexpr float kStreamFogDensity = 0.12f;
    constexpr float kStreamFogEdgeSoftness = 0.7f;
    constexpr float kStreamFogHeightFalloff = 0.8f;

    /// @brief 石の変種ごとの大きさ（軸ごとの半径。m）、形の種の始まり、足元の半径、LOD の段を下げる距離、色と粗さ、岩肌の絵の大きさ・苔の量・濡れの帯の幅。
    constexpr std::array<Engine::Vector3, 8> kRockRadii{ Engine::Vector3(0.55f, 0.32f, 0.42f), Engine::Vector3(0.38f, 0.40f, 0.36f),
        Engine::Vector3(0.62f, 0.22f, 0.50f), Engine::Vector3(0.48f, 0.30f, 0.55f), Engine::Vector3(0.42f, 0.34f, 0.40f), Engine::Vector3(0.70f, 0.28f, 0.45f),
        Engine::Vector3(0.35f, 0.26f, 0.32f), Engine::Vector3(0.58f, 0.38f, 0.52f) };
    constexpr std::uint32_t kRockSeedBase = 101;
    constexpr float kRockFootprintRadius = 0.45f;
    constexpr std::array<float, Engine::kRockLodCount - 1> kRockLodDistances{ 15.0f, 40.0f };
    constexpr Engine::Vector4 kRockColor(1.0f, 1.0f, 1.0f, 1.0f);
    constexpr float kRockRoughness = 0.9f;
    constexpr float kRockTileSize = 1.2f;
    constexpr float kRockMossAmount = 0.85f;
    constexpr float kRockWetFade = 0.3f;
    /// @brief 低木の大きさ（軸ごとの半径。m）、球の分け方、描く最大の距離、色と粗さ。
    constexpr Engine::Vector3 kBushRadii(0.55f, 0.45f, 0.55f);
    constexpr std::uint32_t kBushSegments = 12;
    constexpr float kBushMaxDistance = 45.0f;
    constexpr Engine::Vector4 kBushColor(0.18f, 0.34f, 0.13f, 1.0f);
    constexpr float kBushRoughness = 0.85f;
    /// @brief 草木の、水際からの距離を測る範囲（m）。
    constexpr float kVegetationShoreRange = 8.0f;

    /// @brief 滝つぼの下流のカメラ（shot12_spraycam.patch）: 高さを測る滝つぼの点（地形のローカルの x と z）、カメラの位置と見る点（地形のローカル。高さは滝つぼの地面からの差）。
    constexpr float kSprayPoolX = 45.4f;
    constexpr float kSprayPoolZ = 28.9f;
    constexpr Engine::Vector3 kSprayCameraOffset(48.5f, 3.0f, 19.0f);
    constexpr Engine::Vector3 kSprayTargetOffset(45.4f, 1.0f, 28.9f);

    /// @brief 地形の高さ（ローカルの x と z。奥ほど高い丘に、ゆるい波と細かい凸凹を足す。m）。
    [[nodiscard]] float TerrainHeight(float x, float z) {
        const float depth = std::clamp(z / 64.0f, 0.0f, 1.0f);
        const float rise = depth * depth * (3.0f - 2.0f * depth);
        return 7.0f * rise * (0.65f + 0.35f * std::sin(x * 0.17f) * std::cos(z * 0.09f)) + 0.6f * std::sin(x * 0.41f + z * 0.27f);
    }

    /// @brief 0〜1 に収めて、端でなめらかにつなぐ段（edge0 で 0、edge1 で 1。edge0 > edge1 なら逆向き）。
    [[nodiscard]] float SmoothStep(float edge0, float edge1, float value) {
        const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /// @brief 層の重みと重ね表示を決まりで塗る（1 枡 1 画素。砂利は水の中と水際、岩は急な所、土は水際の帯と草地のまだら、草は残り）。
    /// @return 絵に書けなければ（Error は書く所が出す）false
    [[nodiscard]] bool PaintSurface(Engine::TerrainSurfaceMaps& maps, const Engine::TerrainHeightField& field, const Engine::TerrainRiverField& shoreField) {
        const std::uint32_t width = maps.GetWidth();
        const std::uint32_t height = maps.GetHeight();
        const std::uint32_t sampleCountX = field.GetSampleCountX();
        const float cellSize = field.GetCellSize();
        std::vector<Engine::TerrainTexel> weights(static_cast<std::size_t>(width) * height);
        std::vector<Engine::TerrainTexel> overlay(weights.size());
        for (std::uint32_t cellZ = 0; cellZ < height; ++cellZ) {
            for (std::uint32_t cellX = 0; cellX < width; ++cellX) {
                // 枡の真ん中の傾きと、4 つの角の水際までの距離の平均
                const float x = (static_cast<float>(cellX) + 0.5f) * cellSize;
                const float z = (static_cast<float>(cellZ) + 0.5f) * cellSize;
                const Engine::Vector3 normal = field.TryGetNormal(x, z).value_or(Engine::Vector3::Up());
                const std::size_t corner = static_cast<std::size_t>(cellZ) * sampleCountX + cellX;
                const float shore = 0.25f * (shoreField.m_shoreDistances[corner] + shoreField.m_shoreDistances[corner + 1] + shoreField.m_shoreDistances[corner + sampleCountX] + shoreField.m_shoreDistances[corner + sampleCountX + 1]);
                const float gravel = 1.0f - SmoothStep(0.0f, kTerrainGravelShoreWidth, shore);
                const float rock = SmoothStep(kTerrainRockSlopeStart, kTerrainRockSlopeFull, normal.y);
                const float dirtBand = 1.0f - SmoothStep(kTerrainGravelShoreWidth, kTerrainDirtShoreWidth, shore);
                const float dirtPatch = SmoothStep(kTerrainDirtPatchStart, kTerrainDirtPatchFull, 0.5f + 0.5f * std::sin(x * 0.23f + 1.3f) * std::cos(z * 0.19f - 0.4f));
                float remaining = 1.0f - gravel;
                const float rockWeight = rock * remaining;
                remaining -= rockWeight;
                const float dirtWeight = std::max(dirtBand, dirtPatch) * remaining;
                const float grassWeight = remaining - dirtWeight;
                const auto toByte = [](float weight) { return static_cast<std::uint8_t>(std::lround(std::clamp(weight, 0.0f, 1.0f) * 255.0f)); };
                const std::size_t texel = static_cast<std::size_t>(cellZ) * width + cellX;
                weights[texel] = { toByte(grassWeight), toByte(dirtWeight), toByte(rockWeight), toByte(gravel) };
                // 重ね表示: 丸い印（縁の 1 枡の黄の線だけ。中は塗らない）
                const float distance = std::hypot(static_cast<float>(cellX) + 0.5f - kTerrainOverlayCenterX, static_cast<float>(cellZ) + 0.5f - kTerrainOverlayCenterZ);
                if (distance > kTerrainOverlayRadius - 0.5f && distance <= kTerrainOverlayRadius + 0.5f) {
                    overlay[texel] = kTerrainOverlayRim;
                }
            }
        }
        const Engine::TerrainTexelRect all{ 0, 0, width, height };
        return maps.GetWeightMap(0).Write(all, weights) && maps.GetOverlayMap().Write(all, overlay);
    }

    /// @brief 半径 1 の球を、軸ごとの半径 radii につぶした形の Mesh を作る（法線は、つぶした面に合わせて作り直す）。
    /// @return 作れなければ nullptr（Error は作る所が出す）
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateEllipsoidMesh(Engine::GraphicsDevice& device, const Engine::Vector3& radii, std::uint32_t segments) {
        std::optional<Engine::MeshGeometry> geometry = Engine::TryBuildSphereGeometry(1.0f, segments);
        if (!geometry) {
            return nullptr;
        }
        for (Engine::VertexPositionNormalTexture& vertex : geometry->m_vertices) {
            // 長さ 1 の点 p を軸ごとに伸ばした面の法線は、p ÷ 半径（軸ごと）の向き
            const Engine::Vector3 unit = vertex.m_position;
            vertex.m_position = unit.Scale(radii);
            vertex.m_normal = Engine::Vector3(unit.x / radii.x, unit.y / radii.y, unit.z / radii.z).Normalized();
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        if (!mesh->Create(device, geometry->m_vertices, geometry->m_indices)) {
            return nullptr;
        }
        return mesh;
    }

    /// @brief 石の変種の形の決め（大きさは kRockRadii、種は変種ごと、切り口は 2〜4 を順に回す）。
    [[nodiscard]] Engine::RockShapeDesc MakeRockShape(std::size_t variant) {
        Engine::RockShapeDesc desc;
        desc.m_seed = kRockSeedBase + static_cast<std::uint32_t>(variant);
        desc.m_size = kRockRadii[variant];
        desc.m_cutCount = 2 + static_cast<std::uint32_t>(variant % 3);
        return desc;
    }

    /// @brief 岩の形の Mesh を作る（段 lod）。
    /// @return 作れなければ nullptr（Error は作る所が出す）
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateRockMesh(Engine::GraphicsDevice& device, const Engine::RockShapeDesc& desc, std::uint32_t lod) {
        const std::optional<Engine::MeshGeometry> geometry = Engine::TryGenerateRockGeometry(desc, lod);
        if (!geometry) {
            return nullptr;
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        if (!mesh->Create(device, geometry->m_vertices, geometry->m_indices)) {
            return nullptr;
        }
        return mesh;
    }

    /// @brief 石を散らす決まり（小川の水際の両側 4 m までに、傾きに沿わせて、少し埋めて置く）。
    [[nodiscard]] Engine::VegetationScatterRule MakeRockRule() {
        Engine::VegetationScatterRule rule;
        rule.m_density = 0.6f;
        rule.m_maxSlopeDegrees = 50.0f;
        rule.m_minShoreDistance = -0.4f;
        rule.m_maxShoreDistance = 4.0f;
        rule.m_edgeFalloff = 0.8f;
        rule.m_minScale = 0.35f;
        rule.m_maxScale = 1.0f;
        rule.m_sinkDepth = 0.1f;
        rule.m_footprintRadius = kRockFootprintRadius;
        rule.m_groundAlignment = 1.0f;
        rule.m_variantCount = static_cast<std::uint32_t>(kRockRadii.size());
        rule.m_seed = 11;
        return rule;
    }

    /// @brief 低木を散らす決まり（水際から 1.5 m より離れた、傾き 28 度までの斜面に、群れにして、まっすぐ立てて置く）。
    [[nodiscard]] Engine::VegetationScatterRule MakeBushRule() {
        Engine::VegetationScatterRule rule;
        rule.m_density = 0.35f;
        rule.m_maxSlopeDegrees = 28.0f;
        rule.m_minShoreDistance = 1.5f;
        rule.m_clusterScale = 10.0f;
        rule.m_clusterStrength = 0.8f;
        rule.m_minScale = 0.6f;
        rule.m_maxScale = 1.5f;
        rule.m_sinkDepth = 0.15f;
        rule.m_seed = 23;
        return rule;
    }

    /// @brief 地形の材料（PhotoKit が初めて呼ばれたときに 1 回だけ作る。作れなければ nullptr）。
    [[nodiscard]] std::shared_ptr<const RenderBaselineTerrainAssets> LoadAssets(const PhotoKit& kit) {
        return kit.m_loadRenderBaselineTerrain ? kit.m_loadRenderBaselineTerrain() : nullptr;
    }

    /// @brief 地形と層と草木を置く（地形は GameObject の位置に置く。回転と拡大縮小は使わない）。
    Engine::GameObject& CreateTerrain(Engine::Scene& scene, const PhotoKit& kit, const RenderBaselineTerrainAssets& assets) {
        Engine::GameObject& terrain = scene.CreateObject("TerrainSample");
        terrain.GetTransform().SetLocalPosition(kTerrainPosition);
        Engine::TerrainComponent& component = terrain.AddComponent<Engine::TerrainComponent>();
        component.SetTerrain(assets.m_field, assets.m_meshes);
        component.SetChunkMaxLods(assets.m_chunkMaxLods);
        component.SetLodDistances(kTerrainLodDistances);
        auto material = std::make_shared<Engine::Material>(kit.m_terrainShader != nullptr ? kit.m_terrainShader : kit.m_pbrShader, kTerrainColor);
        material->SetRoughness(kTerrainRoughness);
        component.SetMaterial(std::move(material));
        component.SetSurfaceMaps(assets.m_surfaceMaps);
        // 小川の水面: 地形の範囲の中は、小川のいちばん低い水面の高さを水面として答える（地形の濡れの絵で川べりが濡れる）
        const float streamWaterHeight = kTerrainPosition.y + assets.m_streamLowestWaterLevel;
        constexpr float terrainSize = static_cast<float>(kTerrainSampleCount - 1) * kTerrainCellSize;
        static_cast<void>(scene.GetWetness().AddWaterSurface([streamWaterHeight, terrainSize](const Engine::Vector3& point) -> std::optional<float> {
            const Engine::Vector3 local = point - kTerrainPosition;
            const bool isInside = local.x >= 0.0f && local.z >= 0.0f && local.x <= terrainSize && local.z <= terrainSize;
            return isInside ? std::optional<float>(streamWaterHeight) : std::nullopt;
        }));
        Engine::AssetManager& assetManager = scene.GetServices().GetAssetManager();
        std::array<Engine::TerrainLayerDesc, 4> layers;
        layers[0].m_baseColorTexture = assetManager.LoadTexture(kTerrainGrassBaseColorPath);
        layers[0].m_surfaceTexture = assetManager.LoadTexture(kTerrainGrassSurfacePath, Engine::TextureColorSpace::Data);
        layers[1].m_baseColor = kTerrainDirtColor; // 土は絵を持たない（基本色と粗さだけの層）
        layers[1].m_roughness = kTerrainDirtRoughness;
        layers[2].m_baseColorTexture = assetManager.LoadTexture(kTerrainRockBaseColorPath);
        layers[2].m_normalTexture = assetManager.LoadTexture(kTerrainRockNormalPath, Engine::TextureColorSpace::Data);
        layers[2].m_surfaceTexture = assetManager.LoadTexture(kTerrainRockSurfacePath, Engine::TextureColorSpace::Data);
        layers[2].m_isTriplanar = true; // 急な所に出る層なので、三平面で貼る
        layers[3].m_baseColorTexture = assetManager.LoadTexture(kTerrainGravelBaseColorPath);
        layers[3].m_surfaceTexture = assetManager.LoadTexture(kTerrainGravelSurfacePath, Engine::TextureColorSpace::Data);
        for (std::size_t layer = 0; layer < layers.size(); ++layer) {
            layers[layer].m_tileSize = kTerrainLayerTileSizes[layer];
            layers[layer].m_heightBlend = kTerrainLayerHeightBlends[layer];
        }
        component.SetLayers(layers);
        component.SetColorVariation(kTerrainColorVariation);
        component.SetColorVariationSize(kTerrainColorVariationSize);
        component.SetGrain(kTerrainGrain);
        component.SetGrainSize(kTerrainGrainSize);

        // 草木: 地形の子（同じ位置）に置く（インスタンスの位置は地形のローカル）。Material のシェーダーは使われない（草木の標準のシェーダーで描く）
        Engine::GameObject& vegetation = scene.CreateObject("VegetationSample");
        vegetation.GetTransform().SetParent(&terrain.GetTransform(), false);
        Engine::VegetationComponent& plants = vegetation.AddComponent<Engine::VegetationComponent>();
        Engine::VegetationMeshTypeDesc rocks;
        rocks.m_lodCount = Engine::kRockLodCount;
        for (std::size_t lod = 0; lod < kRockLodDistances.size(); ++lod) {
            rocks.m_lodDistances[lod] = kRockLodDistances[lod];
        }
        for (std::size_t variant = 0; variant < kRockRadii.size(); ++variant) {
            Engine::VegetationMeshVariant& meshes = rocks.m_variants.emplace_back();
            for (std::size_t lod = 0; lod < Engine::kRockLodCount; ++lod) {
                meshes.m_lodMeshes[lod] = assets.m_rockMeshes[variant * Engine::kRockLodCount + lod];
            }
        }
        // 岩肌: 地形の岩の層と同じ絵を三平面で貼り、上向きの面に苔、小川の水面のいちばん低い所より下を濡らす
        rocks.m_material = std::make_shared<Engine::Material>(kit.m_pbrShader, kRockColor);
        rocks.m_material->SetRoughness(kRockRoughness);
        rocks.m_material->SetBaseColorTexture(assetManager.LoadTexture(kTerrainRockBaseColorPath));
        rocks.m_material->SetNormalTexture(assetManager.LoadTexture(kTerrainRockNormalPath, Engine::TextureColorSpace::Data));
        rocks.m_material->SetMetallicRoughnessTexture(assetManager.LoadTexture(kTerrainRockSurfacePath, Engine::TextureColorSpace::Data));
        rocks.m_material->SetOcclusionTexture(assetManager.LoadTexture(kTerrainRockSurfacePath, Engine::TextureColorSpace::Data));
        rocks.m_material->SetTriplanar(kRockTileSize);
        Engine::MaterialMossSettings moss;
        moss.m_amount = kRockMossAmount;
        rocks.m_material->SetMoss(moss);
        rocks.m_material->SetWetBelow(kTerrainPosition.y + assets.m_streamLowestWaterLevel, kRockWetFade);
        if (const std::optional<std::uint32_t> type = plants.AddMeshType(rocks)) {
            plants.SetInstances(*type, assets.m_rocks);
        }
        Engine::VegetationMeshTypeDesc bushes;
        bushes.m_variants.emplace_back().m_lodMeshes[0] = assets.m_bushMesh;
        bushes.m_maxDistance = kBushMaxDistance;
        bushes.m_shouldCastShadows = true; // 低木は影を落とす（石は小さいので落とさない）
        bushes.m_windBend = 1.0f;          // 風で揺らす（VegetationComponent の既定のそよ風。時刻で決まる）
        bushes.m_material = std::make_shared<Engine::Material>(kit.m_pbrShader, kBushColor);
        bushes.m_material->SetRoughness(kBushRoughness);
        if (const std::optional<std::uint32_t> type = plants.AddMeshType(bushes)) {
            plants.SetInstances(*type, assets.m_bushes);
        }
        return terrain;
    }

    /// @brief 小川の水面と滝を、地形の子に置く（値はワールドに置くので、地形の位置を足す）。
    void CreateStreamWater(Engine::Scene& scene, Engine::GameObject& terrain, const RenderBaselineTerrainAssets& assets) {
        if (!assets.m_streamWaterSamples.empty()) {
            Engine::GameObject& streamWater = scene.CreateObject("StreamWater");
            streamWater.GetTransform().SetParent(&terrain.GetTransform(), false);
            Engine::WaterSurface& water = streamWater.AddComponent<Engine::WaterSurface>();
            Engine::WaterGridDesc grid;
            grid.m_origin = kTerrainPosition;
            grid.m_cellSize = kTerrainCellSize;
            grid.m_width = kTerrainSampleCount;
            grid.m_height = kTerrainSampleCount;
            std::vector<Engine::WaterSample> samples = assets.m_streamWaterSamples;
            for (Engine::WaterSample& sample : samples) {
                sample.m_surfaceHeight += kTerrainPosition.y;
            }
            if (water.SetGrid(grid)) {
                static_cast<void>(water.SetSamples(samples));
            }
        }
        for (std::size_t index = 0; index < assets.m_streamWaterfalls.size(); ++index) {
            Engine::GameObject& fall = scene.CreateObject(index == 0 ? std::string("StreamWaterfall") : "StreamWaterfall" + std::to_string(index + 1));
            fall.GetTransform().SetParent(&terrain.GetTransform(), false);
            Engine::WaterfallDesc desc = assets.m_streamWaterfalls[index];
            // 物の位置は落ち口の真ん中（滝は Transform を使わない）
            fall.GetTransform().SetLocalPosition((desc.m_lipStart + desc.m_lipEnd) * 0.5f);
            desc.m_lipStart += kTerrainPosition;
            desc.m_lipEnd += kTerrainPosition;
            desc.m_poolHeight += kTerrainPosition.y;
            fall.AddComponent<Engine::Waterfall>().SetDesc(desc);
        }
    }

    /// @brief 川霧の箱を、小川の区間ごとに、彫った後の地面の少し上に、流れの向きへ伸ばして置く。
    void CreateStreamFog(Engine::Scene& scene, Engine::GameObject& terrain, const RenderBaselineTerrainAssets& assets) {
        for (const std::array<std::size_t, 2>& segment : kStreamFogSegments) {
            const StreamPoint& from = kStream[segment[0]];
            const StreamPoint& to = kStream[segment[1]];
            const float middleX = 0.5f * (from.m_x + to.m_x);
            const float middleZ = 0.5f * (from.m_z + to.m_z);
            const std::optional<float> ground = assets.m_field->TryGetHeight(middleX, middleZ);
            if (!ground) {
                continue;
            }
            const Engine::Vector3 direction(to.m_x - from.m_x, 0.0f, to.m_z - from.m_z);
            const float length = direction.Length();
            if (length <= 0.0f) {
                continue;
            }
            Engine::GameObject& fog = scene.CreateObject("StreamFog");
            fog.GetTransform().SetParent(&terrain.GetTransform(), false);
            fog.GetTransform().SetLocalPosition(Engine::Vector3(middleX, *ground + kStreamFogCenterAboveGround, middleZ));
            fog.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(direction / length, Engine::Vector3::Up()));
            Engine::FogVolumeComponent& volume = fog.AddComponent<Engine::FogVolumeComponent>();
            volume.SetSize(Engine::Vector3(std::max(from.m_width, to.m_width) + kStreamFogSideMargin, kStreamFogHeight, length + kStreamFogLengthMargin));
            volume.SetDensity(kStreamFogDensity);
            volume.SetEdgeSoftness(kStreamFogEdgeSoftness);
            volume.SetHeightFalloff(kStreamFogHeightFalloff);
        }
    }

    /// @brief 斜面の野火（燃える点を、地形のローカルの線の上に横に揺らしながら並べ、地面の高さに置く。点はワールド）。
    void CreateWildfire(Engine::Scene& scene, Engine::GameObject& terrain, const RenderBaselineTerrainAssets& assets) {
        std::vector<Engine::Vector3> points;
        points.reserve(kWildfirePointCount);
        for (std::size_t i = 0; i < kWildfirePointCount; ++i) {
            const float along = static_cast<float>(i) / static_cast<float>(kWildfirePointCount - 1);
            const float x = kWildfireStartX + (kWildfireEndX - kWildfireStartX) * along + std::sin(along * 17.0f) * kWildfireWobble;
            const float z = kWildfireStartZ + (kWildfireEndZ - kWildfireStartZ) * along + std::cos(along * 11.0f) * kWildfireWobble;
            if (const std::optional<float> ground = assets.m_field->TryGetHeight(x, z)) {
                points.push_back(kTerrainPosition + Engine::Vector3(x, *ground + 0.05f, z));
            }
        }
        Engine::GameObject& fire = scene.CreateObject("Wildfire");
        fire.GetTransform().SetParent(&terrain.GetTransform(), false);
        fire.AddComponent<Engine::FireLightComponent>().SetBurningPoints(points);
    }

    /// @brief 原点の近くの燃える点の列（shot12_nearfire.patch。地形の子にしない。点はワールド）。
    void CreateNearFire(Engine::Scene& scene) {
        std::vector<Engine::Vector3> points;
        points.reserve(kNearFirePointCount);
        for (int i = 0; i < kNearFirePointCount; ++i) {
            points.push_back(kNearFireStart + Engine::Vector3(kNearFireSpacingX * static_cast<float>(i), 0.0f, kNearFireSpacingZ * static_cast<float>(i % kNearFireRowCount)));
        }
        scene.CreateObject("NearFire").AddComponent<Engine::FireLightComponent>().SetBurningPoints(points);
    }

    /// @brief 滝つぼの水しぶき（滝ごとに、幕が滝つぼの水面に当たる線に沿って、川幅いっぱいに出す。数は線 1 m あたりの数 × 線の長さ × 落差の倍率）。
    void CreateStreamSpray(Engine::Scene& scene, Engine::GameObject& terrain, const RenderBaselineTerrainAssets& assets) {
        for (std::size_t index = 0; index < assets.m_streamWaterfalls.size(); ++index) {
            Engine::WaterfallDesc desc = assets.m_streamWaterfalls[index];
            desc.m_lipStart += kTerrainPosition;
            desc.m_lipEnd += kTerrainPosition;
            desc.m_poolHeight += kTerrainPosition.y;
            const std::optional<Engine::WaterfallShape> shape = Engine::TryComputeWaterfallShape(desc);
            if (!shape) {
                continue;
            }
            const float halfWidth = Engine::GetWaterfallImpactHalfWidth(*shape);
            const float width = 2.0f * halfWidth;
            const Engine::FallSprayScale fall = Engine::ComputeFallSprayScale(shape->m_drop);
            Engine::WaterSpraySource source;
            source.m_position = Engine::GetWaterfallImpactCenter(*shape);
            source.m_velocity = Engine::Vector3(0.0f, fall.m_upSpeed, 0.0f) + shape->m_forward * kSprayForwardSpeed;
            source.m_halfLine = shape->m_across * halfWidth;
            source.m_halfDepth = shape->m_forward * kSprayHalfDepth;
            source.m_dropletRate = kSprayDropletPerMeter * fall.m_droplet * width;
            source.m_cloudRate = kSprayCloudPerMeter * fall.m_cloud * width;
            source.m_foamRate = kSprayFoamPerMeter * fall.m_foam * width;
            source.m_mistRate = kSprayMistPerMeter * fall.m_mist * width;
            Engine::GameObject& spray = scene.CreateObject(index == 0 ? std::string("StreamSpray") : "StreamSpray" + std::to_string(index + 1));
            spray.GetTransform().SetParent(&terrain.GetTransform(), false);
            spray.AddComponent<Engine::WaterSprayComponent>().SetSources(std::span<const Engine::WaterSpraySource>(&source, 1));
        }
    }
} // namespace

std::optional<RenderBaselineTerrainAssets> TryCreateRenderBaselineTerrainAssets(Engine::GraphicsDevice& device) {
    RenderBaselineTerrainAssets assets;
    // 高さの格子を式で作る
    std::vector<float> heights;
    heights.reserve(static_cast<std::size_t>(kTerrainSampleCount) * kTerrainSampleCount);
    for (std::uint32_t z = 0; z < kTerrainSampleCount; ++z) {
        for (std::uint32_t x = 0; x < kTerrainSampleCount; ++x) {
            heights.push_back(TerrainHeight(static_cast<float>(x) * kTerrainCellSize, static_cast<float>(z) * kTerrainCellSize));
        }
    }
    // 小川: 制御点を通る曲線を折れ線にし、水位を「その点の元の高さより少し下。下流へ上がらない」に置いてから、高さを彫る
    std::vector<Engine::RiverPathPoint> streamControls;
    for (const StreamPoint& control : kStream) {
        Engine::RiverPathPoint point;
        point.m_position = Engine::Vector3(control.m_x, 0.0f, control.m_z);
        point.m_width = control.m_width;
        point.m_depth = control.m_depth;
        point.m_bankWidth = control.m_bankWidth;
        point.m_isWaterfall = control.m_isWaterfall;
        streamControls.push_back(point);
    }
    std::vector<Engine::RiverPathPoint> streamPoints = Engine::SubdivideRiverPathPoints(streamControls, kStreamSpacing);
    for (std::size_t index = 0; index < streamPoints.size(); ++index) {
        Engine::Vector3& position = streamPoints[index].m_position;
        position.y = TerrainHeight(position.x, position.z) + kStreamLevelOffset;
        if (index > 0) {
            const float drop = streamPoints[index - 1].m_isWaterfall ? kStreamFallDrop : 0.0f;
            position.y = std::min(position.y, streamPoints[index - 1].m_position.y - drop);
        }
    }
    assets.m_streamLowestWaterLevel = std::ranges::min(streamPoints, {}, [](const Engine::RiverPathPoint& point) { return point.m_position.y; }).m_position.y;
    const std::optional<Engine::RiverPath> stream = Engine::RiverPath::TryCreate(std::move(streamPoints));
    if (!stream) {
        return std::nullopt;
    }
    const std::span<const Engine::RiverPath> streams(&*stream, 1);
    assets.m_streamWaterfalls = Engine::MakeWaterfallsFromRivers(streams);
    if (!Engine::TryCarveTerrainRivers(heights, kTerrainSampleCount, kTerrainSampleCount, kTerrainCellSize, streams)) {
        return std::nullopt;
    }
    const std::optional<Engine::TerrainRiverField> streamField = Engine::TryComputeTerrainRiverField(kTerrainSampleCount, kTerrainSampleCount, kTerrainCellSize, streams, 0.0f);
    if (!streamField) {
        return std::nullopt;
    }
    assets.m_chunkMaxLods = Engine::ComputeTerrainRiverChunkMaxLods(*streamField, 0.0f, kStreamMaxLod);
    // 小川の水面: 彫った後の高さを川床にして、地形と同じ点の格子で、川の線から水の点を作る
    Engine::WaterGridDesc streamGrid;
    streamGrid.m_cellSize = kTerrainCellSize;
    streamGrid.m_width = kTerrainSampleCount;
    streamGrid.m_height = kTerrainSampleCount;
    assets.m_streamWaterSamples = Engine::MakeWaterSamplesFromRivers(streamGrid, streams, [&heights](float x, float z) {
        const auto column = static_cast<std::size_t>(std::lround(x / kTerrainCellSize));
        const auto row = static_cast<std::size_t>(std::lround(z / kTerrainCellSize));
        return heights[row * kTerrainSampleCount + column];
    });
    std::optional<Engine::TerrainHeightField> field = Engine::TerrainHeightField::TryCreate(std::move(heights), kTerrainSampleCount, kTerrainSampleCount, kTerrainCellSize);
    if (!field) {
        return std::nullopt;
    }
    std::optional<Engine::TerrainMeshSet> terrainMeshes = Engine::TryCreateTerrainMeshSet(device, *field);
    if (!terrainMeshes) {
        return std::nullopt;
    }
    assets.m_field = std::make_shared<const Engine::TerrainHeightField>(std::move(*field));
    assets.m_meshes = std::make_shared<const Engine::TerrainMeshSet>(std::move(*terrainMeshes));
    // 草木: 石（変種 × LOD）と低木の形を作り、決まりで散らす（置き場所は地形のローカル）
    for (std::size_t variant = 0; variant < kRockRadii.size(); ++variant) {
        for (std::uint32_t lod = 0; lod < Engine::kRockLodCount; ++lod) {
            if (assets.m_rockMeshes.emplace_back(CreateRockMesh(device, MakeRockShape(variant), lod)) == nullptr) {
                return std::nullopt;
            }
        }
    }
    assets.m_bushMesh = CreateEllipsoidMesh(device, kBushRadii, kBushSegments);
    if (assets.m_bushMesh == nullptr) {
        return std::nullopt;
    }
    const std::optional<Engine::TerrainRiverField> shoreField =
        Engine::TryComputeTerrainRiverField(kTerrainSampleCount, kTerrainSampleCount, kTerrainCellSize, streams, kVegetationShoreRange);
    if (!shoreField) {
        return std::nullopt;
    }
    std::optional<std::vector<Engine::VegetationInstance>> rocks = Engine::TryScatterVegetation(*assets.m_field, &*shoreField, MakeRockRule());
    std::optional<std::vector<Engine::VegetationInstance>> bushes = Engine::TryScatterVegetation(*assets.m_field, &*shoreField, MakeBushRule());
    if (!rocks || !bushes) {
        return std::nullopt;
    }
    assets.m_rocks = std::move(*rocks);
    assets.m_bushes = std::move(*bushes);
    // 層の重みと重ね表示の絵（1 枡 1 画素）。作ってから決まりで塗る
    auto surfaceMaps = std::make_shared<Engine::TerrainSurfaceMaps>();
    if (!surfaceMaps->Create(device, kTerrainSampleCount - 1, kTerrainSampleCount - 1) || !PaintSurface(*surfaceMaps, *assets.m_field, *shoreField)) {
        return std::nullopt;
    }
    assets.m_surfaceMaps = std::move(surfaceMaps);
    return assets;
}

void CreateRenderBaselineTerrainView(Engine::Scene& scene, const PhotoKit& kit, const RenderBaselineTerrainOptions& options) {
    const std::shared_ptr<const RenderBaselineTerrainAssets> assets = LoadAssets(kit);
    if (assets == nullptr) {
        ENGINE_LOG_WARN("RenderBaselineTestScene: the terrain view could not create its terrain assets; it shows the main objects only.");
        return;
    }
    // 置く順は DemoScene の CreateTerrainSample と同じ（地形と草木、水面、滝、川霧、野火、水しぶき）
    Engine::GameObject& terrain = CreateTerrain(scene, kit, *assets);
    CreateStreamWater(scene, terrain, *assets);
    CreateStreamFog(scene, terrain, *assets);
    if (options.m_hasWildfire) {
        CreateWildfire(scene, terrain, *assets);
    }
    CreateStreamSpray(scene, terrain, *assets);
    if (options.m_hasNearFire) {
        CreateNearFire(scene);
    }
}

std::optional<RenderBaselineCamera> TryGetRenderBaselineSprayCamera(const PhotoKit& kit) {
    const std::shared_ptr<const RenderBaselineTerrainAssets> assets = LoadAssets(kit);
    if (assets == nullptr) {
        return std::nullopt;
    }
    const float pool = assets->m_field->TryGetHeight(kSprayPoolX, kSprayPoolZ).value_or(0.0f);
    // 足す順は差分と同じ（地形の位置 + (x, 滝つぼの高さ + 差, z)）
    return RenderBaselineCamera{ kTerrainPosition + Engine::Vector3(kSprayCameraOffset.x, pool + kSprayCameraOffset.y, kSprayCameraOffset.z),
        kTerrainPosition + Engine::Vector3(kSprayTargetOffset.x, pool + kSprayTargetOffset.y, kSprayTargetOffset.z) };
}
