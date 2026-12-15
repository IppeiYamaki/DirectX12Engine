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
#include "Engine/Graphics/Mesh.h"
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
    /// @brief 円板の光（PT5）。白い炉から遠く離した所（ほかの場面の物は止めるので、互いに照らさない）。床は灰色の Lit（線形 0.5）、円板は下を向いた Pbr の発光
    ///        （黒、発光の色 1 × 強さ 2）。円板は直径 1 の円柱（64 角形）を平たくした物で、下の蓋がちょうど床から kDiskHeight の高さに来る。
    const Engine::Vector3 kDiskOrigin(200.0f, 0.0f, 0.0f);
    constexpr float kDiskHeight = 1.0f;
    constexpr float kDiskThickness = 1e-4f; ///< 円柱の高さ（横の面の光を無視できる程度に薄く。横の面の分は 0.02% 以下）
    constexpr float kDiskEmission = 2.0f;
    constexpr float kDiskFloorSize = 6.0f;
    constexpr Engine::Vector4 kGray(0.7353570f, 0.7353570f, 0.7353570f, 1.0f); ///< 見た目の色 0.7354 は線形の 0.5
    constexpr Engine::Vector4 kBlack(0.0f, 0.0f, 0.0f, 1.0f);
    /// @brief 光る板（PT5）。円板と反対の遠く。床の上 1.5〜2.4 m に、4 × 4 の小さな板（一辺 0.25）を下向きに並べ、色と強さを変える。床に粗さ 0.2・0.6 の球。
    const Engine::Vector3 kPanelsOrigin(-200.0f, 0.0f, 0.0f);
    constexpr std::size_t kPanelColumns = 4;
    constexpr std::size_t kPanelRows = 4;
    constexpr float kPanelSpacing = 1.1f;
    constexpr float kPanelSize = 0.25f;
    constexpr float kPanelFloorSize = 10.0f;
    constexpr std::array<Engine::Vector3, 4> kPanelColors = {
        Engine::Vector3(1.0f, 0.85f, 0.6f), Engine::Vector3(0.6f, 0.8f, 1.0f), Engine::Vector3(1.0f, 0.5f, 0.4f), Engine::Vector3(0.7f, 1.0f, 0.6f) };
    /// @brief 背景（カメラのレイが外れたときの色）。球の縁を見分けやすいように黒。
    constexpr Engine::Vector4 kClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    /// @brief 説明の文（Game の窓の左上に重ねる。TestSceneHelp）。
    constexpr const wchar_t* kHelpText = L"パストレースの試験（白い炉・積分球・円板の光・光る板）\n1: 白い炉　2: 積分球　3: 円板の光　4: 光る板（カメラの置き場所。動かした後も戻れる）\n"
                                         L"見方: 「表示」の「パストレース（参照）」の「絵」で、白い炉の球も積分球の中も 1.0。円板の真下の床は約 0.2。"
                                         L"3・4 は帯の「光の引き方」を替えても平均が同じ";
    /// @brief カメラの操作の注視点の距離の下限（置き場所の位置と見る点が同じでも、0 を渡さない）。
    constexpr float kMinPivotDistance = 0.05f;

    /// @brief カメラの置き場所 1 つ（位置、見る点、縦の画角）。
    struct Pose {
        Engine::Vector3 m_position;
        Engine::Vector3 m_target;
        float m_fieldOfViewDegrees = 50.0f;
    };
    /// @brief CameraPose の順（白い炉、積分球の中、円板の光、光る板）。円板の光は、画面の真ん中が円板の真下の床の点になる（解析解と比べる点）。
    const std::array<Pose, static_cast<std::size_t>(PathTraceTestScene::CameraPose::Count)> kPoses = {
        Pose{ Engine::Vector3(0.0f, 0.0f, -7.5f), Engine::Vector3(0.75f, 0.0f, 0.0f), 45.0f },
        Pose{ kIntegratingSpherePosition, kIntegratingSpherePosition + Engine::Vector3(0.3f, 0.2f, 1.0f), 70.0f },
        Pose{ kDiskOrigin + Engine::Vector3(0.0f, 0.6f, -1.8f), kDiskOrigin, 50.0f },
        Pose{ kPanelsOrigin + Engine::Vector3(0.0f, 1.6f, -5.5f), kPanelsOrigin + Engine::Vector3(0.0f, 0.6f, 0.0f), 55.0f },
    };
    /// @brief 置き場所ごとに動かす物の親（m_groups の番号）と、環境光（白い炉と積分球は一様な白、円板と光る板は 0）。
    constexpr std::array<std::size_t, static_cast<std::size_t>(PathTraceTestScene::CameraPose::Count)> kPoseGroups = { 0, 0, 1, 2 };
    const std::array<Engine::Vector3, 3> kGroupAmbientColors = { kAmbientColor, Engine::Vector3(0.0f, 0.0f, 0.0f), Engine::Vector3(0.0f, 0.0f, 0.0f) };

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
    // その場面の物だけを動かし、環境光をその場面の値にする（ほかの場面の物の光と影を混ぜない。PT5）
    const std::size_t activeGroup = kPoseGroups[static_cast<std::size_t>(pose)];
    for (std::size_t group = 0; group < m_groups.size(); ++group) {
        if (Engine::GameObject* object = Resolve(m_groups[group]); object != nullptr) {
            object->SetActive(group == activeGroup);
        }
    }
    if (Engine::GameObject* sun = Resolve(m_sun); sun != nullptr) {
        sun->GetComponent<Engine::LightComponent>().SetAmbientColor(kGroupAmbientColors[activeGroup]);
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
    m_poseActions = { FindTestAction(actions, GameActions::kTestCamera1), FindTestAction(actions, GameActions::kTestCamera2),
        FindTestAction(actions, GameActions::kTestVariant3), FindTestAction(actions, GameActions::kTestVariant4) };

    // カメラ（空・ブルーム・ディザなし。トーンマップと露出は Engine の既定のまま）。マウスとキーで動かせる（README の「カメラの操作」）
    Engine::GameObject& camera = CreateObject("MainCamera");
    m_camera = camera.GetHandle();
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(kClearColor);
    camera.AddComponent<Engine::SceneViewCameraController>();
    // この Scene の説明とキー（Game の窓の左上に重ねる）
    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(kHelpText);

    // 光: 太陽は強さ 0 で影なし、環境光は一様な白
    Engine::GameObject& sunObject = CreateObject("Sun");
    m_sun = sunObject.GetHandle();
    sunObject.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    Engine::LightComponent& sun = sunObject.AddComponent<Engine::LightComponent>();
    sun.SetIntensity(0.0f);
    sun.SetShadowCastingEnabled(false);
    sun.SetAmbientColor(kAmbientColor);
    sun.SetDebugLinesEnabled(false);

    // 場面ごとの物の親（置き場所を選ぶと、その場面の親だけを動かす）
    const std::array<const char*, 3> groupNames = { "FurnaceGroup", "DiskLightGroup", "EmissivePanelsGroup" };
    for (std::size_t group = 0; group < m_groups.size(); ++group) {
        m_groups[group] = CreateObject(groupNames[group]).GetHandle();
    }
    std::size_t currentGroup = 0;
    const auto createObject = [this, &currentGroup](std::string name, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
                                  const Engine::Vector3& position, const Engine::Vector3& scale) -> Engine::GameObject& {
        Engine::GameObject& object = CreateObject(std::move(name));
        object.GetTransform().SetParent(&Resolve(m_groups[currentGroup])->GetTransform(), false);
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(mesh);
        renderer.SetMaterial(std::move(material));
        return object;
    };
    const auto createSphere = [&createObject, &kit](std::string name, std::shared_ptr<Engine::Material> material, const Engine::Vector3& position, float scale) {
        (void)createObject(std::move(name), kit.m_meshes.m_sphere, std::move(material), position, Engine::Vector3(scale, scale, scale));
    };
    const auto makeEmissive = [&kit](const Engine::Vector3& color, float strength) {
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, kBlack);
        material->SetMetallic(0.0f);
        material->SetRoughness(1.0f);
        material->SetEmissiveColor(color);
        material->SetEmissionStrength(strength);
        return material;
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

    // 円板の光（PT5）: 灰色の床と、下を向いた光る円板（平たくした円柱。下の蓋の高さが kDiskHeight）
    currentGroup = 1;
    (void)createObject("DiskFloor", kit.m_meshes.m_plane, std::make_shared<Engine::Material>(kit.m_litShader, kGray), kDiskOrigin,
        Engine::Vector3(kDiskFloorSize, 1.0f, kDiskFloorSize));
    (void)createObject("DiskLight", kit.m_meshes.m_cylinder, makeEmissive(Engine::Vector3(1.0f, 1.0f, 1.0f), kDiskEmission),
        kDiskOrigin + Engine::Vector3(0.0f, kDiskHeight + 0.5f * kDiskThickness, 0.0f), Engine::Vector3(1.0f, kDiskThickness, 1.0f));

    // 光る板（PT5）: 灰色の床、下を向いた小さな光る板 16 枚（平面は +Y が表なので、X の周りに半回転）、粗さ 0.2・0.6 の球
    currentGroup = 2;
    (void)createObject("PanelsFloor", kit.m_meshes.m_plane, std::make_shared<Engine::Material>(kit.m_litShader, kGray), kPanelsOrigin,
        Engine::Vector3(kPanelFloorSize, 1.0f, kPanelFloorSize));
    const Engine::Quaternion facingDown = Engine::Quaternion::FromAxisAngle(Engine::Vector3(1.0f, 0.0f, 0.0f), Engine::Math::kPi);
    for (std::size_t row = 0; row < kPanelRows; ++row) {
        for (std::size_t column = 0; column < kPanelColumns; ++column) {
            const std::size_t index = row * kPanelColumns + column;
            const float x = (static_cast<float>(column) - 0.5f * static_cast<float>(kPanelColumns - 1)) * kPanelSpacing;
            const float z = (static_cast<float>(row) - 0.5f * static_cast<float>(kPanelRows - 1)) * kPanelSpacing;
            const float y = 1.5f + 0.3f * static_cast<float>((index * 7) % 4);
            const float strength = 4.0f + 4.0f * static_cast<float>((index * 5) % 3);
            Engine::GameObject& panel = createObject(std::format("Panel_{}", index), kit.m_meshes.m_plane, makeEmissive(kPanelColors[index % kPanelColors.size()], strength),
                kPanelsOrigin + Engine::Vector3(x, y, z), Engine::Vector3(kPanelSize, 1.0f, kPanelSize));
            panel.GetTransform().SetLocalRotation(facingDown);
        }
    }
    createSphere("PanelsSphere_R02", makePbr(0.0f, 0.2f), kPanelsOrigin + Engine::Vector3(-0.8f, 0.6f, 0.0f), kSphereScale);
    createSphere("PanelsSphere_R06", makePbr(0.0f, 0.6f), kPanelsOrigin + Engine::Vector3(0.8f, 0.6f, 0.0f), kSphereScale);

    ApplyCameraPose(CameraPose::Furnace);
}

void PathTraceTestScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // 操作は InputActions の名前で読む（割り当ては GameMain::RegisterInputActions。FW12-INP-001）
    const Engine::InputActions& actions = GetServices().GetInputActions();
    for (std::size_t pose = 0; pose < m_poseActions.size(); ++pose) {
        if (actions.IsPressed(m_poseActions[pose])) {
            ApplyCameraPose(static_cast<CameraPose>(pose));
            break;
        }
    }
}
