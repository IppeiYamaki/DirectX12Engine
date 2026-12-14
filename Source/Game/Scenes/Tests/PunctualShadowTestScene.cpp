#include "Game/Scenes/Tests/PunctualShadowTestScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/GameActions.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 床の半分の幅と、奥の壁の位置・高さ・厚さ（m）。
    constexpr float kFloorHalf = 6.0f;
    constexpr float kWallZ = 5.0f;
    constexpr float kWallHeight = 4.0f;
    constexpr float kWallThickness = 0.2f;
    /// @brief 影を落とす物（床に接する）の位置と大きさ（m）。
    constexpr Engine::Vector3 kBoxPosition(-1.2f, 0.4f, 0.0f);
    constexpr float kBoxSize = 0.8f;
    constexpr Engine::Vector3 kSpherePosition(0.4f, 0.4f, 0.6f);
    constexpr float kSphereDiameter = 0.8f;
    constexpr Engine::Vector3 kColumnPosition(1.6f, 1.0f, -0.4f);
    constexpr float kColumnDiameter = 0.3f;
    constexpr float kColumnHeight = 2.0f;
    /// @brief 草木の小さな株（VegetationComponent の影を落とす型。問 22 の 2 の A）を並べる帯（m）と数、1 株の大きさ（1 辺 1 の立方体の倍率）。
    constexpr float kPlantStripMinX = -3.0f;
    constexpr float kPlantStripMaxX = 3.0f;
    constexpr float kPlantStripMinZ = 1.6f;
    constexpr float kPlantStripMaxZ = 2.2f;
    constexpr std::uint32_t kPlantColumns = 20;
    constexpr std::uint32_t kPlantRows = 3;
    constexpr float kPlantScale = 0.15f;
    /// @brief スポット A の向ける先（1 のキーで替える）と、向ける先からの離れ（戻した時と近づけた時）。
    constexpr std::array<Engine::Vector3, 3> kSpotATargets = { kBoxPosition, kColumnPosition, kSpherePosition };
    constexpr Engine::Vector3 kSpotAOffset(-2.5f, 2.8f, -2.5f);
    constexpr float kSpotANearScale = 0.5f;
    /// @brief 光の色・強さ・届く範囲・角度（度）。
    constexpr Engine::Vector3 kSpotAColor(1.0f, 0.85f, 0.65f);
    constexpr Engine::Vector3 kSpotBColor(0.65f, 0.8f, 1.0f);
    constexpr Engine::Vector3 kPointCColor(1.0f, 0.55f, 0.35f);
    constexpr float kSpotIntensity = 3.0f;
    constexpr float kSpotRange = 10.0f;
    constexpr float kSpotAngleDegrees = 32.0f;
    constexpr float kSpotInnerAngleDegrees = 20.0f;
    constexpr Engine::Vector3 kSpotBPosition(3.0f, 3.0f, -2.5f);
    constexpr Engine::Vector3 kPointCPosition(2.8f, 1.2f, 1.2f);
    constexpr float kPointIntensity = 2.0f;
    constexpr float kPointRange = 6.0f;
    /// @brief 影を落とすスポットの輪（数・半径・高さ（m）・強さ・範囲・角度（度））。A と合わせて 17 個で、枠（kMaxPunctualShadowTiles = 16）が 1 つ足りなくなる。
    constexpr std::uint32_t kRingCount = 16;
    constexpr float kRingRadius = 4.5f;
    constexpr float kRingHeight = 2.6f;
    constexpr float kRingAimRadius = 3.2f;
    constexpr float kRingIntensity = 1.2f;
    constexpr float kRingRange = 5.0f;
    constexpr float kRingAngleDegrees = 25.0f;
    /// @brief 光の模様（9e5b の b④。影なしのスポット B と、影ありのスポットの輪に付ける。A には付けない）。
    constexpr std::string_view kCookiePath = "Textures/CookieFlashlight.png";
    /// @brief 夜の明かり（ごく弱い月と環境光。点の光の影だけが目立つ）。
    constexpr float kMoonIntensity = 0.03f;
    constexpr Engine::Vector3 kAmbientColor(0.010f, 0.010f, 0.014f);

    /// @brief position から target を向くスポットを作る。
    Engine::LightComponent& AddSpot(Engine::GameObject& object, const Engine::Vector3& position, const Engine::Vector3& target, const Engine::Vector3& color,
        float intensity, float range, float angleDegrees, float innerAngleDegrees) {
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(target - position, Engine::Vector3::Up()));
        Engine::LightComponent& light = object.AddComponent<Engine::LightComponent>();
        light.SetType(Engine::LightType::Spot);
        light.SetColor(color);
        light.SetIntensity(intensity);
        light.SetRange(range);
        light.SetSpotAngle(Engine::Math::ToRadians(angleDegrees));
        light.SetSpotInnerAngle(Engine::Math::ToRadians(innerAngleDegrees));
        return light;
    }
    /// @brief カメラ（撮影用の Scene と同じ空・ブルーム・ディザ。9e5b の絵を、撮影用の Scene の土台から移す前と同じにする）。
    constexpr Engine::Vector4 kClearColor(0.62f, 0.66f, 0.72f, 1.0f);
    constexpr Engine::Vector3 kSkyGroundColor(0.55f, 0.58f, 0.63f);
    constexpr float kBloomThreshold = 1.0f;
    constexpr float kBloomIntensity = 0.3f;
    /// @brief カメラの操作の注視点の距離の下限。
    constexpr float kMinPivotDistance = 0.05f;
    /// @brief カメラの置き場所 1 つ（位置、見る点、縦の画角）。
    struct Pose {
        Engine::Vector3 m_position;
        Engine::Vector3 m_target;
        float m_fieldOfViewDegrees = 60.0f;
    };
    /// @brief カメラの置き場所（0 正面、1 真上、2 床の近く）。
    const std::array<Pose, 3> kPoses = {
        Pose{ Engine::Vector3(0.0f, 2.2f, -7.0f), Engine::Vector3(0.0f, 0.6f, 0.5f), 60.0f },
        Pose{ Engine::Vector3(0.0f, 9.0f, -1.0f), Engine::Vector3(0.0f, 0.0f, 0.5f), 60.0f },
        Pose{ Engine::Vector3(-4.0f, 0.35f, -3.0f), Engine::Vector3(1.0f, 0.3f, 1.0f), 55.0f },
    };
    constexpr std::array<std::string_view, 4> kVariantActionNames = { GameActions::kTestVariant1, GameActions::kTestVariant2, GameActions::kTestVariant3,
        GameActions::kTestVariant4 };
    constexpr std::array<std::string_view, 3> kSpotATargetLogNames = { "box", "column", "sphere" };

    /// @brief 操作の持ち手を引く（GameMain::RegisterInputActions が登録する。無ければアサートで知らせ、無効の持ち手を返す）。
    Engine::InputActionId FindTestAction(const Engine::InputActions& actions, std::string_view name) {
        const std::optional<Engine::InputActionId> action = actions.FindAction(name);
        ENGINE_ASSERT(action.has_value(), "The test scene action is not registered (GameMain::RegisterInputActions).");
        return action.value_or(Engine::InputActionId{});
    }

    /// @brief Pbr の材質（金属・粗さ）。
    std::shared_ptr<Engine::Material> MakePbr(const PhotoKit& kit, const Engine::Vector4& color, float metallic, float roughness) {
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, color);
        material->SetMetallic(metallic);
        material->SetRoughness(roughness);
        return material;
    }

    /// @brief 形と材質を持つ物の置き方（位置と大きさ）。
    void SetUpMeshObject(Engine::GameObject& object, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
        const Engine::Vector3& position, const Engine::Vector3& scale) {
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(mesh);
        renderer.SetMaterial(std::move(material));
    }
} // namespace

PunctualShadowTestScene::PunctualShadowTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "TestContext needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> PunctualShadowTestScene::CreateFreshCopy() const { return std::make_unique<PunctualShadowTestScene>(m_context); }
#endif

void PunctualShadowTestScene::ApplyCameraPose(std::size_t index) {
    Engine::GameObject* camera = Resolve(m_camera);
    if (camera == nullptr) {
        return;
    }
    m_cameraPoseIndex = index < kPoses.size() ? index : 0;
    const Pose& pose = kPoses[m_cameraPoseIndex];
    camera->GetTransform().SetLocalPosition(pose.m_position);
    camera->GetTransform().LookAt(pose.m_target);
    camera->GetComponent<Engine::CameraComponent>().SetFieldOfView(Engine::Math::ToRadians(pose.m_fieldOfViewDegrees));
    // カメラの操作の注視点（回り込みと寄るの中心）は、見ている点にする
    camera->GetComponent<Engine::SceneViewCameraController>().SetPivotDistance(std::max(kMinPivotDistance, (pose.m_target - pose.m_position).Length()));
}

void PunctualShadowTestScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // 操作は InputActions の名前で読む（割り当ては GameMain::RegisterInputActions。FW12-INP-001）
    const Engine::InputActions& actions = GetServices().GetInputActions();
    for (std::size_t index = 0; index < m_variantActions.size(); ++index) {
        if (actions.IsPressed(m_variantActions[index])) {
            ApplyVariantKey(index);
        }
    }
    if (actions.IsPressed(m_nextCameraAction)) {
        ApplyCameraPose((m_cameraPoseIndex + 1) % kPoses.size());
    }
}

void PunctualShadowTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;
    const PhotoMeshes& meshes = kit.m_meshes;
    const Engine::InputActions& actions = GetServices().GetInputActions();
    for (std::size_t index = 0; index < m_variantActions.size(); ++index) {
        m_variantActions[index] = FindTestAction(actions, kVariantActionNames[index]);
    }
    m_nextCameraAction = FindTestAction(actions, GameActions::kTestNextCamera);
    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(L"点の光とスポットの影（テスト）\n1: スポット A の向き（箱 → 柱 → 球）、2: 影の印 on ⇄ off、3: 影ありのスポット 16 個の輪、4: スポット A を近づける ⇄ 戻す\nC: カメラの置き場所（正面 → 真上 → 床の近く）");

    // カメラ（空・ブルーム・ディザ。トーンマップと露出は Engine の既定のまま）。マウスとキーで動かせる（README の「カメラの操作」）
    Engine::GameObject& camera = CreateObject("MainCamera");
    m_camera = camera.GetHandle();
    Engine::CameraComponent& cameraComponent = camera.AddComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kClearColor);
    cameraComponent.SetBloomEnabled(true);
    cameraComponent.SetBloomThreshold(kBloomThreshold);
    cameraComponent.SetBloomIntensity(kBloomIntensity);
    cameraComponent.SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(kSkyGroundColor);
    camera.AddComponent<Engine::SceneViewCameraController>();

    // 夜の明かり（ごく弱い月と環境光）
    Engine::GameObject& moonObject = CreateObject("Sun");
    moonObject.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(Engine::Vector3(0.3f, -1.0f, 0.4f), Engine::Vector3::Up()));
    Engine::LightComponent& moon = moonObject.AddComponent<Engine::LightComponent>();
    moon.SetIntensity(kMoonIntensity);
    moon.SetAmbientColor(kAmbientColor);

    // 床と奥の壁（灰。影の形・にじみ・ずれを見る）
    const auto grayMaterial = MakePbr(kit, Engine::Vector4(0.5f, 0.5f, 0.5f, 1.0f), 0.0f, 0.8f);
    SetUpMeshObject(CreateObject("Floor"), meshes.m_plane, grayMaterial, Engine::Vector3::Zero(), Engine::Vector3(kFloorHalf * 2.0f, 1.0f, kFloorHalf * 2.0f));
    SetUpMeshObject(CreateObject("BackWall"), meshes.m_cube, grayMaterial, Engine::Vector3(0.0f, kWallHeight * 0.5f, kWallZ + kWallThickness * 0.5f),
        Engine::Vector3(kFloorHalf * 2.0f, kWallHeight, kWallThickness));

    // 影を落とす物（床に接する。接する所の隙間と縁のにじみを見る）
    SetUpMeshObject(CreateObject("Box"), meshes.m_cube, MakePbr(kit, Engine::Vector4(0.8f, 0.45f, 0.2f, 1.0f), 0.0f, 0.6f), kBoxPosition, Engine::Vector3(kBoxSize, kBoxSize, kBoxSize));
    SetUpMeshObject(CreateObject("Sphere"), meshes.m_sphere, MakePbr(kit, Engine::Vector4(0.3f, 0.6f, 0.85f, 1.0f), 0.0f, 0.4f), kSpherePosition,
        Engine::Vector3(kSphereDiameter, kSphereDiameter, kSphereDiameter));
    SetUpMeshObject(CreateObject("Column"), meshes.m_cylinder, MakePbr(kit, Engine::Vector4(0.75f, 0.75f, 0.7f, 1.0f), 0.0f, 0.6f), kColumnPosition,
        Engine::Vector3(kColumnDiameter, kColumnHeight, kColumnDiameter));

    // 草木の小さな株（影を落とす型。決まった並びに、少しずつずらして置く）
    Engine::GameObject& plantsObject = CreateObject("Plants");
    Engine::VegetationComponent& plants = plantsObject.AddComponent<Engine::VegetationComponent>();
    Engine::VegetationMeshTypeDesc plantDesc;
    plantDesc.m_variants.emplace_back().m_lodMeshes[0] = meshes.m_cube;
    plantDesc.m_material = MakePbr(kit, Engine::Vector4(0.35f, 0.6f, 0.25f, 1.0f), 0.0f, 0.85f);
    plantDesc.m_shouldCastShadows = true;
    if (const std::optional<std::uint32_t> type = plants.AddMeshType(plantDesc)) {
        std::vector<Engine::VegetationInstance> instances;
        instances.reserve(kPlantColumns * kPlantRows);
        for (std::uint32_t row = 0; row < kPlantRows; ++row) {
            for (std::uint32_t column = 0; column < kPlantColumns; ++column) {
                const float u = (static_cast<float>(column) + 0.5f + 0.25f * static_cast<float>(row % 2)) / static_cast<float>(kPlantColumns);
                const float v = (static_cast<float>(row) + 0.5f) / static_cast<float>(kPlantRows);
                Engine::VegetationInstance& instance = instances.emplace_back();
                instance.m_position = Engine::Vector3(kPlantStripMinX + (kPlantStripMaxX - kPlantStripMinX) * u, 0.0f, kPlantStripMinZ + (kPlantStripMaxZ - kPlantStripMinZ) * v);
                instance.m_yaw = 0.37f * static_cast<float>(row * kPlantColumns + column);
                instance.m_scale = kPlantScale;
            }
        }
        plants.SetInstances(*type, instances);
    }

    // 光: 影を落とすスポット A、影なしのスポット B、影を落とす点光源 C
    Engine::GameObject& spotA = CreateObject("SpotA");
    AddSpot(spotA, kSpotATargets[0] + kSpotAOffset, kSpotATargets[0], kSpotAColor, kSpotIntensity, kSpotRange, kSpotAngleDegrees, kSpotInnerAngleDegrees);
    m_spotA = spotA.GetHandle();
    Engine::GameObject& spotB = CreateObject("SpotB");
    const std::shared_ptr<Engine::Texture> cookie = GetServices().GetAssetManager().LoadTexture(kCookiePath);
    Engine::LightComponent& lightB = AddSpot(spotB, kSpotBPosition, kSpherePosition, kSpotBColor, kSpotIntensity, kSpotRange, kSpotAngleDegrees, kSpotInnerAngleDegrees);
    lightB.SetPunctualShadowEnabled(false);
    lightB.SetCookie(cookie); // 模様だけ（影の枠は使わず、行列の記録だけをもらう）
    m_spotB = spotB.GetHandle();
    Engine::GameObject& pointC = CreateObject("PointC");
    pointC.GetTransform().SetLocalPosition(kPointCPosition);
    Engine::LightComponent& point = pointC.AddComponent<Engine::LightComponent>();
    point.SetType(Engine::LightType::Point);
    point.SetColor(kPointCColor);
    point.SetIntensity(kPointIntensity);
    point.SetRange(kPointRange);
    m_pointC = pointC.GetHandle();

    // 影を落とすスポットの輪（床に向けて輪に並べる。既定は消す）
    Engine::GameObject& ring = CreateObject("ShadowSpotRing");
    for (std::uint32_t i = 0; i < kRingCount; ++i) {
        const float angle = 2.0f * Engine::Math::kPi * static_cast<float>(i) / static_cast<float>(kRingCount);
        const Engine::Vector3 position(std::cos(angle) * kRingRadius, kRingHeight, std::sin(angle) * kRingRadius);
        const Engine::Vector3 target(std::cos(angle) * kRingAimRadius, 0.0f, std::sin(angle) * kRingAimRadius);
        Engine::GameObject& spot = CreateObject(std::format("RingSpot{}", i));
        spot.GetTransform().SetParent(&ring.GetTransform(), false);
        AddSpot(spot, position, target, Engine::Vector3(1.0f, 1.0f, 1.0f), kRingIntensity, kRingRange, kRingAngleDegrees, kRingAngleDegrees * 0.6f).SetCookie(cookie);
    }
    m_spotRing = ring.GetHandle();

    ApplyCameraPose(0);
    ApplyState();
}

void PunctualShadowTestScene::ApplyVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_spotATargetIndex = (m_spotATargetIndex + 1) % kSpotATargets.size();
        break;
    case 1:
        m_isShadowEnabled = !m_isShadowEnabled;
        break;
    case 2:
        m_isRingActive = !m_isRingActive;
        break;
    case 3:
        m_isSpotANear = !m_isSpotANear;
        break;
    default:
        return;
    }
    ApplyState();
}

void PunctualShadowTestScene::ApplyState() {
    if (Engine::GameObject* spotA = Resolve(m_spotA)) {
        const Engine::Vector3& target = kSpotATargets[m_spotATargetIndex];
        const Engine::Vector3 position = target + kSpotAOffset * (m_isSpotANear ? kSpotANearScale : 1.0f);
        spotA->GetTransform().SetLocalPosition(position);
        spotA->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(target - position, Engine::Vector3::Up()));
        spotA->GetComponent<Engine::LightComponent>().SetPunctualShadowEnabled(m_isShadowEnabled);
    }
    if (Engine::GameObject* pointC = Resolve(m_pointC)) {
        pointC->GetComponent<Engine::LightComponent>().SetPunctualShadowEnabled(m_isShadowEnabled);
    }
    if (Engine::GameObject* ring = Resolve(m_spotRing)) {
        ring->SetActive(m_isRingActive);
        for (Engine::Transform* child : ring->GetTransform().GetChildren()) {
            child->GetGameObject().GetComponent<Engine::LightComponent>().SetPunctualShadowEnabled(m_isShadowEnabled);
        }
    }
    ENGINE_LOG_INFO(std::format("PunctualShadowTestScene: spot A aims at the {}, shadows {}, ring {}, spot A {}.", kSpotATargetLogNames[m_spotATargetIndex],
        m_isShadowEnabled ? "on" : "off", m_isRingActive ? "shown (17 shadowed spots)" : "hidden", m_isSpotANear ? "near" : "far"));
}
