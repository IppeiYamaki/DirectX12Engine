#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

namespace Engine {
    class MotionClip;
#if ENGINE_DEBUG_TOOLS
    struct DebugCode;
    class IDebugGui;
#endif
} // namespace Engine

/// @brief 同じ GameObject の Animator のモーションを、選んだ物へ Engine::Animator::CrossFadeMotion で混ぜて切り替える（Game 側の Component から
///        モーションの混ぜを呼ぶ例）。切り替えの形を慣性化にすると、Engine::Animator::InertializeMotion で切り替える（Backlog 21。2 つを比べる）。
/// @note  Animator は切り替えるたびに FindComponent で探す（無ければ何もしない）。選べるモーションはコンストラクターで渡し、モーションが nullptr の物は
///        「なし」（Animator のモーションを休みの値へ混ぜて外す）。付けたときは Animator のモーションを変えない（最初の番号は、付けてあるモーションに
///        合わせて渡す）。インスペクター（Debug 構成）で、選び直すと混ぜる秒数で切り替え、「混ぜ直す」で、選んでいる物へ始めから混ぜ直す
///        （同じモーションでも、再生している所から始めへ混ぜて戻る）。
class MotionSwitcher final : public Engine::Component {
public:
    /// @brief 選べるモーション 1 つ。
    struct Choice {
        std::string m_name;                                 ///< 欄に出す名前（UTF-8）
        std::shared_ptr<const Engine::MotionClip> m_motion; ///< モーション（nullptr は「なし」。共有する資産。CPP-OWN-002）

        /// @brief 欄の表（名前とモーション。選べるモーションの欄の中身。エンジン化の E2 ②）。
        static void Describe(Engine::TypeBuilder<Choice>& t);
    };

    /// @brief 切り替えの形。
    enum class Transition : std::uint8_t {
        CrossFade,   ///< 混ぜ（Animator::CrossFadeMotion。前のモーションを進めながら混ぜる。既定）
        Inertialize, ///< 慣性化（Animator::InertializeMotion。前のモーションは外し、骨の差と速さを減らす）
    };

    /// @param choices     選べるモーション（1 つ以上）
    /// @param selected    最初に選んでいる番号（choices の数より小さい。Animator に付けてあるモーションを指す番号を渡す）
    /// @param fadeSeconds 混ぜる秒数（0 以上の有限の値）
    MotionSwitcher(std::vector<Choice> choices, std::size_t selected, float fadeSeconds);

    /// @brief 既定の値（選べるモーションなし、混ぜる秒数 0.5）で作る。値はセッターで入れる（エンジン化の E0 ②）。
    MotionSwitcher() = default;

    /// @brief 欄の表（選べるモーションの一覧と選んでいる番号（エンジン化の E2 ②）、混ぜる秒数。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<MotionSwitcher>& t);

    /// @brief 選べるモーションの一覧と、選んでいる番号を替える（切り替えはしない。切り替えるときは SwitchTo）。
    /// @param selected 一覧の数より小さい番号（一覧が空なら 0。範囲の外はアサートし、0 にする）
    void SetChoices(std::vector<Choice> choices, std::size_t selected = 0);
    [[nodiscard]] const std::vector<Choice>& GetChoices() const { return m_choices; }

    /// @brief index の物を選び、Animator のモーションをそれへ、混ぜる秒数で切り替える（今と同じ番号でも、始めから混ぜ直す。混ぜる秒数が 0 なら、
    ///        Animator::SetMotion と同じく付け替えて剛体を置き直す）。
    /// @param index 番号（choices の数より小さい。範囲の外はアサートし、何もしない）
    void SwitchTo(std::size_t index);

    /// @brief 選んでいる番号。
    [[nodiscard]] std::size_t GetSelectedIndex() const { return m_selected; }

    /// @brief 混ぜる秒数を置く（0 以上の有限の値。それ以外はアサートし、変えない）。
    void SetFadeSeconds(float fadeSeconds);
    [[nodiscard]] float GetFadeSeconds() const { return m_fadeSeconds; }

    /// @brief 切り替えの形を置く（次の SwitchTo から効く。今の切り替えは続ける）。
    void SetTransition(Transition transition) { m_transition = transition; }
    [[nodiscard]] Transition GetTransition() const { return m_transition; }

private:
#if ENGINE_DEBUG_TOOLS
    /// @brief 選ぶ欄（選び直したときだけ SwitchTo）と、混ぜ直すチェック（入れたときだけ、選んでいる物へ SwitchTo。チェックは残らない）を出す
    ///        （混ぜる秒数の欄は欄の表 Describe が出す。エンジン化の E1）。
    void OnDebugGui(Engine::IDebugGui& gui) override;
#endif

    std::vector<Choice> m_choices;
    std::size_t m_selected = 0;
    float m_fadeSeconds = 0.5f;
    Transition m_transition = Transition::CrossFade;
};
