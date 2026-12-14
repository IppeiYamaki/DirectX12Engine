#include "Game/Scenes/Tests/ObjectCreateTestScene.h"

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
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 床の色（Scene の中の Material）。
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.52f, 1.0f);
    /// @brief カメラの置き場所と見る点（床の真ん中が前から見える）。
    const Engine::Vector3 kCameraPosition(0.0f, 2.5f, -6.0f);
    const Engine::Vector3 kCameraTarget(0.0f, 0.0f, 0.0f);
    /// @brief 太陽の向き。
    const Engine::Vector3 kSunDirection(0.4f, -0.8f, 0.45f);
    /// @brief Game の窓の左上に出す説明（TestSceneHelp）。
    constexpr std::wstring_view kHelpText = L"ObjectCreateTestScene（物を作った直後の名前の欄の確かめ）\n"
                                            L"階層の何も無い所・行の右クリック「作る（子）」・GameObject のメニューで作ると、その行がすぐ名前の欄になる\n"
                                            L"Group は子を作る試しの親（畳んでから子を作ると開く）。キー: なし（再生の間は、Game の窓でカメラの操作）";
} // namespace

ObjectCreateTestScene::ObjectCreateTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "ObjectCreateTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> ObjectCreateTestScene::CreateFreshCopy() const { return std::make_unique<ObjectCreateTestScene>(m_context); }
#endif

void ObjectCreateTestScene::OnLoad() {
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
    Engine::MeshRenderer& renderer = floor.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(kit.m_meshes.m_plane);
    renderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kFloorColor));

    // 子を作る試しの親（形を持たない空の物。階層で畳んでから「作る（子）」を試す）
    Engine::GameObject& group = CreateObject("Group");
    CreateObject("GroupChild").GetTransform().SetParent(&group.GetTransform(), false);

    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(std::wstring(kHelpText));
}
