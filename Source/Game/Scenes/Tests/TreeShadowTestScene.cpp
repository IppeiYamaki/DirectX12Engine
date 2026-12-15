#include "Game/Scenes/Tests/TreeShadowTestScene.h"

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
#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Render/ShadowTechnique.h"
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
#include "Game/Scenes/Tests/TreeShadowTestTrees.h"

namespace {
    /// @brief 地面の半分の幅、斜面（傾けた板）の位置・大きさ・傾き（度）、岩の位置と大きさ（m）。
    constexpr float kGroundHalf = 60.0f;
    constexpr Engine::Vector3 kSlopePosition(9.0f, 0.6f, 9.0f);
    constexpr Engine::Vector3 kSlopeScale(10.0f, 0.4f, 12.0f);
    constexpr float kSlopeDegrees = 14.0f;
    constexpr Engine::Vector3 kRockPosition(-3.0f, 0.5f, 3.0f);
    constexpr Engine::Vector3 kRockScale(2.4f, 1.4f, 1.8f);
    /// @brief 木を並べる 2 列（印ありは左、印なしは右。x はこの値に足す）の、木の置き場所（x, z）と大きさの倍率。
    constexpr std::array<Engine::Vector3, 5> kTreeSlots = { Engine::Vector3(-6.0f, 0.0f, 8.0f), Engine::Vector3(-1.5f, 0.0f, 12.0f), Engine::Vector3(-8.0f, 0.0f, 16.0f),
        Engine::Vector3(-3.5f, 0.0f, 20.0f), Engine::Vector3(-10.0f, 0.0f, 24.0f) };
    constexpr std::array<float, 5> kTreeScales = { 1.0f, 0.85f, 1.15f, 0.95f, 1.05f };
    constexpr float kNonCastingOffsetX = 22.0f;
    /// @brief 低木（立方体の株）の帯（印ありの列の手前）と数・大きさ。
    constexpr float kShrubStripMinX = -9.0f;
    constexpr float kShrubStripMaxX = -1.0f;
    constexpr float kShrubZ = 4.0f;
    constexpr std::uint32_t kShrubCount = 9;
    constexpr float kShrubScale = 0.6f;
    /// @brief 木の型の LOD の距離と描く距離（m）。影の絵に描く形は 1 段粗くする（T0d の t5 と同じ）。
    constexpr std::array<float, 2> kTreeLodDistances = { 25.0f, 60.0f };
    constexpr float kTreeMaxDistance = 400.0f;
    constexpr std::uint32_t kTreeShadowLodShift = 1;
    constexpr std::string_view kLeafTexturePath = "Textures/PhotoLeaf.png";
    /// @brief 太陽（10:00 と 17:30 の高さ・方角（度））と強さ、影の距離（m）、草木の影の距離の切り替え（0 は影の距離と同じ）。
    constexpr float kMorningElevation = 42.0f;
    constexpr float kMorningAzimuth = -140.0f;
    constexpr float kEveningElevation = 9.0f;
    constexpr float kEveningAzimuth = 110.0f;
    constexpr float kSunIntensity = 2.2f;
    constexpr float kShadowDistance = 80.0f;
    constexpr std::array<float, 3> kVegetationShadowDistances = { 0.0f, 8.0f, 20.0f };
    /// @brief カメラ（空・ブルーム・ディザ）。
    constexpr Engine::Vector4 kClearColor(0.62f, 0.66f, 0.72f, 1.0f);
    constexpr float kBloomThreshold = 1.0f;
    constexpr float kBloomIntensity = 0.2f;
    constexpr float kMinPivotDistance = 0.05f;
    /// @brief カメラの置き場所 1 つ（位置、見る点、縦の画角）。
    struct Pose {
        Engine::Vector3 m_position;
        Engine::Vector3 m_target;
        float m_fieldOfViewDegrees = 60.0f;
    };
    /// @brief カメラの置き場所（0 全体、1 木の下（木漏れ日の地面）、2 遠く（草木の影の距離の端））。
    const std::array<Pose, 3> kPoses = {
        Pose{ Engine::Vector3(2.0f, 9.0f, -14.0f), Engine::Vector3(-2.0f, 0.0f, 10.0f), 60.0f },
        Pose{ Engine::Vector3(-4.0f, 1.7f, 2.0f), Engine::Vector3(-5.0f, 0.0f, 10.0f), 70.0f },
        Pose{ Engine::Vector3(-4.0f, 4.0f, -30.0f), Engine::Vector3(-4.0f, 0.0f, 12.0f), 50.0f },
    };
    constexpr std::array<std::string_view, 4> kVariantActionNames = { GameActions::kTestVariant1, GameActions::kTestVariant2, GameActions::kTestVariant3,
        GameActions::kTestVariant4 };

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

    /// @brief 形と材質を持つ物の置き方（位置と大きさと向き）。
    void SetUpMeshObject(Engine::GameObject& object, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
        const Engine::Vector3& position, const Engine::Vector3& scale, const Engine::Quaternion& rotation = Engine::Quaternion::Identity()) {
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalRotation(rotation);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(mesh);
        renderer.SetMaterial(std::move(material));
    }

    /// @brief 高さ（度）と方角（度）から、光の進む向き。
    Engine::Vector3 ComputeSunlightDirection(float elevationDegrees, float azimuthDegrees) {
        const float elevation = Engine::Math::ToRadians(elevationDegrees);
        const float azimuth = Engine::Math::ToRadians(azimuthDegrees);
        return -Engine::Vector3(std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth));
    }
} // namespace

TreeShadowTestScene::TreeShadowTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "TestContext needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> TreeShadowTestScene::CreateFreshCopy() const { return std::make_unique<TreeShadowTestScene>(m_context); }
#endif

void TreeShadowTestScene::ApplyCameraPose(std::size_t index) {
    Engine::GameObject* camera = Resolve(m_camera);
    if (camera == nullptr) {
        return;
    }
    m_cameraPoseIndex = index < kPoses.size() ? index : 0;
    const Pose& pose = kPoses[m_cameraPoseIndex];
    camera->GetTransform().SetLocalPosition(pose.m_position);
    camera->GetTransform().LookAt(pose.m_target);
    camera->GetComponent<Engine::CameraComponent>().SetFieldOfView(Engine::Math::ToRadians(pose.m_fieldOfViewDegrees));
    camera->GetComponent<Engine::SceneViewCameraController>().SetPivotDistance(std::max(kMinPivotDistance, (pose.m_target - pose.m_position).Length()));
}

void TreeShadowTestScene::OnUpdate([[maybe_unused]] float deltaTime) {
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

void TreeShadowTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;
    const PhotoMeshes& meshes = kit.m_meshes;
    const Engine::InputActions& actions = GetServices().GetInputActions();
    for (std::size_t index = 0; index < m_variantActions.size(); ++index) {
        m_variantActions[index] = FindTestAction(actions, kVariantActionNames[index]);
    }
    m_nextCameraAction = FindTestAction(actions, GameActions::kTestNextCamera);
    CreateObject("TestSceneHelp")
        .AddComponent<TestSceneHelp>(L"木の影（テスト。左の木と低木は影を落とす印あり、右は印なし）\n1: レイの影 ⇄ 影の絵、2: 太陽 10:00 ⇄ 17:30、3: 草木の影の距離（影の距離と同じ → 8 m → 20 m）、"
                                     L"4: 印の木と低木（出す ⇄ 消す）\nC: カメラの置き場所（全体 → 木の下 → 遠く）");

    Engine::GameObject& camera = CreateObject("MainCamera");
    m_camera = camera.GetHandle();
    Engine::CameraComponent& cameraComponent = camera.AddComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kClearColor);
    cameraComponent.SetBloomEnabled(true);
    cameraComponent.SetBloomThreshold(kBloomThreshold);
    cameraComponent.SetBloomIntensity(kBloomIntensity);
    cameraComponent.SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>();
    camera.AddComponent<Engine::SceneViewCameraController>();

    Engine::GameObject& sunObject = CreateObject("Sun");
    Engine::LightComponent& sun = sunObject.AddComponent<Engine::LightComponent>();
    sun.SetIntensity(kSunIntensity);
    sun.SetShadowDistance(kShadowDistance);
    m_sun = sunObject.GetHandle();

    // 地面・斜面・岩（レイの影の物。木の影がこれらの上に落ちる）
    const auto groundMaterial = MakePbr(kit, Engine::Vector4(0.52f, 0.50f, 0.44f, 1.0f), 0.0f, 0.9f);
    SetUpMeshObject(CreateObject("Ground"), meshes.m_plane, groundMaterial, Engine::Vector3::Zero(), Engine::Vector3(kGroundHalf * 2.0f, 1.0f, kGroundHalf * 2.0f));
    SetUpMeshObject(CreateObject("Slope"), meshes.m_cube, groundMaterial, kSlopePosition, kSlopeScale,
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kSlopeDegrees)));
    SetUpMeshObject(CreateObject("Rock"), meshes.m_sphere, MakePbr(kit, Engine::Vector4(0.45f, 0.44f, 0.42f, 1.0f), 0.0f, 0.85f), kRockPosition, kRockScale);

    CreatePlants("CastingPlants", true, 0.0f);
    CreatePlants("NonCastingPlants", false, kNonCastingOffsetX);
    ApplyCameraPose(0);
    ApplyState();
}

void TreeShadowTestScene::CreatePlants(const char* name, bool shouldCastShadows, float originX) {
    const PhotoKit& kit = *m_context.m_kit;
    Engine::GameObject& plantsObject = CreateObject(name);
    plantsObject.GetTransform().SetLocalPosition(Engine::Vector3(originX, 0.0f, 0.0f));
    if (shouldCastShadows) {
        m_castingPlants = plantsObject.GetHandle();
    }
    Engine::VegetationComponent& plants = plantsObject.AddComponent<Engine::VegetationComponent>();

    // 木（樹皮と葉の 2 つの型。変種は置き場所の番号で回す）
    const std::shared_ptr<const TreeShadowTestTrees> trees = kit.m_loadTreeShadowTrees ? kit.m_loadTreeShadowTrees() : nullptr;
    if (trees == nullptr) {
        ENGINE_LOG_ERROR("failed: TreeShadowTestScene could not create the tree meshes; the scene has no trees.");
    }
    else {
        std::vector<Engine::VegetationInstance> instances;
        for (std::size_t slot = 0; slot < kTreeSlots.size(); ++slot) {
            Engine::VegetationInstance& instance = instances.emplace_back();
            instance.m_position = kTreeSlots[slot];
            instance.m_yaw = 0.9f * static_cast<float>(slot);
            instance.m_scale = kTreeScales[slot];
            Engine::VegetationInstanceExtras extras;
            extras.m_variant = static_cast<std::uint32_t>(slot % trees->m_bark.size());
            instance.m_packed = Engine::PackVegetationInstanceExtras(extras);
        }
        auto leafMaterial = MakePbr(kit, Engine::Vector4(0.55f, 0.72f, 0.45f, 1.0f), 0.0f, 0.75f);
        leafMaterial->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLeafTexturePath));
        leafMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
        leafMaterial->SetDoubleSided(true);
        const auto addTreeType = [&](const std::vector<Engine::VegetationMeshVariant>& variants, std::shared_ptr<Engine::Material> material) {
            Engine::VegetationMeshTypeDesc desc;
            desc.m_variants = variants;
            desc.m_lodCount = 3;
            desc.m_lodDistances = { kTreeLodDistances[0], kTreeLodDistances[1], kTreeLodDistances[1] + 1.0f };
            desc.m_maxDistance = kTreeMaxDistance;
            desc.m_material = std::move(material);
            desc.m_shouldCastShadows = shouldCastShadows;
            desc.m_shadowLodShift = kTreeShadowLodShift;
            if (const std::optional<std::uint32_t> type = plants.AddMeshType(desc)) {
                plants.SetInstances(*type, instances);
            }
        };
        addTreeType(trees->m_bark, MakePbr(kit, Engine::Vector4(0.30f, 0.22f, 0.15f, 1.0f), 0.0f, 0.9f));
        addTreeType(trees->m_leaves, std::move(leafMaterial));
    }

    // 低木（立方体の株を帯に並べる）
    Engine::VegetationMeshTypeDesc shrubDesc;
    shrubDesc.m_variants.emplace_back().m_lodMeshes[0] = kit.m_meshes.m_cube;
    shrubDesc.m_material = MakePbr(kit, Engine::Vector4(0.30f, 0.52f, 0.22f, 1.0f), 0.0f, 0.85f);
    shrubDesc.m_shouldCastShadows = shouldCastShadows;
    if (const std::optional<std::uint32_t> type = plants.AddMeshType(shrubDesc)) {
        std::vector<Engine::VegetationInstance> shrubs;
        for (std::uint32_t i = 0; i < kShrubCount; ++i) {
            Engine::VegetationInstance& instance = shrubs.emplace_back();
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kShrubCount);
            instance.m_position = Engine::Vector3(kShrubStripMinX + (kShrubStripMaxX - kShrubStripMinX) * t, kShrubScale * 0.5f, kShrubZ + 0.6f * static_cast<float>(i % 2));
            instance.m_yaw = 0.53f * static_cast<float>(i);
            instance.m_scale = kShrubScale;
        }
        plants.SetInstances(*type, shrubs);
    }
}

void TreeShadowTestScene::ApplyVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isRayTraced = !m_isRayTraced;
        break;
    case 1:
        m_isEvening = !m_isEvening;
        break;
    case 2:
        m_vegetationDistanceIndex = (m_vegetationDistanceIndex + 1) % kVegetationShadowDistances.size();
        break;
    case 3:
        m_isCastingPlantsActive = !m_isCastingPlantsActive;
        break;
    default:
        return;
    }
    ApplyState();
}

void TreeShadowTestScene::ApplyState() {
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        const Engine::Vector3 direction =
            m_isEvening ? ComputeSunlightDirection(kEveningElevation, kEveningAzimuth) : ComputeSunlightDirection(kMorningElevation, kMorningAzimuth);
        sun->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(direction, Engine::Vector3::Up()));
        Engine::LightComponent& light = sun->GetComponent<Engine::LightComponent>();
        light.SetShadowTechnique(m_isRayTraced ? Engine::ShadowTechnique::RayTraced : Engine::ShadowTechnique::ShadowMap);
        light.SetVegetationShadowDistance(kVegetationShadowDistances[m_vegetationDistanceIndex]);
    }
    if (Engine::GameObject* plants = Resolve(m_castingPlants)) {
        plants->SetActive(m_isCastingPlantsActive);
    }
    ENGINE_LOG_INFO(std::format("TreeShadowTestScene: {} shadows, sun {}, vegetation shadow distance {}, casting plants {}.", m_isRayTraced ? "ray-traced" : "shadow-map",
        m_isEvening ? "17:30" : "10:00", kVegetationShadowDistances[m_vegetationDistanceIndex] > 0.0f ? std::format("{} m", kVegetationShadowDistances[m_vegetationDistanceIndex]) : "same as shadow",
        m_isCastingPlantsActive ? "shown" : "hidden"));
}
