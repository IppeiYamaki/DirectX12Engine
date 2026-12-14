#include "Game/Scenes/TitleScene.h"

#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/GameActions.h"
#include "Game/SampleUi.h"
#include "Game/SceneFlow.h"

namespace {
    /// @brief 題の、画面の真ん中からの位置、四角の大きさ、字の大きさ、黒の縁取りの太さ（基準の解像度 1280 × 720 の画素）。
    constexpr Engine::Vector2 kTitlePosition(0.0f, 60.0f);
    constexpr Engine::Vector2 kTitleSize(1000.0f, 80.0f);
    constexpr float kTitleFontSize = 56.0f;
    constexpr float kTitleOutlineWidth = 3.0f;
    /// @brief 案内の、画面の真ん中からの位置、四角の大きさ、字の大きさ。
    constexpr Engine::Vector2 kGuidePosition(0.0f, -60.0f);
    constexpr Engine::Vector2 kGuideSize(1000.0f, 40.0f);
    constexpr float kGuideFontSize = 26.0f;
} // namespace

TitleScene::TitleScene(const SceneFlow& flow) : m_flow(&flow) {}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> TitleScene::CreateFreshCopy() const { return m_flow->CreateTitle(); }
#endif

void TitleScene::OnLoad() {
    // 操作の持ち手（GameMain::RegisterInputActions が登録した名前で引く。名前は GameActions.h。FW12-INP-001）
    m_startDemoAction = GameActions::Find(GetServices().GetInputActions(), GameActions::kStartDemo);

    // カメラ（無いと、描く物が無くても「No active CameraComponent」の Warn が出る）。背景の色だけを描く
    Engine::GameObject& camera = CreateObject("TitleCamera");
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(SampleUi::kFlowBackgroundColor);

    // 題と案内の字（字体は SceneFlow が持つ物。字体が無い PC では nullptr で、字は出ない）
    Engine::GameObject& title = CreateObject("TitleText");
    Engine::UiText& titleText = SampleUi::AddCenteredText(title, m_flow->GetUiFont(), kTitlePosition, kTitleSize, kTitleFontSize);
    titleText.SetOutlineColor(Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f));
    titleText.SetOutlineWidth(kTitleOutlineWidth);
    titleText.SetText(L"DirectX12 Framework");
    // 案内のキーとボタンは、GameMain::RegisterInputActions の StartDemo と Quit の割り当てに合わせて書く（割り当てを変えたら、ここも直す）
    Engine::GameObject& guide = CreateObject("GuideText");
    SampleUi::AddCenteredText(guide, m_flow->GetUiFont(), kGuidePosition, kGuideSize, kGuideFontSize).SetText(L"Enter（パッドの X）: デモを始める　　Esc: 終わる");

    // 真っ黒から明るくする（明るくし始めるのは次のフレームから）
    m_transition.StartFadeIn();
}

void TitleScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // StartDemo（Enter、パッドの X）: 暗くしてから LoadingScene へ（暗くし始めた後は、もう受けない）
    if (!m_transition.IsStarted() && GetServices().GetInputActions().IsPressed(m_startDemoAction)) {
        m_transition.Start(m_flow->CreateLoading());
    }
    m_transition.Update();
}
