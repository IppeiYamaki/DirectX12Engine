#include "Game/Components/UiSpinSample.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"

namespace {
    /// @brief インスペクターの欄の速さと範囲（回る回数、周期の秒、透明度）。
    constexpr float kTurnsDragSpeed = 0.01f;
    constexpr float kPeriodDragSpeed = 0.05f;
    constexpr float kMinPeriodField = 0.1f;
    constexpr float kMaxPeriodField = 60.0f;
    constexpr float kAlphaDragSpeed = 0.01f;
} // namespace

UiSpinSample::UiSpinSample(float turnsPerSecond, float fadePeriodSeconds, float minGroupAlpha) {
    SetTurnsPerSecond(turnsPerSecond);
    SetFadePeriodSeconds(fadePeriodSeconds);
    SetMinGroupAlpha(minGroupAlpha);
}

void UiSpinSample::Describe(Engine::TypeBuilder<UiSpinSample>& t) {
    ENGINE_PROPERTY(t, "turnsPerSecond", GetTurnsPerSecond, SetTurnsPerSecond).Label("1 秒に回る回数", "Turns per second").Speed(kTurnsDragSpeed);
    ENGINE_PROPERTY(t, "fadePeriodSeconds", GetFadePeriodSeconds, SetFadePeriodSeconds)
        .Label("薄くなる周期（秒）", "Fade period (s)")
        .Speed(kPeriodDragSpeed)
        .DragRange(kMinPeriodField, kMaxPeriodField)
        .MinExclusive(0.0);
    ENGINE_PROPERTY(t, "minGroupAlpha", GetMinGroupAlpha, SetMinGroupAlpha).Label("一番薄い透明度", "Min group alpha").Speed(kAlphaDragSpeed).Range(0.0, 1.0);
    // 経った時間は出すだけ（保存しない。UiToggleButton の「押している」と同じ形）
    t.Property("elapsedSeconds", &UiSpinSample::GetElapsedSeconds, [](UiSpinSample&, float) {}).Label("経った時間（秒）", "Elapsed (s)").ReadOnly();
}

void UiSpinSample::SetTurnsPerSecond(float turnsPerSecond) {
    ENGINE_ASSERT(std::isfinite(turnsPerSecond), "UiSpinSample needs a finite speed.");
    if (std::isfinite(turnsPerSecond)) {
        m_turnsPerSecond = turnsPerSecond;
    }
}

void UiSpinSample::SetFadePeriodSeconds(float fadePeriodSeconds) {
    const bool isUsable = std::isfinite(fadePeriodSeconds) && fadePeriodSeconds > 0.0f;
    ENGINE_ASSERT(isUsable, "UiSpinSample needs a finite fade period greater than 0.");
    if (isUsable) {
        m_fadePeriodSeconds = fadePeriodSeconds;
    }
}

void UiSpinSample::SetMinGroupAlpha(float minGroupAlpha) {
    const bool isUsable = std::isfinite(minGroupAlpha) && minGroupAlpha >= 0.0f && minGroupAlpha <= 1.0f;
    ENGINE_ASSERT(isUsable, "UiSpinSample needs a minimum group alpha between 0 and 1.");
    if (isUsable) {
        m_minGroupAlpha = minGroupAlpha;
    }
}

void UiSpinSample::Update(float deltaTime) {
    Engine::UiImage* image = GetGameObject().FindComponent<Engine::UiImage>();
    if (image == nullptr || !std::isfinite(m_turnsPerSecond) || !(m_fadePeriodSeconds > 0.0f) || !std::isfinite(m_fadePeriodSeconds)) {
        return;
    }
    // 経った時間は、薄くなる 1 回りで戻す（回転は角度で、透明度は cos で、どちらも続けて見える）
    m_elapsedSeconds = std::fmod(m_elapsedSeconds + deltaTime, m_fadePeriodSeconds);
    const float tau = 2.0f * std::numbers::pi_v<float>;
    const float angle = image->GetRotation() + tau * m_turnsPerSecond * deltaTime;
    image->SetRotation(std::fmod(angle, tau));
    // 1 → 一番薄い → 1（cos の 1 回り）
    const float minAlpha = std::clamp(m_minGroupAlpha, 0.0f, 1.0f);
    const float wave = 0.5f + 0.5f * std::cos(tau * m_elapsedSeconds / m_fadePeriodSeconds);
    image->SetGroupAlpha(std::clamp(minAlpha + (1.0f - minAlpha) * wave, 0.0f, 1.0f));
}

ENGINE_REGISTER_COMPONENT(UiSpinSample, "Game");
