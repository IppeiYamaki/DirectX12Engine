#include "Game/Components/BoneSwing.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"

namespace {
    /// @brief インスペクターの欄の範囲と速さ。周期は 0 より大きくないとセッターがアサートで止まるので、範囲の下を 0 にしない。
    constexpr float kMinPeriod = 0.1f;
    constexpr float kMaxPeriod = 20.0f;
    constexpr float kPeriodDragSpeed = 0.01f;
    constexpr float kMaxAmplitudeScale = 5.0f;
    constexpr float kAmplitudeScaleDragSpeed = 0.01f;
} // namespace

void BoneSwing::Swing::Describe(Engine::StructBuilder<Swing>& t) {
    // 骨の名前はデータなので訳さない。メンバを直に書く（構造体はセッターを持たない）
    t.Field("boneName", &Swing::m_boneName).Label("骨の名前", "Bone name");
    t.Field("axis", &Swing::m_axis).Label("軸", "Axis");
    t.Field("amplitude", &Swing::m_amplitude).Label("振れ幅", "Amplitude").Angle();
}

BoneSwing::BoneSwing(std::vector<Swing> swings, float period) : m_swings(std::move(swings)) { SetPeriod(period); }

void BoneSwing::SetPeriod(float period) {
    const bool isValid = period > 0.0f && std::isfinite(period);
    ENGINE_ASSERT(isValid, "The period must be positive and finite.");
    if (isValid) {
        m_period = period;
    }
}

void BoneSwing::SetAmplitudeScale(float amplitudeScale) {
    const bool isValid = amplitudeScale >= 0.0f && std::isfinite(amplitudeScale);
    ENGINE_ASSERT(isValid, "The amplitude scale must be finite and not negative.");
    if (isValid) {
        m_amplitudeScale = amplitudeScale;
    }
}

void BoneSwing::Update(float deltaTime) {
    // 1 往復の中の時間だけを持つ（足し続けると、長く動かしたときに float の桁が足りなくなる）
    m_time = std::fmod(m_time + deltaTime, m_period);
    Engine::Animator* animator = GetGameObject().FindComponent<Engine::Animator>();
    if (animator == nullptr) {
        return;
    }
    const float wave = std::sin(2.0f * Engine::Math::kPi * m_time / m_period);
    for (const Swing& swing : m_swings) {
        if (const std::optional<std::uint32_t> bone = animator->TryGetBoneIndex(swing.m_boneName)) {
            animator->SetBoneRotation(*bone, Engine::Quaternion::FromAxisAngle(swing.m_axis, swing.m_amplitude * m_amplitudeScale * wave));
        }
    }
}

void BoneSwing::Describe(Engine::TypeBuilder<BoneSwing>& t) {
    ENGINE_PROPERTY(t, "amplitudeScale", GetAmplitudeScale, SetAmplitudeScale)
        .Label("振れ幅の倍率", "Amplitude scale")
        .Speed(kAmplitudeScaleDragSpeed)
        .DragRange(0.0, kMaxAmplitudeScale).Min(0.0);
    ENGINE_PROPERTY(t, "period", GetPeriod, SetPeriod).Label("周期（秒）", "Period (s)").Speed(kPeriodDragSpeed).DragRange(kMinPeriod, kMaxPeriod).MinExclusive(0.0);
    // 揺らす骨は、周期と倍率に縛られないので最後に並べる（コードとしてコピーでは、式にできない配列なので値の文になる）
    ENGINE_PROPERTY(t, "swings", GetSwings, SetSwings).Label("揺らす骨", "Swings");
}

ENGINE_REGISTER_COMPONENT(BoneSwing, "Game");
