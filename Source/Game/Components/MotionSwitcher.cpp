#include "Game/Components/MotionSwitcher.h"

#include <cmath>
#include <utility>

#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include <filesystem>
#include <format>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/StringConvert.h"
#endif

namespace {
    /// @brief インスペクターの、混ぜる秒数の欄の範囲と速さ。
    constexpr float kMaxFadeSeconds = 2.0f;
    constexpr float kFadeSecondsDragSpeed = 0.01f;
} // namespace

MotionSwitcher::MotionSwitcher(std::vector<Choice> choices, std::size_t selected, float fadeSeconds) {
    ENGINE_ASSERT(!choices.empty(), "MotionSwitcher needs at least one choice.");
    SetChoices(std::move(choices), selected);
    SetFadeSeconds(fadeSeconds);
}

void MotionSwitcher::Choice::Describe(Engine::TypeBuilder<Choice>& t) {
    t.Field("name", &Choice::m_name).Label("名前", "Name");
    t.Field("motion", &Choice::m_motion).Label("モーション", "Motion");
}

void MotionSwitcher::Describe(Engine::TypeBuilder<MotionSwitcher>& t) {
    // 選べるモーションの一覧（資産を含む構造体の配列。エンジン化の E2 ②）と、選んでいる番号（入れるだけで切り替えない。切り替えはインスペクターの選ぶ欄の SwitchTo）。
    // インスペクターでは選ぶ欄（OnDebugGui）で替えるので、どちらも表の欄では直さない（コードとしてコピーは、値の文のコメントになる）。番号は一覧の後に入れる（一覧の数より小さい番号だけ受ける）
    t.Property("choices", &MotionSwitcher::GetChoices,
         [](MotionSwitcher& switcher, std::vector<Choice> choices) { switcher.SetChoices(std::move(choices), 0); })
        .Label("選べるモーション", "Choices")
        .InspectorReadOnly();
    t.Property("selected", [](const MotionSwitcher& switcher) { return static_cast<std::uint32_t>(switcher.m_selected); },
         [](MotionSwitcher& switcher, std::uint32_t selected) {
             if (selected < switcher.m_choices.size()) {
                 switcher.m_selected = selected;
             }
         })
        .Label("選んでいる番号", "Selected")
        .InspectorReadOnly();
    ENGINE_PROPERTY(t, "fadeSeconds", GetFadeSeconds, SetFadeSeconds).Label("混ぜる秒数", "Fade seconds").Speed(kFadeSecondsDragSpeed).DragRange(0.0, kMaxFadeSeconds).Min(0.0);
    // 切り替えの形（混ぜか慣性化。Backlog 21。同じ秒数で比べる）
    ENGINE_PROPERTY(t, "transition", GetTransition, SetTransition)
        .Label("切り替えの形", "Transition")
        .Enum({ Engine::EnumItem(Transition::CrossFade, "CrossFade", "混ぜ", "Cross-fade"), Engine::EnumItem(Transition::Inertialize, "Inertialize", "慣性化", "Inertialization") });
}

void MotionSwitcher::SetChoices(std::vector<Choice> choices, std::size_t selected) {
    m_choices = std::move(choices);
    const bool isInRange = selected < m_choices.size() || (m_choices.empty() && selected == 0);
    ENGINE_ASSERT(isInRange, "The selected index must be smaller than the number of choices.");
    m_selected = isInRange ? selected : 0;
}

void MotionSwitcher::SwitchTo(std::size_t index) {
    const bool isInRange = index < m_choices.size();
    ENGINE_ASSERT(isInRange, "The motion index is out of range.");
    if (!isInRange) {
        return;
    }
    m_selected = index;
    Engine::Animator* animator = GetGameObject().FindComponent<Engine::Animator>();
    if (animator == nullptr) {
        return;
    }
    // 混ぜる秒数が 0 より大きければ、前のモーションを進めながら混ぜて（慣性化なら、前のモーションを外して差を減らして）切り替え、次のモーションを
    // 始めから再生する（揺れものの剛体は置き直さない）。0 なら、SetMotion と同じく付け替えて再生する（剛体を置き直す）
    if (m_transition == Transition::Inertialize) {
        animator->InertializeMotion(m_choices[index].m_motion, m_fadeSeconds);
    }
    else {
        animator->CrossFadeMotion(m_choices[index].m_motion, m_fadeSeconds);
    }
}

void MotionSwitcher::SetFadeSeconds(float fadeSeconds) {
    const bool isValid = fadeSeconds >= 0.0f && std::isfinite(fadeSeconds);
    ENGINE_ASSERT(isValid, "The fade time must be finite and not negative.");
    if (isValid) {
        m_fadeSeconds = fadeSeconds;
    }
}

#if ENGINE_DEBUG_TOOLS
void MotionSwitcher::OnDebugGui(Engine::IDebugGui& gui) {
    const Engine::DebugLanguage language = gui.GetLanguage();
    // 選ぶ欄の項目は、渡された名前（データなので訳さない）。写しを欄に渡し、選び直したときだけ切り替える（FW12-DBG-003）
    std::vector<const char*> items;
    items.reserve(m_choices.size());
    for (const Choice& choice : m_choices) {
        items.push_back(choice.m_name.c_str());
    }
    int selected = static_cast<int>(m_selected);
    if (!items.empty() && gui.EditChoice(Engine::SelectDebugText(language, "モーション###Motion", "Motion"), selected, items)) {
        SwitchTo(static_cast<std::size_t>(selected));
    }
    // 選ぶ欄は同じ物を選び直しても true を返さないので、混ぜ直しはチェックで出す（入れたフレームだけ切り替え、チェックは残さない）
    bool isRestartChecked = false;
    if (!items.empty() && gui.Edit(Engine::SelectDebugText(language, "選んだモーションへ始めから混ぜ直す###Cross-fade again", "Cross-fade again"), isRestartChecked) &&
        isRestartChecked) {
        SwitchTo(m_selected);
    }
}

#endif

ENGINE_REGISTER_COMPONENT(MotionSwitcher, "Game");
