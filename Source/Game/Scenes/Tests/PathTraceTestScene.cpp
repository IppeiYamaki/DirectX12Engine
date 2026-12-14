#include "Game/Scenes/Tests/PathTraceTestScene.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/GameActions.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 白い炉の球（直径 kSphereScale）。上の列は Lit の拡散と金属でない物（粗さ 0・0.5・1）、下の列は金属が半分の物（粗さ 1）と金属（粗さ 0・0.5・1）。
    constexpr float kSphereScale = 1.2f;
    constexpr float kSphereSpacing = 1.5f;
    constexpr float kTopRowY = 0.8f;
    constexpr float kBottomRowY = -0.8f;
    constexpr std::array<float, 3> kRoughnesses = { 0.0f, 0.5f, 1.0f };
    constexpr Engine::Vector4 kWhite(1.0f, 1.0f, 1.0f, 1.0f);
    /// @brief 環境光（一様な白。見た目の色 1 は線形でも 1）。
    const Engine::Vector3 kAmbientColor(1.0f, 1.0f, 1.0f);
    /// @brief 太陽は強さ 0（向きは何でもよい）。
    const Engine::Vector3 kSunDirection(0.0f, -1.0f, 0.0f);
    /// @brief 積分球（白い炉のカメラの後ろの遠く。半径 kIntegratingSphereScale / 2）。基本色と発光は線形の 0.5（見た目の色 0.7354 は線形の 0.5）。
    const Engine::Vector3 kIntegratingSpherePosition(0.0f, 0.0f, -60.0f);
    constexpr float kIntegratingSphereScale = 6.0f;
    constexpr Engine::Vector4 kIntegratingSphereColor(0.7353570f, 0.7353570f, 0.7353570f, 1.0f);
    constexpr float kIntegratingSphereEmission = 1.0f; ///< Lit の発光は 基本色 × 強さ なので、線形の 0.5
    /// @brief 背景（カメラのレイが外れたときの色）。球の縁を見分けやすいように黒。
    constexpr Engine::Vector4 kClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    /// @brief 説明の文（Game の窓の左上に重ねる。TestSceneHelp）。
    constexpr const wchar_t* kHelpText = L"パストレースの試験（白い炉と積分球）\n1: 白い炉　2: 積分球（カメラの置き場所。動かした後も戻れる）\n"
                                         L"見方: 「表示」の「パストレース（参照）」の「絵」で、白い炉の球も積分球の中も 1.0 に見える";
    /// @brief カメラの操作の注視点の距離の下限（置き場所の位置と見る点が同じでも、0 を渡さない）。
    constexpr float kMinPivotDistance = 0.05f;

    /// @brief カメラの置き場所 1 つ（位置、見る点、縦の画角）。
    struct Pose {
        Engine::Vector3 m_position;
        Engine::Vector3 m_target;
        float m_fieldOfViewDegrees = 50.0f;
    };
    /// @brief CameraPose の順（白い炉、積分球の中）。
    const std::array<Pose, 2> kPoses = {
        Pose{ Engine::Vector3(0.0f, 0.0f, -7.5f), Engine::Vector3(0.75f, 0.0f, 0.0f), 45.0f },
        Pose{ kIntegratingSpherePosition, kIntegratingSpherePosition + Engine::Vector3(0.3f, 0.2f, 1.0f), 70.0f },
    };

    /// @brief 操作の持ち手を引く（GameMain::RegisterInputActions が登録する。無ければアサートで知らせ、無効の持ち手を返す）。
    Engine::InputActionId FindTestAction(const Engine::InputActions& actions, std::string_view name) {
        const std::optional<Engine::InputActionId> action = actions.FindAction(name);
        ENGINE_ASSERT(action.has_value(), "The test scene action is not registered (GameMain::RegisterInputActions).");
        return action.value_or(Engine::InputActionId{});
    }
} // namespace

PathTraceTestScene::PathTraceTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "TestContext needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> PathTraceTestScene::CreateFreshCopy() const { return std::make_unique<PathTraceTestScene>(m_context); }
#endif

void PathTraceTestScene::ApplyCameraPose(CameraPose pose) {
    Engine::GameObject* camera = Resolve(m_camera);
    if (camera == nullptr) {
        return;
    }
    const Pose& value = kPoses[static_cast<std::size_t>(pose)];
    camera->GetTransform().SetLocalPosition(value.m_position);
    camera->GetTransform().LookAt(value.m_target);
    camera->GetComponent<Engine::CameraComponent>().SetFieldOfView(Engine::Math::ToRadians(value.m_fieldOfViewDegrees));
    // カメラの操作の注視点（回り込みと寄るの中心）は、見ている点にする
    camera->GetComponent<Engine::SceneViewCameraController>().SetPivotDistance(std::max(kMinPivotDistance, (value.m_target - value.m_position).Length()));
}

void PathTraceTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;
    const Engine::InputActions& actions = GetServices().GetInputActions();
    m_furnaceAction = FindTestAction(actions, GameActions::kTestCamera1);
    m_sphereAction = FindTestAction(actions, GameActions::kTestCamera2);

    // カメラ（空・ブルーム・ディザなし。トーンマップと露出は Engine の既定のまま）。マウスとキーで動かせる（README の「カメラの操作」）
    Engine::GameObject& camera = CreateObject("MainCamera");
    m_camera = camera.GetHandle();
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(kClearColor);
    camera.AddComponent<Engine::SceneViewCameraController>();
    // この Scene の説明とキー（Game の窓の左上に重ねる）
    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(kHelpText);

    // 光: 太陽は強さ 0 で影なし、環境光は一様な白
    Engine::GameObject& sunObject = CreateObject("Sun");
    sunObject.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    Engine::LightComponent& sun = sunObject.AddComponent<Engine::LightComponent>();
    sun.SetIntensity(0.0f);
    sun.SetShadowCastingEnabled(false);
    sun.SetAmbientColor(kAmbientColor);
    sun.SetDebugLinesEnabled(false);

    const auto createSphere = [this, &kit](std::string name, std::shared_ptr<Engine::Material> material, const Engine::Vector3& position, float scale) {
        Engine::GameObject& object = CreateObject(std::move(name));
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(Engine::Vector3(scale, scale, scale));
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(kit.m_meshes.m_sphere);
        renderer.SetMaterial(std::move(material));
    };
    const auto makePbr = [&kit](float metallic, float roughness) {
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, kWhite);
        material->SetMetallic(metallic);
        material->SetRoughness(roughness);
        return material;
    };

    // 上の列: Lit の拡散（基本色 1）と、金属でない Pbr（粗さ 0・0.5・1）。下の列: 金属の Pbr（粗さ 0・0.5・1）
    createSphere("LitDiffuse", std::make_shared<Engine::Material>(kit.m_litShader, kWhite), Engine::Vector3(-1.5f * kSphereSpacing + 0.75f, kTopRowY, 0.0f), kSphereScale);
    for (std::size_t index = 0; index < kRoughnesses.size(); ++index) {
        const float x = (static_cast<float>(index) - 0.5f) * kSphereSpacing + 0.75f;
        createSphere(std::format("Dielectric_R{}", index), makePbr(0.0f, kRoughnesses[index]), Engine::Vector3(x, kTopRowY, 0.0f), kSphereScale);
        createSphere(std::format("Metal_R{}", index), makePbr(1.0f, kRoughnesses[index]), Engine::Vector3(x, kBottomRowY, 0.0f), kSphereScale);
    }
    // 下の列の左: 金属が半分の物（粗さ 1。金属と金属でないものの間の多重散乱の確かめ）
    createSphere("HalfMetal", makePbr(0.5f, 1.0f), Engine::Vector3(-1.5f * kSphereSpacing + 0.75f, kBottomRowY, 0.0f), kSphereScale);

    // 積分球（内側から見るので両面）
    auto sphereMaterial = std::make_shared<Engine::Material>(kit.m_litShader, kIntegratingSphereColor);
    sphereMaterial->SetDoubleSided(true);
    sphereMaterial->SetEmissionStrength(kIntegratingSphereEmission);
    createSphere("IntegratingSphere", std::move(sphereMaterial), kIntegratingSpherePosition, kIntegratingSphereScale);

    ApplyCameraPose(CameraPose::Furnace);
}

void PathTraceTestScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // 操作は InputActions の名前で読む（割り当ては GameMain::RegisterInputActions。FW12-INP-001）
    const Engine::InputActions& actions = GetServices().GetInputActions();
    if (actions.IsPressed(m_furnaceAction)) {
        ApplyCameraPose(CameraPose::Furnace);
    }
    else if (actions.IsPressed(m_sphereAction)) {
        ApplyCameraPose(CameraPose::IntegratingSphere);
    }
}
