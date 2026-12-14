#include "Game/Components/DissolveSample.h"

#include <cmath>
#include <span>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/ColorSpace.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector4.h"

namespace {
    /// @brief 閾値の真ん中と振れ幅（0.05〜0.95 を往復する。0 と 1 に付けないのは、溶けきった球と元のままの球の時間を作らないため）。
    constexpr float kThresholdCenter = 0.5f;
    constexpr float kThresholdAmplitude = 0.45f;

    /// @brief インスペクターの周期、縁の幅、模様の大きさの速さと範囲（読み込みの値の検査にも使う）。
    constexpr float kPeriodDragSpeed = 0.05f;
    constexpr float kMinPeriod = 0.1f;
    constexpr float kMaxPeriod = 60.0f;
    constexpr float kEdgeWidthDragSpeed = 0.001f;
    constexpr float kMaxEdgeWidth = 0.5f;
    constexpr float kNoiseScaleDragSpeed = 0.05f;
    constexpr float kMinNoiseScale = 0.5f;
    constexpr float kMaxNoiseScale = 64.0f;
} // namespace

DissolveSample::DissolveSample(std::shared_ptr<Engine::Shader> dissolveShader, bool startsEnabled) : m_dissolveShader(std::move(dissolveShader)), m_startsEnabled(startsEnabled) {
    ENGINE_ASSERT(m_dissolveShader != nullptr, "DissolveSample needs the dissolve shader.");
}

void DissolveSample::Describe(Engine::TypeBuilder<DissolveSample>& t) {
    // 溶けるシェーダー（資産の欄。Scene のファイルには ShaderDesc の形で書く。off の間にだけ替えられる。エンジン化の E2 ②）
    ENGINE_PROPERTY(t, "dissolveShader", GetDissolveShader, SetDissolveShader).Label("溶けるシェーダー", "Dissolve shader");
    // 今の on / off は Material の一覧を差し替える、その瞬間の状態なので保存しない（保存するのは、OnStart で on にするか）
    ENGINE_PROPERTY(t, "dissolveEnabled", IsDissolveEnabled, SetDissolveEnabled).Label("溶かす", "Dissolve").NotSaved();
    ENGINE_PROPERTY(t, "startsEnabled", GetStartsEnabled, SetStartsEnabled).Label("OnStart で溶かす", "Starts enabled");
    // 4 つはセッターが無いので直に書き、溶ける写しの自由な値に書き直す（写しを作る前は何もしない。off の間は写しに書くだけで、見た目は変わらない）
    t.Field("period", &DissolveSample::m_period)
        .Label("周期（秒）", "Period (s)")
        .Speed(kPeriodDragSpeed)
        .Range(kMinPeriod, kMaxPeriod)
        .OnChanged(&DissolveSample::ApplyParameters);
    t.Field("edgeWidth", &DissolveSample::m_edgeWidth)
        .Label("縁の幅", "Edge width")
        .Speed(kEdgeWidthDragSpeed)
        .Range(0.0, kMaxEdgeWidth)
        .OnChanged(&DissolveSample::ApplyParameters);
    t.Field("noiseScale", &DissolveSample::m_noiseScale)
        .Label("模様の大きさ", "Noise scale")
        .Speed(kNoiseScaleDragSpeed)
        .Range(kMinNoiseScale, kMaxNoiseScale)
        .OnChanged(&DissolveSample::ApplyParameters);
    // 色の欄は 0〜1 に収まるので、1 を超える縁の色はコードで入れる（ParticleEmitter の色と同じ）
    t.Field("edgeColor", &DissolveSample::m_edgeColor).Label("縁の色", "Edge color").Color().OnChanged(&DissolveSample::ApplyParameters);
}

void DissolveSample::SetDissolveEnabled(bool isEnabled) {
    if (!EnsureMaterials()) {
        return;
    }
    m_isDissolveEnabled = isEnabled;
    // 一覧ごと入れ替える（SetMaterial は 1 つにまとめてしまうので使わない。材質が複数ある物も、元の一覧に戻る）
    GetGameObject().GetComponent<Engine::MeshRenderer>().SetMaterials(isEnabled ? m_dissolveMaterials : m_originalMaterials);
    if (isEnabled) {
        ApplyParameters();
    }
}

void DissolveSample::SetDissolveShader(std::shared_ptr<Engine::Shader> dissolveShader) {
    if (m_isDissolveEnabled) {
        ENGINE_LOG_WARN("DissolveSample cannot change the dissolve shader while it is enabled.");
        return;
    }
    m_dissolveShader = std::move(dissolveShader);
    m_originalMaterials.clear();
    m_dissolveMaterials.clear();
}

void DissolveSample::SetElapsedSeconds(float seconds) {
    m_time = seconds;
    if (m_isDissolveEnabled) {
        ApplyParameters();
    }
}

void DissolveSample::OnStart() {
    if (m_startsEnabled && !m_isDissolveEnabled) {
        SetDissolveEnabled(true);
    }
}

void DissolveSample::Update(float deltaTime) {
    if (!m_isDissolveEnabled) {
        return;
    }
    m_time += deltaTime;
    ApplyParameters();
}

bool DissolveSample::EnsureMaterials() {
    if (!m_dissolveMaterials.empty()) {
        return true;
    }
    if (m_dissolveShader == nullptr) {
        ENGINE_LOG_WARN("DissolveSample has no dissolve shader. It stays disabled.");
        return false;
    }
    const Engine::MeshRenderer* renderer = GetGameObject().FindComponent<Engine::MeshRenderer>();
    const std::span<const std::shared_ptr<Engine::Material>> materials = renderer != nullptr ? renderer->GetMaterials() : std::span<const std::shared_ptr<Engine::Material>>();
    bool hasMaterial = false;
    for (const std::shared_ptr<Engine::Material>& material : materials) {
        hasMaterial = hasMaterial || material != nullptr;
    }
    if (!hasMaterial) {
        ENGINE_LOG_ERROR("failed: DissolveSample needs a MeshRenderer with a material on the same GameObject.");
        return false;
    }
    // 元の Material ごとに、値とテクスチャはそのまま、シェーダーだけを溶けるシェーダーに替えた写しを作る（元が nullptr の番号は nullptr のまま）
    m_originalMaterials.assign(materials.begin(), materials.end());
    m_dissolveMaterials.clear();
    m_dissolveMaterials.reserve(m_originalMaterials.size());
    for (const std::shared_ptr<Engine::Material>& material : m_originalMaterials) {
        m_dissolveMaterials.push_back(material != nullptr ? material->CloneWithShader(m_dissolveShader) : nullptr);
    }
    return true;
}

void DissolveSample::ApplyParameters() {
    // 閾値は周期で 1 往復する正弦（0.05〜0.95）。時間は Update の deltaTime の和なので、時間の倍率と撮る差分の固定の刻みに従う
    const float phase = m_period > 0.0f ? 2.0f * Engine::Math::kPi * (m_time / m_period) : 0.0f;
    const float threshold = kThresholdCenter + kThresholdAmplitude * std::sin(phase);
    for (const std::shared_ptr<Engine::Material>& material : m_dissolveMaterials) {
        if (material != nullptr) {
            material->SetCustomParameter(0, Engine::Vector4(threshold, m_edgeWidth, m_noiseScale, 0.0f));
            // 縁の色は見た目の色で持ち、シェーダーへは線形の値で渡す（g_custom は Engine が直さないので、Component が ToShaderColor で直す。9e1）
            material->SetCustomParameter(1, Engine::Vector4(Engine::ToShaderColor(m_edgeColor), 0.0f));
        }
    }
}

ENGINE_REGISTER_COMPONENT(DissolveSample, "Game");
