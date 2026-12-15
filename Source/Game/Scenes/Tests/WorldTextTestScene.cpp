#include "Game/Scenes/Tests/WorldTextTestScene.h"

#include <memory>
#include <string>
#include <string_view>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/WorldText.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 床と壁の色（Scene の中の Material）。
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.52f, 1.0f);
    constexpr Engine::Vector4 kWallColor(0.55f, 0.35f, 0.25f, 1.0f);
    /// @brief カメラの置き場所と見る点（壁と字の並びが前から見える）。
    const Engine::Vector3 kCameraPosition(0.0f, 1.6f, -4.0f);
    const Engine::Vector3 kCameraTarget(0.0f, 1.2f, 4.0f);
    /// @brief 太陽の向き。
    const Engine::Vector3 kSunDirection(0.4f, -0.8f, 0.45f);
    /// @brief 字の色と縁取り（案内の字の形: 白い字に黒い縁取り）。
    constexpr Engine::Vector4 kTextColor(1.0f, 1.0f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kOutlineColor(0.0f, 0.0f, 0.0f, 1.0f);
    constexpr float kScreenFontSize = 18.0f; ///< 画面で一定の字の大きさ（基準の解像度の画素）
    constexpr float kScreenOutline = 2.0f;   ///< 画面で一定の字の縁取り（基準の解像度の画素）
    /// @brief Game の窓の左上に出す説明（TestSceneHelp）。
    constexpr std::wstring_view kHelpText = L"WorldTextTestScene（3D 空間の字の確かめ）\n"
                                            L"左: 壁の奥の字（隠れる・隠さない）。真ん中: 画面で一定の字（2 m・6 m・14 m で同じ大きさ）。右: 世界の大きさの看板（近づくと大きい）\n"
                                            L"奥: 地の板つきで、12 m から 18 m で消える字。キー: なし（再生の間は、Game の窓でカメラの操作）";

    /// @brief 字の塊を 1 つ作る（画面で一定、白い字に黒い縁取り、真ん中揃え）。
    Engine::WorldText& CreateLabel(Engine::Scene& scene, const PhotoKit& kit, const char* name, const Engine::Vector3& position, std::wstring text) {
        Engine::GameObject& object = scene.CreateObject(name);
        object.GetTransform().SetLocalPosition(position);
        Engine::WorldText& label = object.AddComponent<Engine::WorldText>();
        label.SetFont(kit.m_uiFont);
        label.SetText(std::move(text));
        label.SetFontSize(kScreenFontSize);
        label.SetColor(kTextColor);
        label.SetOutlineColor(kOutlineColor);
        label.SetOutlineWidth(kScreenOutline);
        return label;
    }
} // namespace

WorldTextTestScene::WorldTextTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "WorldTextTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> WorldTextTestScene::CreateFreshCopy() const { return std::make_unique<WorldTextTestScene>(m_context); }
#endif

void WorldTextTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;

    // カメラ（再生の間は、Game の窓でマウスとキーボードで動かせる）
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    camera.AddComponent<Engine::CameraComponent>();
    camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance((kCameraTarget - kCameraPosition).Length());

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    Engine::GameObject& floor = CreateObject("Floor");
    floor.GetTransform().SetLocalScale(Engine::Vector3(40.0f, 1.0f, 40.0f));
    Engine::MeshRenderer& floorRenderer = floor.AddComponent<Engine::MeshRenderer>();
    floorRenderer.SetMesh(kit.m_meshes.m_plane);
    floorRenderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kFloorColor));

    // 左の壁（字の半分を隠す。字は壁の奥にある）
    Engine::GameObject& wall = CreateObject("Wall");
    wall.GetTransform().SetLocalPosition(Engine::Vector3(-2.2f, 0.75f, 0.0f));
    wall.GetTransform().SetLocalScale(Engine::Vector3(1.2f, 1.5f, 0.2f));
    Engine::MeshRenderer& wallRenderer = wall.AddComponent<Engine::MeshRenderer>();
    wallRenderer.SetMesh(kit.m_meshes.m_cube);
    wallRenderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kWallColor));

    // 壁の奥の 2 つ（上の段は壁の上に出て見える高さ、下の段は壁に隠れる高さ）
    CreateLabel(*this, kit, "LabelOccluded", Engine::Vector3(-2.2f, 1.4f, 1.5f), L"隠れる（壁の奥）");
    CreateLabel(*this, kit, "LabelNotOccluded", Engine::Vector3(-2.2f, 0.9f, 1.5f), L"隠さない（壁の奥）").SetOccluded(false);

    // 画面で一定の字（距離が違っても画面で同じ大きさ）
    CreateLabel(*this, kit, "LabelNear", Engine::Vector3(0.0f, 1.2f, -2.0f), L"2 m");
    CreateLabel(*this, kit, "LabelMiddle", Engine::Vector3(0.3f, 1.2f, 2.0f), L"6 m");
    CreateLabel(*this, kit, "LabelFar", Engine::Vector3(0.6f, 1.2f, 10.0f), L"14 m");

    // 世界の大きさの看板（字の高さ 0.3 m。下の真ん中を点に合わせる）
    Engine::WorldText& sign = CreateLabel(*this, kit, "LabelWorldSize", Engine::Vector3(2.4f, 0.8f, 2.0f), L"看板（世界の大きさ）\n2 行目");
    sign.SetSizeMode(Engine::WorldTextSizeMode::World);
    sign.SetFontSize(0.3f);
    sign.SetOutlineWidth(0.02f);
    sign.SetPivot(Engine::Vector2(0.5f, 1.0f));

    // 地の板つきで、遠さで消える字（12 m から 18 m で A が 1 → 0）
    Engine::WorldText& faded = CreateLabel(*this, kit, "LabelFaded", Engine::Vector3(-0.6f, 1.6f, 10.0f), L"E: 座る（12〜18 m で消える）");
    faded.SetBackgroundColor(Engine::Vector4(0.0f, 0.0f, 0.0f, 0.5f));
    faded.SetFadeStartDistance(12.0f);
    faded.SetFadeEndDistance(18.0f);

    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(std::wstring(kHelpText));
}
