#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

/// @brief UI の入れ子の見本（9e4b）。同じ GameObject の UiImage を、ピボットの周りにゆっくり回し、グループの透明度（UiImage::SetGroupAlpha）を
///        薄くしたり戻したりする。UI の子（Transform の子の UiText など）も、四角が親の回転を受け継ぎ、透明度も掛かるので、一緒に回って薄くなる。
/// @note  回転と透明度は、動き始めてからの時間で決める（止めて動かすと、続きから回る）。UiImage が無ければ何もしない。
class UiSpinSample final : public Engine::Component {
public:
    /// @param turnsPerSecond    1 秒に回る回数（左回りが正。有限）
    /// @param fadePeriodSeconds 薄くなって戻る 1 回りの秒（有限で 0 より大きい）
    /// @param minGroupAlpha     一番薄いときのグループの透明度（0〜1）
    UiSpinSample(float turnsPerSecond, float fadePeriodSeconds, float minGroupAlpha);

    /// @brief 既定の値（回らず、薄くならない。周期 1 秒）で作る。値はセッターで入れる（エンジン化の E0 ②。データの Scene から作るため）。
    UiSpinSample() = default;

    /// @brief 欄の表（1 秒に回る回数、薄くなる周期、一番薄い透明度と、経った時間（出すだけ）。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<UiSpinSample>& t);

    /// @brief 1 秒に回る回数（左回りが正。有限）。
    void SetTurnsPerSecond(float turnsPerSecond);
    [[nodiscard]] float GetTurnsPerSecond() const { return m_turnsPerSecond; }

    /// @brief 薄くなって戻る 1 回りの秒（有限で 0 より大きい）。
    void SetFadePeriodSeconds(float fadePeriodSeconds);
    [[nodiscard]] float GetFadePeriodSeconds() const { return m_fadePeriodSeconds; }

    /// @brief 一番薄いときのグループの透明度（0〜1）。
    void SetMinGroupAlpha(float minGroupAlpha);
    [[nodiscard]] float GetMinGroupAlpha() const { return m_minGroupAlpha; }

    /// @brief 動き始めてからの時間（薄くなる 1 回りごとに 0 に戻る。秒）。
    [[nodiscard]] float GetElapsedSeconds() const { return m_elapsedSeconds; }

private:
    void Update(float deltaTime) override;

    float m_turnsPerSecond = 0.0f;
    float m_fadePeriodSeconds = 1.0f;
    float m_minGroupAlpha = 1.0f;
    float m_elapsedSeconds = 0.0f; ///< 動き始めてからの時間（1 回りごとに戻す。長く回しても精度を落とさない）
};
