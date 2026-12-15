#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Graphics/Water/WaterHeightField.h"
#include "Engine/Graphics/Water/WaterfallShape.h"
#include "Game/Scenes/Tests/RenderBaselineViews.h"

namespace Engine {
    class GraphicsDevice;
    class Mesh;
    class Scene;
    class TerrainHeightField;
    struct TerrainMeshSet;
    class TerrainSurfaceMaps;
} // namespace Engine

struct PhotoKit;

/// @brief 描画の基準の場面の地形の視点（terrain 系の見せ方）の材料。DemoScene の地形の見本（64 m 四方の丘と小川、滝、草木の石と低木）と同じ物を、同じ式で作る。
/// @note  作るのに GraphicsDevice が要るので GameMain が作り、PhotoKit::m_loadRenderBaselineTerrain で渡す（初めて呼んだときに 1 回だけ作る）。
///        値は DemoScene の TryCreateMeshes と同じ（DemoScene を消した後は、RenderBaselineTerrainView.cpp の値が基準の絵の値の正になる）。
struct RenderBaselineTerrainAssets {
    std::shared_ptr<const Engine::TerrainHeightField> m_field; ///< 地形の高さ（ローカル）
    std::shared_ptr<const Engine::TerrainMeshSet> m_meshes;    ///< 塊ごと・段ごとの Mesh
    std::vector<std::uint8_t> m_chunkMaxLods;                  ///< 塊ごとの LOD の段の上限（小川の水面がかかる塊）
    std::shared_ptr<Engine::TerrainSurfaceMaps> m_surfaceMaps; ///< 層の重みと重ね表示の絵（決まりで塗った物）
    std::vector<std::shared_ptr<Engine::Mesh>> m_rockMeshes;   ///< 石の形（変種 8 × LOD 3。並びは 変種 × 3 + LOD）
    std::shared_ptr<Engine::Mesh> m_bushMesh;                  ///< 低木の形（つぶした球）
    std::vector<Engine::WaterSample> m_streamWaterSamples;     ///< 小川の水面の点（地形と同じ格子。水面の高さはローカル）
    std::vector<Engine::WaterfallDesc> m_streamWaterfalls;     ///< 小川の滝（ローカル）
    float m_streamLowestWaterLevel = 0.0f;                     ///< 小川の水面のいちばん低い高さ（ローカル）
    std::vector<Engine::VegetationInstance> m_rocks;           ///< 石の置き場所（ローカル）
    std::vector<Engine::VegetationInstance> m_bushes;          ///< 低木の置き場所（ローカル）
};

/// @brief 地形の視点の材料を作る（Release で 1 秒ほど）。
/// @return 作れなければ std::nullopt（Error は作る所が出す）
[[nodiscard]] std::optional<RenderBaselineTerrainAssets> TryCreateRenderBaselineTerrainAssets(Engine::GraphicsDevice& device);

/// @brief 地形の視点で置く物の選び（見せ方ごとに替える物）。
struct RenderBaselineTerrainOptions {
    bool m_hasWildfire = true;  ///< 斜面の野火を置く（DemoScene の既定。shot12_nowildfire.patch が外す）
    bool m_hasNearFire = false; ///< 原点の近くに小さな燃える点の列を置く（shot12_nearfire.patch）
};

/// @brief 地形の視点の物（地形、草木、小川の水面と滝、川霧、野火、滝つぼの水しぶき）を置く。材料を作れなければ、何も置かずに Warn を 1 行出す。
void CreateRenderBaselineTerrainView(Engine::Scene& scene, const PhotoKit& kit, const RenderBaselineTerrainOptions& options);

/// @brief 滝つぼの下流から滝つぼを見るカメラ（shot12_spraycam.patch と同じ。高さは滝つぼの地面の高さから決める）。
/// @return 材料を作れなければ std::nullopt
[[nodiscard]] std::optional<RenderBaselineCamera> TryGetRenderBaselineSprayCamera(const PhotoKit& kit);
