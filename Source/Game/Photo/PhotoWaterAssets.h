#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Engine/Graphics/Water/WaterHeightField.h"
#include "Engine/Graphics/Water/WaterfallShape.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    class GraphicsDevice;
    class TerrainHeightField;
    struct TerrainMeshSet;
    class TerrainSurfaceMaps;
} // namespace Engine

/// @brief 撮影用の Scene「水面と滝」（作品 1 の 2）の材料。崖の上の小川が滝になって落ち、下の池に溜まり、手前へ流れ出る地形（川の線で彫る）と、
///        川の線から作った水面の点と滝。作るのに GraphicsDevice が要るので GameMain が作り、PhotoKit::m_loadWaterAssets で渡す（DemoScene の地形の見本と同じ作り）。
struct PhotoWaterAssets {
    std::shared_ptr<const Engine::TerrainHeightField> m_field;  ///< 地形の高さ（ローカル。点 (0, 0) が m_origin）
    std::shared_ptr<const Engine::TerrainMeshSet> m_meshes;     ///< 塊ごと・段ごとの Mesh
    std::shared_ptr<Engine::TerrainSurfaceMaps> m_surfaceMaps;  ///< 層の重み（0 草、1 土、2 岩、3 砂利）
    std::vector<std::uint8_t> m_chunkMaxLods;                   ///< 塊ごとの LOD の段の上限（水面がかかる塊を粗くしない）
    std::vector<Engine::WaterSample> m_waterSamples;            ///< 水面の点（地形と同じ格子。高さはローカル）
    std::vector<Engine::WaterfallDesc> m_waterfalls;            ///< 滝（ローカル）
    Engine::Vector3 m_poolCenter;                               ///< 滝つぼの真ん中（ローカル。y は水面）
    Engine::Vector3 m_downstream;                               ///< 滝つぼから下流への向き（水平の長さ 1）
    float m_lowestWaterLevel = 0.0f;                            ///< 水面のいちばん低い高さ（ローカル）
    Engine::Vector3 m_origin;                                   ///< 地形の点 (0, 0) のワールドの位置
    float m_size = 0.0f;                                        ///< 地形の 1 辺（m）
    std::uint32_t m_sampleCount = 0;                            ///< 地形と水面の格子の 1 辺の点の数
    float m_cellSize = 1.0f;                                    ///< 点の間隔（m）
};

/// @brief 材料を作る（数秒）。
/// @return 作れなければ std::nullopt（Error は作る所が出す）
[[nodiscard]] std::optional<PhotoWaterAssets> TryCreatePhotoWaterAssets(Engine::GraphicsDevice& device);
