#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

namespace Engine {
    class ComputeShader;
    class GpuBuffer;
} // namespace Engine

/// @brief Game の計算シェーダーの口（GpuCompute。9e4）の見本: 64 × 64 の格子の熱の広がりを、毎フレーム計算シェーダー（Assets/Shaders/HeatDiffusionCS.hlsl）で
///        進め、同じ GameObject の板の Material（Assets/Shaders/HeatGridPS.hlsl。格子を枡の番号で直に読む）で色に描く。
/// @note  2 本の構造化バッファを交互に使う（読む方と書く方）。熱の源の点は、格子の中を円を描いて動く。頼みは Update で積むので、Debug の停止の間は進まない。
///        DemoScene では、空の親 ComputeSamples の子にして、操作 ToggleComputeSamples（H）で出す・消す（既定は消したまま。消している間は Update が呼ばれず、計算も流れない）。
class HeatGridSample final : public Engine::Component {
public:
    /// @param material 板の Material（HeatGridPS のシェーダー。nullptr はアサート）。描く間だけの g_custom[0] に、今の格子の SRV の枡の番号と大きさを毎フレーム書く（編集して保存する値は変えない）
    explicit HeatGridSample(std::shared_ptr<Engine::Material> material);

    /// @brief 既定の値（Material なし）で作る。Material は OnStart の前に SetMaterial で入れる（エンジン化の E0 ②。無いまま OnStart に来たら、Warn を出して何もしない）。
    HeatGridSample() = default;

    /// @brief 欄の表（板の Material。インスペクターでは替えない。エンジン化の E2 ③）。
    static void Describe(Engine::TypeBuilder<HeatGridSample>& t);

    /// @brief 板の Material（HeatGridPS のシェーダー）。OnStart の前に入れる（後から替えるのは考えない）。
    void SetMaterial(std::shared_ptr<Engine::Material> material);
    [[nodiscard]] const std::shared_ptr<Engine::Material>& GetMaterial() const { return m_material; }

private:
    void OnStart() override;
    void Update(float deltaTime) override;
    void OnDestroy() override; ///< 描く間だけ書いた g_custom[0] を手放す（0 で描く。手放す格子の枡の番号を使わない）

    /// @brief 今の格子（m_buffers[m_current]）の番号と大きさを、描く間だけの g_custom[0] に書く。
    void ApplyMaterial();

    /// @brief 格子の点の数（1 辺）。
    static constexpr std::uint32_t kGridSize = 64;

    std::shared_ptr<Engine::Material> m_material;
    std::shared_ptr<Engine::ComputeShader> m_shader;          ///< 熱の広がりの CS（OnStart で読む。読めなければ nullptr で、何もしない）
    std::array<std::shared_ptr<Engine::GpuBuffer>, 2> m_buffers; ///< 交互に使う 2 本の格子（float の並び。UAV を許す）
    std::uint32_t m_current = 0;                              ///< 今の値が入っている方（m_buffers の番号）
    float m_time = 0.0f;                                      ///< 源の点を動かす時間（秒）
    Engine::MaterialRuntimeWriter m_materialWriter;           ///< 格子の番号を描く間だけ書く物（最後に置く: OnDestroy が無くても、格子より先に手放す）
};
