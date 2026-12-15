#include "Game/Scenes/Tests/ScriptReloadTestScene.h"

#include <memory>
#include <string>
#include <string_view>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 床と立方体の色（Scene の中の Material）。
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.52f, 1.0f);
    constexpr Engine::Vector4 kCubeColor(0.85f, 0.35f, 0.2f, 1.0f);
    /// @brief 立方体の置き場所（床の上に浮かせる）と、回す軸と速さ（毎秒 45 度。値はラジアン）。
    const Engine::Vector3 kCubePosition(0.0f, 1.0f, 0.0f);
    const Engine::Vector3 kSpinAxis(0.0f, 1.0f, 0.0f);
    constexpr float kSpinSpeed = Engine::Math::kPi / 4.0f;
    /// @brief カメラの置き場所と見る点（立方体が真ん中に見える）。
    const Engine::Vector3 kCameraPosition(0.0f, 2.5f, -5.0f);
    const Engine::Vector3 kCameraTarget(0.0f, 0.8f, 0.0f);
    /// @brief 太陽の向き。
    const Engine::Vector3 kSunDirection(0.4f, -0.8f, 0.45f);
    /// @brief Game の窓の左上に出す説明（TestSceneHelp）。
    constexpr std::wstring_view kHelpText = L"ScriptReloadTestScene（スクリプトの読み直しと保存の自動の反映の確かめ）\n"
                                            L"Cube を選び、Source/Game/Components/Spinner.cpp を直して保存すると、ビルドされてインスペクターの Spinner に入る\n"
                                            L"キー: なし（Ctrl+R はスクリプトを読み直す。再生の間は、Game の窓でカメラの操作）";
} // namespace

ScriptReloadTestScene::ScriptReloadTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "ScriptReloadTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> ScriptReloadTestScene::CreateFreshCopy() const { return std::make_unique<ScriptReloadTestScene>(m_context); }
#endif

void ScriptReloadTestScene::OnLoad() {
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
    floor.GetTransform().SetLocalScale(Engine::Vector3(10.0f, 1.0f, 10.0f));
    Engine::MeshRenderer& floorRenderer = floor.AddComponent<Engine::MeshRenderer>();
    floorRenderer.SetMesh(kit.m_meshes.m_plane);
    floorRenderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kFloorColor));

    // 確かめの物: Spinner の付いた立方体（Spinner.cpp を直すと、この物の欄が変わる）
    Engine::GameObject& cube = CreateObject("Cube");
    cube.GetTransform().SetLocalPosition(kCubePosition);
    Engine::MeshRenderer& cubeRenderer = cube.AddComponent<Engine::MeshRenderer>();
    cubeRenderer.SetMesh(kit.m_meshes.m_cube);
    cubeRenderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kCubeColor));
    cube.AddComponent<Spinner>(kSpinAxis, kSpinSpeed);

    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(std::wstring(kHelpText));
}
