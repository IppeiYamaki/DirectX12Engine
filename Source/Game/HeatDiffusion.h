#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "Engine/Graphics/GpuCompute.h"

namespace Engine {
    class ComputeShader;
    class GpuBuffer;
} // namespace Engine

// 熱の広がりの計算シェーダー（Assets/Shaders/HeatDiffusionCS.hlsl）を流す 2 つの Component（HeatGridSample と ComputeSelfCheck）が使う助け（9e4 の a④。
// Component ではないので、Source/Game の直下に置く）: CS の定数の並び、CPU の同じ計算、1 歩の頼みを作る関数。

/// @brief 熱の広がりの計算シェーダー（Assets/Shaders/HeatDiffusionCS.hlsl）の b11 の定数（cbuffer HeatDiffusionBuffer と同じ並びと名前。9e4 の a④）。
///        どちらかを変えたら、同じコミットでもう一方も直す（DX11-CB-001・002）。
struct alignas(16) HeatDiffusionCB {
    std::uint32_t g_heatWidth = 0;    ///< 格子の幅（点の数）
    std::uint32_t g_heatHeight = 0;   ///< 格子の高さ
    float g_heatRate = 0.2f;          ///< 隣と混ぜる割合（0〜0.25）
    float g_heatCooling = 1.0f;       ///< 1 歩ごとに掛ける冷え（1 なら冷えない）
    std::uint32_t g_heatSourceX = 0;  ///< 熱の源の点
    std::uint32_t g_heatSourceY = 0;
    float g_heatSourceAmount = 0.0f;  ///< 源の点に 1 歩ごとに足す熱
    float g_heatPad0 = 0.0f;
};
static_assert(sizeof(HeatDiffusionCB) == 32);

/// @brief HeatDiffusionCS の 1 つの群のスレッドの数（1 辺。HLSL の HEAT_GROUP_SIZE と同じ）。
inline constexpr std::uint32_t kHeatDiffusionGroupSize = 8;

/// @brief CPU で 1 歩進める（HeatDiffusionCS.hlsl と同じ式と同じ順の演算。起動のときの自己確かめ（ComputeSelfCheck）の答え）。
/// @param constants   CS に渡すのと同じ定数（格子の大きさ、混ぜる割合、冷え、熱の源）
/// @param source      今の格子（幅 × 高さ）
/// @param destination 次の格子（同じ大きさ。source と重ねない）
void StepHeatDiffusionCpu(const HeatDiffusionCB& constants, std::span<const float> source, std::span<float> destination);

/// @brief 1 歩の計算の頼みを作る（source を読み、destination に書く。群の数は格子の大きさを kHeatDiffusionGroupSize で切り上げて割った数）。
/// @param shader      熱の広がりの CS（AssetManager::LoadComputeShader("HeatDiffusionCS.hlsl") の物）
/// @param constants   b11 に渡す定数
/// @param source      読む格子（float の並び。幅 × 高さ。nullptr にしない）
/// @param destination 書く格子（source と同じ大きさで、UAV を許す、別のバッファ。nullptr にしない）
/// @return GpuCompute::Dispatch に渡す頼み
[[nodiscard]] Engine::GpuComputeDispatch MakeHeatDiffusionDispatch(const std::shared_ptr<const Engine::ComputeShader>& shader, const HeatDiffusionCB& constants,
    const std::shared_ptr<Engine::GpuBuffer>& source, const std::shared_ptr<Engine::GpuBuffer>& destination);
