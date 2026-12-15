#include "Game/Scenes/Tests/FixedOutputTestScene.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/FixedOutputTestController.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 物の色（Scene の中の Material）。
    constexpr Engine::Vector4 kFloorColor(0.45f, 0.55f, 0.45f, 1.0f);
    constexpr Engine::Vector4 kBoxColor(0.85f, 0.45f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kSphereColor(0.35f, 0.55f, 0.9f, 1.0f);
    constexpr Engine::Vector4 kPoleColor(0.95f, 0.95f, 0.9f, 1.0f);
    /// @brief 消す色（空の代わり）。
    constexpr Engine::Vector4 kClearColor(0.55f, 0.7f, 0.85f, 1.0f);
    /// @brief カメラの置き場所と見る点。
    const Engine::Vector3 kCameraPosition(0.0f, 2.2f, -6.0f);
    const Engine::Vector3 kCameraTarget(0.0f, 0.8f, 0.0f);
    /// @brief 太陽の向き。
    const Engine::Vector3 kSunDirection(0.5f, -0.8f, 0.35f);
    /// @brief 固定の出力の大きさ（Game02 の区画の場面と同じ）。
    constexpr std::uint32_t kFixedOutputWidth = 640;
    constexpr std::uint32_t kFixedOutputHeight = 360;
    /// @brief HUD の字（基準の解像度 1280x720 の単位）。
    constexpr float kHudFontSize = 28.0f;
    const Engine::Vector2 kHudPosition(-24.0f, -24.0f);
    const Engine::Vector2 kHudSize(520.0f, 120.0f);
    constexpr Engine::Vector4 kHudColor(1.0f, 1.0f, 1.0f, 1.0f);
    /// @brief 窓の解像度で描く板と字（L-2b。基準の解像度の単位。左下）。
    const Engine::Vector2 kPanelPosition(24.0f, 24.0f);
    const Engine::Vector2 kPanelSize(560.0f, 150.0f);
    constexpr Engine::Vector4 kPanelColor(0.08f, 0.1f, 0.16f, 0.85f);
    constexpr float kPanelMargin = 16.0f;
    constexpr float kPanelFontSize = 26.0f;
    /// @brief マウスの位置の印（基準の解像度の単位）。
    const Engine::Vector2 kPointerMarkSize(12.0f, 12.0f);
    constexpr Engine::Vector4 kPointerMarkColor(1.0f, 0.1f, 0.1f, 1.0f);
    /// @brief Game の窓の左上に出す説明（FixedOutputTestController が今の値で書き直す）。
    constexpr std::wstring_view kHelpText = L"FixedOutputTestScene（固定の出力の確かめ）";

    /// @brief Toon の物を 1 つ作る。
    void CreateToonObject(Engine::Scene& scene, const PhotoKit& kit, const char* name, const std::shared_ptr<Engine::Mesh>& mesh, const Engine::Vector3& position,
        const Engine::Vector3& scale, const Engine::Quaternion& rotation, const Engine::Vector4& color) {
        Engine::GameObject& object = scene.CreateObject(name);
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalRotation(rotation);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(mesh);
        renderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_toonShader, color));
    }
} // namespace

FixedOutputTestScene::FixedOutputTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "FixedOutputTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> FixedOutputTestScene::CreateFreshCopy() const { return std::make_unique<FixedOutputTestScene>(m_context); }
#endif

void FixedOutputTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;

    // カメラ（固定の出力 640x360 で始める。キー 1 で入り切り）
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.AddComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kClearColor);
    cameraComponent.SetFixedOutputSize(kFixedOutputWidth, kFixedOutputHeight);

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    CreateToonObject(*this, kit, "Floor", kit.m_meshes.m_plane, Engine::Vector3::Zero(), Engine::Vector3(20.0f, 1.0f, 20.0f), Engine::Quaternion::Identity(), kFloorColor);
    // 真ん中: Toon の箱と球（縁取りの太さと点の形）
    CreateToonObject(*this, kit, "Box", kit.m_meshes.m_cube, Engine::Vector3(-0.6f, 0.5f, 0.0f), Engine::Vector3(1.0f, 1.0f, 1.0f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), 0.6f), kBoxColor);
    CreateToonObject(*this, kit, "Sphere", kit.m_meshes.m_sphere, Engine::Vector3(0.9f, 0.6f, 0.3f), Engine::Vector3(1.2f, 1.2f, 1.2f), Engine::Quaternion::Identity(), kSphereColor);
    // 左: 細い柱（出力で 1〜2 画素）と斜めの棒（点の境の階段）
    for (int i = 0; i < 4; ++i) {
        const float x = -3.2f + 0.35f * static_cast<float>(i);
        const float width = 0.02f + 0.02f * static_cast<float>(i);
        CreateToonObject(*this, kit, "Pole", kit.m_meshes.m_cube, Engine::Vector3(x, 1.0f, 0.5f), Engine::Vector3(width, 2.0f, width), Engine::Quaternion::Identity(), kPoleColor);
    }
    CreateToonObject(*this, kit, "SlantedBar", kit.m_meshes.m_cube, Engine::Vector3(-2.6f, 1.2f, -0.5f), Engine::Vector3(0.06f, 2.4f, 0.06f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), 0.5f), kPoleColor);

    // 右上: HUD の字（固定の出力の絵に点のまま描かれる）
    Engine::GameObject& hud = CreateObject("Hud");
    Engine::UiText& hudText = hud.AddComponent<Engine::UiText>();
    hudText.SetAnchors(Engine::Vector2(1.0f, 1.0f), Engine::Vector2(1.0f, 1.0f));
    hudText.SetPivot(Engine::Vector2(1.0f, 1.0f));
    hudText.SetAnchoredPosition(kHudPosition);
    hudText.SetSizeDelta(kHudSize);
    hudText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Right);
    hudText.SetFont(kit.m_uiFont);
    hudText.SetFontSize(kHudFontSize);
    hudText.SetColor(kHudColor);
    hudText.SetText(L"HUD 640x360\n残り 3");

    // 左下: 窓の解像度で描く板（親）と、その子の字（L-2b。板に印を付けると子の字も継ぐ。キー 2 で入り切り）
    Engine::GameObject& panel = CreateObject("WindowResolutionPanel");
    Engine::UiImage& panelImage = panel.AddComponent<Engine::UiImage>();
    panelImage.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(0.0f, 0.0f));
    panelImage.SetPivot(Engine::Vector2(0.0f, 0.0f));
    panelImage.SetAnchoredPosition(kPanelPosition);
    panelImage.SetSizeDelta(kPanelSize);
    panelImage.SetColor(kPanelColor);
    panelImage.SetDrawnAtWindowResolution(true);
    Engine::GameObject& panelLabel = CreateObject("WindowResolutionText");
    panelLabel.GetTransform().SetParent(&panel.GetTransform(), false);
    Engine::UiText& panelText = panelLabel.AddComponent<Engine::UiText>();
    panelText.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 1.0f));
    panelText.SetSizeDelta(Engine::Vector2(-kPanelMargin * 2.0f, -kPanelMargin * 2.0f));
    panelText.SetFont(kit.m_uiFont);
    panelText.SetFontSize(kPanelFontSize);
    panelText.SetColor(kHudColor);
    panelText.SetText(L"窓の解像度の字（オプションの画面の見本）\n親の板の印を子の字が継ぐ。キー 2 で入り切り");

    // マウスの位置の印（左上のアンカー。FixedOutputTestController が毎フレーム動かす）
    Engine::GameObject& mark = CreateObject("PointerMark");
    Engine::UiImage& markImage = mark.AddComponent<Engine::UiImage>();
    markImage.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(0.0f, 1.0f));
    markImage.SetPivot(Engine::Vector2(0.5f, 0.5f));
    markImage.SetSizeDelta(kPointerMarkSize);
    markImage.SetColor(kPointerMarkColor);
    markImage.SetOrderInLayer(10);

    Engine::GameObject& help = CreateObject("TestSceneHelp");
    help.AddComponent<TestSceneHelp>(std::wstring(kHelpText));
    help.AddComponent<FixedOutputTestController>();
}
