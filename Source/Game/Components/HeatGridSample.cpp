#include "Game/Components/HeatGridSample.h"

#include <cmath>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Graphics/GpuBuffer.h"
#include "Engine/Graphics/GpuCompute.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/HeatDiffusion.h"

namespace {
    /// @brief 1 フレームに進める歩の数（多いほど速く広がる）。
    constexpr int kStepsPerFrame = 2;
    /// @brief 色に直すときに熱へ掛ける数（HeatGridPS の g_custom[0].w。熱 2 で一番熱い色）。
    constexpr float kDisplayScale = 0.5f;
} // namespace

HeatGridSample::HeatGridSample(std::shared_ptr<Engine::Material> material) : m_material(std::move(material)) {
    ENGINE_ASSERT(m_material != nullptr, "HeatGridSample needs the material of the plate.");
    m_materialWriter.Attach(m_material);
}

void HeatGridSample::SetMaterial(std::shared_ptr<Engine::Material> material) {
    m_material = std::move(material);
    m_materialWriter.Attach(m_material); // 前の Material に書いた番号は、ここで手放す
}

void HeatGridSample::OnStart() {
    if (m_material == nullptr) {
        ENGINE_LOG_WARN("HeatGridSample has no material of the plate. It does nothing.");
        return; // m_shader が nullptr のままなので、Update も何もしない
    }
    // シェーダーと格子を作る前に 0 にする（途中で止まっても、編集の値に残った古い番号の枡を読まない）
    m_materialWriter.Write(0, Engine::Vector4());
    m_shader = GetServices().GetAssetManager().LoadComputeShader("HeatDiffusionCS.hlsl");
    if (m_shader == nullptr) {
        return; // Error は LoadComputeShader が出す
    }
    // 2 本の格子（0 で始める。初めの中身は全体の大きさで渡す）
    const std::vector<float> zeros(static_cast<std::size_t>(kGridSize) * kGridSize, 0.0f);
    Engine::GpuBufferDesc desc;
    desc.m_kind = Engine::GpuBufferKind::Structured;
    desc.m_elementSize = sizeof(float);
    desc.m_elementCount = kGridSize * kGridSize;
    desc.m_isUnorderedAccess = true;
    for (std::size_t i = 0; i < m_buffers.size(); ++i) {
        desc.m_name = i == 0 ? L"HeatGridA" : L"HeatGridB";
        m_buffers[i] = GetServices().GetGpuCompute().CreateBuffer(desc, std::as_bytes(std::span<const float>(zeros)));
        if (m_buffers[i] == nullptr) {
            m_shader.reset(); // Error は GpuBuffer が出す。何もしない
            return;
        }
    }
    ApplyMaterial();
}

void HeatGridSample::Update(float deltaTime) {
    if (m_shader == nullptr) {
        return;
    }
    m_time += deltaTime;
    // 熱の源は、格子の真ん中の周りを円を描いて動く
    const float angle = m_time * 0.8f;
    const float radius = static_cast<float>(kGridSize) * 0.3f;
    const float center = static_cast<float>(kGridSize) * 0.5f;
    HeatDiffusionCB constants;
    constants.g_heatWidth = kGridSize;
    constants.g_heatHeight = kGridSize;
    constants.g_heatRate = 0.22f;
    constants.g_heatCooling = 0.997f;
    constants.g_heatSourceX = static_cast<std::uint32_t>(center + radius * std::cos(angle));
    constants.g_heatSourceY = static_cast<std::uint32_t>(center + radius * std::sin(angle));
    constants.g_heatSourceAmount = 6.0f;
    Engine::GpuCompute& compute = GetServices().GetGpuCompute();
    for (int step = 0; step < kStepsPerFrame; ++step) {
        const std::uint32_t next = 1 - m_current;
        if (!compute.Dispatch(MakeHeatDiffusionDispatch(m_shader, constants, m_buffers[m_current], m_buffers[next]))) {
            return; // Error か Warn は GpuCompute が出す
        }
        m_current = next;
    }
    ApplyMaterial();
}

void HeatGridSample::OnDestroy() {
    // 格子を手放す前に、Material に渡した番号を手放し、0 で描く形にする（HeatGridPS は、幅が 0 なら枡を読まない）。戻さないと、この Component だけを外して
    // 板を描き続けたときに、板の PS が、Material に残った番号の枡を読む（手放した枡は、遅延解放の後にほかの資源へ貸し直される）
    m_materialWriter.Release();
}

void HeatGridSample::ApplyMaterial() {
    // 番号は float に入れて渡す（枡の番号は 2^24 より小さいので、そのまま戻る。HeatGridPS が uint に直す）
    const auto index = static_cast<float>(m_buffers[m_current]->GetSrvIndex());
    m_materialWriter.Write(0, Engine::Vector4(index, static_cast<float>(kGridSize), static_cast<float>(kGridSize), kDisplayScale));
}

// 値の欄は無い（Material は資産の参照なので E2。ほかは実行時の値）。名前から足せるように登録だけする（エンジン化の E1）
void HeatGridSample::Describe(Engine::TypeBuilder<HeatGridSample>& t) {
    // OnStart の前に入れる物（後から替えるのは考えない）なので、インスペクターでは替えない（ファイルの読み込みでは入れる）
    ENGINE_PROPERTY(t, "material", GetMaterial, SetMaterial).Label("Material", "Material").InspectorReadOnly();
}

ENGINE_REGISTER_COMPONENT(HeatGridSample, "Game");
