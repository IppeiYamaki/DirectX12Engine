#include "Game/Scenes/Tests/TaaTestScene.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Animation/ModelMorphs.h"
#include "Engine/Graphics/Animation/ModelPhysics.h"
#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Render/AntiAliasingMode.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/ParticleEmitter.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/TaaTestController.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"
#include "Game/Scenes/Tests/TreeShadowTestTrees.h"

namespace {
    /// @brief カメラの置き場所と見る点（左の柱の列から右の回る棒までが入る所）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.3f, -4.2f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.9f, 1.5f);
    /// @brief 背景の色と太陽の向き。
    constexpr Engine::Vector4 kClearColor(0.55f, 0.6f, 0.68f, 1.0f);
    constexpr Engine::Vector3 kSunDirection(0.35f, -0.9f, 0.5f);
    /// @brief 物の色。
    constexpr Engine::Vector4 kFloorColor(0.45f, 0.45f, 0.47f, 1.0f);
    constexpr Engine::Vector4 kWallColor(0.92f, 0.92f, 0.9f, 1.0f);
    constexpr Engine::Vector4 kPoleColor(0.08f, 0.08f, 0.1f, 1.0f);
    constexpr Engine::Vector4 kFanColor(0.85f, 0.2f, 0.15f, 1.0f);
    constexpr Engine::Vector4 kSphereColor(0.95f, 0.75f, 0.2f, 1.0f);
    constexpr Engine::Vector4 kTorusColor(0.3f, 0.55f, 0.9f, 1.0f);
    /// @brief 細い柱の列（白い壁の前。太さ 2.5 cm、間 18 cm で 9 本）。
    constexpr int kPoleCount = 9;
    constexpr float kPoleWidth = 0.025f;
    constexpr float kPoleHeight = 1.6f;
    constexpr float kPoleSpacing = 0.18f;
    constexpr float kPoleStartX = -2.9f;
    constexpr float kPoleZ = 2.2f;
    /// @brief 回る細い棒の羽根（長さ 1.4 m、太さ 4 cm。前後の軸の周りに 1 秒 90 度）。
    constexpr Engine::Vector3 kFanPosition(1.9f, 1.1f, 1.2f);
    constexpr float kFanLength = 1.4f;
    constexpr float kFanThickness = 0.04f;
    constexpr float kFanDegreesPerSecond = 90.0f;
    /// @brief 人形の位置と、モデルとモーション（DemoScene と同じ資産）。
    constexpr Engine::Vector3 kDollPosition(-0.2f, 0.0f, 0.6f);
    constexpr std::string_view kDollModelPath = "Models/PmxDoll/PmxDoll.pmx";
    constexpr std::string_view kDollMotionPath = "Models/PmxDoll/PmxDollWave.vmd";
    /// @brief 火の粉（DemoScene の火花と同じ形）。
    constexpr Engine::Vector3 kSparksPosition(0.7f, 0.1f, 0.9f);
    constexpr Engine::Vector4 kSparksStartColor(1.0f, 0.3f, 0.0f, 0.8f);
    constexpr Engine::Vector4 kSparksEndColor(1.0f, 0.35f, 0.0f, 0.0f);
    /// @brief 奥の風で揺れる草木（TAA の t2-6）: 木 2 本の位置と大きさ、低木の列（x の範囲、z、数、大きさ、曲がりの倍率）、風（向き、強さ、流れの速さ）。
    constexpr std::array<Engine::Vector3, 2> kTreePositions = { Engine::Vector3(-0.9f, 0.0f, 5.5f), Engine::Vector3(1.3f, 0.0f, 6.5f) };
    constexpr std::array<float, 2> kTreeScales = { 0.45f, 0.55f };
    constexpr float kShrubMinX = -3.4f;
    constexpr float kShrubMaxX = 3.4f;
    constexpr float kShrubZ = 3.4f;
    constexpr std::uint32_t kShrubCount = 24;
    constexpr float kShrubScale = 0.35f;
    constexpr float kShrubWindBend = 2.0f;
    constexpr Engine::Vector2 kWindDirection(0.94f, 0.34f);
    constexpr float kWindStrength = 0.4f;
    constexpr float kWindSpeed = 3.0f;
    constexpr std::string_view kLeafTexturePath = "Textures/PhotoLeaf.png";

    /// @brief 形の物を 1 つ置く（Lit の単色の Material）。
    Engine::GameObject& CreateShape(Engine::Scene& scene, const PhotoKit& kit, const char* name, std::shared_ptr<Engine::Mesh> mesh, const Engine::Vector4& color,
        const Engine::Vector3& position, const Engine::Vector3& scale) {
        Engine::GameObject& object = scene.CreateObject(name);
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(std::move(mesh));
        renderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, color));
        return object;
    }
} // namespace

TaaTestScene::TaaTestScene(const TestContext& context) : m_context(context) { ENGINE_ASSERT(context.m_kit != nullptr, "TaaTestScene needs a kit."); }

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> TaaTestScene::CreateFreshCopy() const { return std::make_unique<TaaTestScene>(m_context); }
#endif

void TaaTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;

    // カメラ（縁の取り方は TAA で始まる。再生の間は、Game の窓でマウスとキーボードで動かせる）
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.AddComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kClearColor);
    cameraComponent.SetAntiAliasingMode(Engine::AntiAliasingMode::Taa);
    camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance((kCameraTarget - kCameraPosition).Length());

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    CreateShape(*this, kit, "Floor", kit.m_meshes.m_plane, kFloorColor, Engine::Vector3::Zero(), Engine::Vector3(30.0f, 1.0f, 30.0f));

    // 左: 白い壁の前の細い柱の列と、斜めの細い棒（明るい地に暗い細い線。縁のちらつきと階段を見る）
    CreateShape(*this, kit, "Wall", kit.m_meshes.m_cube, kWallColor, Engine::Vector3(-2.2f, 1.0f, kPoleZ + 0.4f), Engine::Vector3(2.4f, 2.0f, 0.1f));
    for (int index = 0; index < kPoleCount; ++index) {
        const float x = kPoleStartX + kPoleSpacing * static_cast<float>(index);
        CreateShape(*this, kit, "Pole", kit.m_meshes.m_cube, kPoleColor, Engine::Vector3(x, kPoleHeight * 0.5f, kPoleZ), Engine::Vector3(kPoleWidth, kPoleHeight, kPoleWidth));
    }
    Engine::GameObject& slanted = CreateShape(*this, kit, "SlantedBar", kit.m_meshes.m_cube, kPoleColor, Engine::Vector3(-2.2f, 1.0f, kPoleZ - 0.1f),
        Engine::Vector3(2.2f, kPoleWidth, kPoleWidth));
    slanted.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(17.0f)));

    // 真ん中: 手を振る人形（スキン）と火の粉（粒）
    CreateDoll();
    Engine::GameObject& sparks = CreateObject("Sparks");
    sparks.GetTransform().SetLocalPosition(kSparksPosition);
    Engine::ParticleEmitter& emitter = sparks.AddComponent<Engine::ParticleEmitter>();
    emitter.SetEmissionRate(60.0f);
    emitter.SetLifetime(0.6f, 1.0f);
    emitter.SetSpeed(2.0f, 3.0f);
    emitter.SetConeAngle(Engine::Math::ToRadians(20.0f));
    emitter.SetSpawnRadius(0.02f);
    emitter.SetAcceleration(Engine::Vector3(0.0f, -9.8f, 0.0f));
    emitter.SetDamping(0.5f);
    emitter.SetStartSize(0.08f);
    emitter.SetEndSize(0.02f);
    emitter.SetStartColor(kSparksStartColor);
    emitter.SetEndColor(kSparksEndColor);
    emitter.SetMaxParticles(200);

    // 右: 回る細い棒の羽根（剛体の速度）と、止まった球とトーラス
    Engine::GameObject& fan = CreateShape(*this, kit, "Fan", kit.m_meshes.m_cube, kFanColor, kFanPosition, Engine::Vector3(kFanLength, kFanThickness, kFanThickness));
    fan.AddComponent<Spinner>(Engine::Vector3::Forward(), Engine::Math::ToRadians(kFanDegreesPerSecond));
    CreateShape(*this, kit, "Sphere", kit.m_meshes.m_sphere, kSphereColor, Engine::Vector3(1.4f, 0.35f, 0.1f), Engine::Vector3(0.7f, 0.7f, 0.7f));
    Engine::GameObject& torus =
        CreateShape(*this, kit, "Torus", kit.m_meshes.m_torus, kTorusColor, Engine::Vector3(2.5f, 0.45f, 0.4f), Engine::Vector3(0.6f, 0.6f, 0.6f));
    torus.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(70.0f)));

    // 奥: 風で揺れる草木（木の 3 段の風と、低木の曲がり。葉は切り抜き）
    CreatePlants();

    // 説明の文とキー（TaaTestController が文を書き替える）
    Engine::GameObject& panel = CreateObject("TestSceneHelp");
    panel.AddComponent<TestSceneHelp>(std::wstring(L"TaaTestScene（TAA の確かめ）"));
    panel.AddComponent<TaaTestController>();
}

void TaaTestScene::CreatePlants() {
    const PhotoKit& kit = *m_context.m_kit;
    Engine::GameObject& plantsObject = CreateObject("Plants");
    Engine::VegetationComponent& plants = plantsObject.AddComponent<Engine::VegetationComponent>();
    plants.SetWind(kWindDirection.Normalized(), kWindStrength);
    plants.SetWindSpeed(kWindSpeed);
    const auto makePbr = [&kit](const Engine::Vector4& color, float roughness) {
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, color);
        material->SetRoughness(roughness);
        return material;
    };

    // 木（TreeShadowTestScene と同じ手続きの木。樹皮と葉の 2 つの型）
    const std::shared_ptr<const TreeShadowTestTrees> trees = kit.m_loadTreeShadowTrees ? kit.m_loadTreeShadowTrees() : nullptr;
    if (trees == nullptr || trees->m_bark.empty()) {
        ENGINE_LOG_ERROR("failed: TaaTestScene could not create the tree meshes; the scene has no trees.");
    }
    else {
        std::vector<Engine::VegetationInstance> instances;
        for (std::size_t slot = 0; slot < kTreePositions.size(); ++slot) {
            Engine::VegetationInstance& instance = instances.emplace_back();
            instance.m_position = kTreePositions[slot];
            instance.m_yaw = 1.3f * static_cast<float>(slot);
            instance.m_scale = kTreeScales[slot];
            Engine::VegetationInstanceExtras extras;
            extras.m_variant = static_cast<std::uint32_t>(slot % trees->m_bark.size());
            instance.m_packed = Engine::PackVegetationInstanceExtras(extras);
        }
        auto leafMaterial = makePbr(Engine::Vector4(0.55f, 0.72f, 0.45f, 1.0f), 0.75f);
        leafMaterial->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLeafTexturePath));
        leafMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
        leafMaterial->SetDoubleSided(true);
        const auto addTreeType = [&](const std::vector<Engine::VegetationMeshVariant>& variants, std::shared_ptr<Engine::Material> material) {
            Engine::VegetationMeshTypeDesc desc;
            desc.m_variants = variants;
            desc.m_lodCount = 1;
            desc.m_material = std::move(material);
            desc.m_shouldCastShadows = true; // 木は影を落とす（印の既定は false。LOD は 1 段なので、影の段は粗くしない）
            if (const std::optional<std::uint32_t> type = plants.AddMeshType(desc)) {
                plants.SetInstances(*type, instances);
            }
        };
        addTreeType(trees->m_bark, makePbr(Engine::Vector4(0.30f, 0.22f, 0.15f, 1.0f), 0.9f));
        addTreeType(trees->m_leaves, std::move(leafMaterial));
    }

    // 低木（立方体の株を帯に並べ、風下へ曲げる）
    Engine::VegetationMeshTypeDesc shrubDesc;
    shrubDesc.m_variants.emplace_back().m_lodMeshes[0] = kit.m_meshes.m_cube;
    shrubDesc.m_material = makePbr(Engine::Vector4(0.30f, 0.52f, 0.22f, 1.0f), 0.85f);
    shrubDesc.m_windBend = kShrubWindBend;
    shrubDesc.m_shouldCastShadows = true; // 低木も影を落とす
    if (const std::optional<std::uint32_t> type = plants.AddMeshType(shrubDesc)) {
        std::vector<Engine::VegetationInstance> shrubs;
        for (std::uint32_t i = 0; i < kShrubCount; ++i) {
            Engine::VegetationInstance& instance = shrubs.emplace_back();
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kShrubCount);
            instance.m_position = Engine::Vector3(kShrubMinX + (kShrubMaxX - kShrubMinX) * t, kShrubScale * 0.5f, kShrubZ + 0.3f * static_cast<float>(i % 2));
            instance.m_yaw = 0.53f * static_cast<float>(i);
            instance.m_scale = kShrubScale;
        }
        plants.SetInstances(*type, shrubs);
    }
}

void TaaTestScene::CreateDoll() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::Model model = assets.LoadModel(kDollModelPath, m_context.m_kit->m_toonShader);
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh != nullptr ? model.m_mesh->FindSkeleton() : nullptr;
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh != nullptr ? model.m_mesh->FindMorphs() : nullptr;
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh != nullptr ? model.m_mesh->FindPhysics() : nullptr;

    Engine::GameObject& doll = CreateObject("Doll");
    doll.GetTransform().SetLocalPosition(kDollPosition);
    // モデルの前（+Z）を、カメラの方へ向ける（同じ高さの点を向くので傾かない）
    doll.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, kDollPosition.y, kCameraPosition.z));
    Engine::MeshRenderer& renderer = doll.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));
    renderer.SetMaterials(std::move(model.m_materials));

    Engine::Animator& animator = doll.AddComponent<Engine::Animator>();
    animator.SetSkeleton(std::move(skeleton));
    animator.SetMorphs(std::move(morphs));
    animator.SetPhysics(std::move(physics));
    animator.SetMotion(assets.LoadMotion(kDollMotionPath));
    animator.SetMotionLooping(true);
    animator.PlayMotion();
}
