#include "Game/Scenes/Tests/MaterialEditTestScene.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief Material の資産（Game の Assets からの相対パス）。球と立方体が Rock を一緒に使い、トーラスが Moss を使う。
    constexpr std::wstring_view kRockMaterialPath = L"Materials/MaterialEditTestRock.material.json";
    constexpr std::wstring_view kMossMaterialPath = L"Materials/MaterialEditTestMoss.material.json";
    /// @brief 資産が読めないときに置く Material の色（資産と同じ色。Scene は動くが、資産の確かめはできない）。
    constexpr Engine::Vector4 kRockFallbackColor(0.55f, 0.5f, 0.45f, 1.0f);
    constexpr Engine::Vector4 kMossFallbackColor(0.3f, 0.55f, 0.25f, 1.0f);
    /// @brief 床の色（Scene の中の Material）。
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.52f, 1.0f);
    /// @brief カメラの置き場所と見る点（3 つの物が前から見える）。
    const Engine::Vector3 kCameraPosition(0.0f, 2.2f, -5.5f);
    const Engine::Vector3 kCameraTarget(0.0f, 0.6f, 0.0f);
    /// @brief 太陽の向き。
    const Engine::Vector3 kSunDirection(0.4f, -0.8f, 0.45f);
    /// @brief Game の窓の左上に出す説明（TestSceneHelp）。
    constexpr std::wstring_view kHelpText = L"MaterialEditTestScene（Material の資産の編集の確かめ）\n"
                                            L"球と立方体: MaterialEditTestRock（同じ資産）　トーラス: MaterialEditTestMoss\n"
                                            L"キー: なし（再生の間は、Game の窓でマウスとキーボードのカメラの操作）";
} // namespace

MaterialEditTestScene::MaterialEditTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "MaterialEditTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> MaterialEditTestScene::CreateFreshCopy() const { return std::make_unique<MaterialEditTestScene>(m_context); }
#endif

void MaterialEditTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;
    Engine::AssetManager& assets = GetServices().GetAssetManager();

    // 資産の Material（読めなければ Error を LoadMaterial が出し、同じ色の Scene の中の Material で置く）
    const auto loadOrFallback = [&](std::wstring_view path, const Engine::Vector4& fallbackColor) {
        std::shared_ptr<Engine::Material> material = assets.LoadMaterial(std::filesystem::path(path));
        return material != nullptr ? material : std::make_shared<Engine::Material>(kit.m_pbrShader, fallbackColor);
    };
    std::shared_ptr<Engine::Material> rock = loadOrFallback(kRockMaterialPath, kRockFallbackColor);
    std::shared_ptr<Engine::Material> moss = loadOrFallback(kMossMaterialPath, kMossFallbackColor);

    const auto createMeshObject = [&](std::string name, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
                                      const Engine::Vector3& position, const Engine::Vector3& scale) {
        Engine::GameObject& object = CreateObject(std::move(name));
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(mesh);
        renderer.SetMaterial(std::move(material));
    };

    // カメラ（再生の間は、Game の窓でマウスとキーボードで動かせる）
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    camera.AddComponent<Engine::CameraComponent>();
    camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance((kCameraTarget - kCameraPosition).Length());

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    createMeshObject("Floor", kit.m_meshes.m_plane, std::make_shared<Engine::Material>(kit.m_litShader, kFloorColor), Engine::Vector3(0.0f, 0.0f, 0.0f),
        Engine::Vector3(10.0f, 1.0f, 10.0f));
    createMeshObject("RockSphere", kit.m_meshes.m_sphere, rock, Engine::Vector3(-1.6f, 0.5f, 0.0f), Engine::Vector3(1.0f, 1.0f, 1.0f));
    createMeshObject("RockCube", kit.m_meshes.m_cube, rock, Engine::Vector3(0.0f, 0.5f, 0.0f), Engine::Vector3(1.0f, 1.0f, 1.0f));
    createMeshObject("MossTorus", kit.m_meshes.m_torus, moss, Engine::Vector3(1.6f, 0.2f, 0.0f), Engine::Vector3(1.0f, 1.0f, 1.0f));

    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(std::wstring(kHelpText));
}
