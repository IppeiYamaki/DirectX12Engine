#include "Game/Scenes/Tests/ArmBodyTestScene.h"

#include <string>
#include <string_view>

#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/WorldText.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief カメラの位置と見る点（m。正面の少し上から、3 体が入る所）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.3f, -3.6f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.0f, 0.0f);
    /// @brief 背景の色。
    constexpr Engine::Vector4 kClearColor(0.18f, 0.2f, 0.24f, 1.0f);
    /// @brief 素材が無いときの 1 行（画面で一定の大きさ。基準の解像度の画素）。
    constexpr float kNoticeFontSize = 20.0f;
    /// @brief Game の窓の左上に出す説明（TestSceneHelp）。
    constexpr std::wstring_view kHelpText = L"ArmBodyTestScene（腕を体から出す押し出しの確かめ）\n"
                                            L"人形は手の確かめの写しだけにある（左から VRoid: しない、VRoid: 自動、X Bot: 自動。どれも Jogging）\n"
                                            L"見る所: インスペクターの Animator の「腕と体」（効く時、余白、体の当たりを線で出す、補正の角度）。キー: なし";
} // namespace

ArmBodyTestScene::ArmBodyTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "ArmBodyTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> ArmBodyTestScene::CreateFreshCopy() const { return std::make_unique<ArmBodyTestScene>(m_context); }
#endif

void ArmBodyTestScene::OnLoad() {
    Engine::GameObject& camera = CreateObject("ArmBodyCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(kClearColor);

    Engine::GameObject& sun = CreateObject("ArmBodySun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(Engine::Vector3(0.4f, -1.0f, 0.6f), Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    if (PlaceDolls() == 0) {
        Engine::GameObject& notice = CreateObject("ArmBodyNoAssets");
        notice.GetTransform().SetLocalPosition(kCameraTarget);
        Engine::WorldText& text = notice.AddComponent<Engine::WorldText>();
        text.SetFont(m_context.m_kit->m_uiFont);
        text.SetText(L"手元の素材が無い（VRoid と Jogging は、手の確かめの写しだけが足す）");
        text.SetFontSize(kNoticeFontSize);
    }

    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(std::wstring(kHelpText));
}

int ArmBodyTestScene::PlaceDolls() {
    // 手元の素材（Assets/Private）は、コミットするコードからは読まない（FW12-AST-001）。手の確かめの写しが、差分でここに人形を足す
    return 0;
}
