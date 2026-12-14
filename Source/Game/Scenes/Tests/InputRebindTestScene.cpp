#include "Game/Scenes/Tests/InputRebindTestScene.h"

#include <memory>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/InputRebindTester.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 床の色。
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.52f, 1.0f);
    /// @brief カメラの置き場所と見る点（床を斜め上から見る。字が読みやすいように、絵は静か）。
    const Engine::Vector3 kCameraPosition(0.0f, 3.0f, -6.0f);
    const Engine::Vector3 kCameraTarget(0.0f, 0.0f, 0.0f);
    /// @brief 太陽の向き。
    const Engine::Vector3 kSunDirection(0.4f, -0.8f, 0.45f);
} // namespace

InputRebindTestScene::InputRebindTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "InputRebindTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> InputRebindTestScene::CreateFreshCopy() const { return std::make_unique<InputRebindTestScene>(m_context); }
#endif

void InputRebindTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;

    // カメラは動かさない（矢印キーと WASD は割り当ての画面と試しの操作に使う）
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    camera.AddComponent<Engine::CameraComponent>();

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    Engine::GameObject& floor = CreateObject("Floor");
    floor.GetTransform().SetLocalScale(Engine::Vector3(10.0f, 1.0f, 10.0f));
    Engine::MeshRenderer& renderer = floor.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(kit.m_meshes.m_plane);
    renderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kFloorColor));

    // 説明の文は、InputRebindTester が毎フレーム書き替える（同じ GameObject に付ける）
    Engine::GameObject& panel = CreateObject("TestSceneHelp");
    panel.AddComponent<TestSceneHelp>();
    panel.AddComponent<InputRebindTester>();
}
