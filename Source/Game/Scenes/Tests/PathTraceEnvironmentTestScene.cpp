#include "Game/Scenes/Tests/PathTraceEnvironmentTestScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/SkyComponent.h"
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
    /// @brief 床（1 辺 kFloorSize の板。灰色の拡散）。
    constexpr float kFloorSize = 12.0f;
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.5f, 1.0f);
    /// @brief 球（直径 kSphereScale。左から白い拡散、粗さ 0.3 と 0.7 の金属でない白）。
    constexpr float kSphereScale = 1.0f;
    constexpr float kSphereSpacing = 1.4f;
    constexpr std::array<float, 2> kRoughnesses = { 0.3f, 0.7f };
    constexpr Engine::Vector4 kWhite(0.9f, 0.9f, 0.9f, 1.0f);
    /// @brief 1 の太陽（低い。空の明るさが太陽の側に偏る）と、空の地面の色。
    constexpr float kSunElevationDegrees = 12.0f;
    constexpr float kSunAzimuthDegrees = 60.0f;
    constexpr float kSunIntensity = 2.0f;
    constexpr Engine::Vector3 kSkyGroundColor(0.30f, 0.30f, 0.32f);
    /// @brief 2 の光（床の上に 8 × 4 に並べる。偶数の列は点、奇数の列は下を向くスポット）。
    constexpr std::uint32_t kLightColumns = 8;
    constexpr std::uint32_t kLightRows = 4;
    constexpr float kLightSpacing = 1.2f;
    constexpr float kLightHeight = 1.6f;
    constexpr float kLightRange = 3.0f;
    constexpr float kLightIntensity = 1.5f;
    constexpr float kSpotAngleDegrees = 40.0f;
    constexpr float kSpotInnerAngleDegrees = 25.0f;
    constexpr std::array<Engine::Vector3, 4> kLightColors = {
        Engine::Vector3(1.0f, 0.55f, 0.35f),
        Engine::Vector3(0.45f, 0.7f, 1.0f),
        Engine::Vector3(0.6f, 1.0f, 0.5f),
        Engine::Vector3(1.0f, 0.9f, 0.75f),
    };
    /// @brief 3 の夜: 月（高さと方角。度）と、月の光（平行光源の強さと色）、地平線の下の太陽の高さ。
    constexpr float kMoonElevationDegrees = 32.0f;
    constexpr float kMoonAzimuthDegrees = 20.0f;
    constexpr float kMoonLightIntensity = 0.05f;
    constexpr Engine::Vector3 kMoonLightColor(0.62f, 0.72f, 1.0f);
    constexpr float kNightSunElevationDegrees = -20.0f;
    /// @brief 3 の絵の床（Checker.png を kCheckerTileSize m ごとに三平面で貼る。粗さ kCheckerRoughness の金属でない Pbr）と、金属の球（銀色。滑らかと粗い）。
    constexpr std::string_view kCheckerTexturePath = "Textures/Checker.png";
    constexpr float kCheckerTileSize = 0.5f;
    constexpr float kCheckerRoughness = 0.5f;
    constexpr Engine::Vector4 kMetalColor(0.95f, 0.95f, 0.95f, 1.0f);
    constexpr std::array<float, 2> kMetalRoughnesses = { 0.05f, 0.35f };
    constexpr float kMetalSphereX = 2.8f;
    /// @brief 3 のカメラ（低い所から少し上を向き、床と球と空を写す）。
    constexpr Engine::Vector3 kNightCameraPosition(0.0f, 1.2f, -6.5f);
    constexpr Engine::Vector3 kNightCameraTarget(0.0f, 2.5f, 0.5f);
    /// @brief カメラ（床の手前の上から、球と光の並びを見下ろす）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 3.2f, -6.5f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.5f, 0.5f);
    constexpr float kFieldOfViewDegrees = 55.0f;
    constexpr float kMinPivotDistance = 0.05f;
    /// @brief 説明の文（Game の窓の左上に重ねる。TestSceneHelp）。
    constexpr const wchar_t* kHelpText = L"パストレースの環境の重点と光の選び（PT4）と、夜の空と絵の床（PT6）\n"
                                         L"1: 環境（低い太陽の空）　2: 光 32 個（太陽と環境なし）　3: 夜の空と絵の床（星と月、照り返しのミップ）\n"
                                         L"見方: 「表示」の「パストレース（参照）」で、帯の「光の引き方」を替えても平均は同じ（ノイズだけが違う）";

    /// @brief 操作の持ち手を引く（GameMain::RegisterInputActions が登録する。無ければアサートで知らせ、無効の持ち手を返す）。
    Engine::InputActionId FindTestAction(const Engine::InputActions& actions, std::string_view name) {
        const std::optional<Engine::InputActionId> action = actions.FindAction(name);
        ENGINE_ASSERT(action.has_value(), "The test scene action is not registered (GameMain::RegisterInputActions).");
        return action.value_or(Engine::InputActionId{});
    }

    /// @brief 太陽の高さと方角から、光の進む向き（太陽から地面へ。長さ 1）。方角 0 で +Z（奥）の空。
    [[nodiscard]] Engine::Vector3 ComputeSunlightDirection(float elevationDegrees, float azimuthDegrees) {
        const float elevation = Engine::Math::ToRadians(elevationDegrees);
        const float azimuth = Engine::Math::ToRadians(azimuthDegrees);
        return -Engine::Vector3(std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth));
    }
} // namespace

PathTraceEnvironmentTestScene::PathTraceEnvironmentTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "TestContext needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> PathTraceEnvironmentTestScene::CreateFreshCopy() const { return std::make_unique<PathTraceEnvironmentTestScene>(m_context); }
#endif

void PathTraceEnvironmentTestScene::ApplyMode(Mode mode) {
    const bool isEnvironment = mode == Mode::Environment;
    const bool isNight = mode == Mode::Night;
    if (Engine::GameObject* sun = Resolve(m_sun); sun != nullptr) {
        // 3 の夜は、平行光源を月の光にする（向きは月の向き。空の太陽は SkyComponent で地平線の下に置く）
        const float elevation = isNight ? kMoonElevationDegrees : kSunElevationDegrees;
        const float azimuth = isNight ? kMoonAzimuthDegrees : kSunAzimuthDegrees;
        sun->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(ComputeSunlightDirection(elevation, azimuth), Engine::Vector3::Up()));
        Engine::LightComponent& light = sun->GetComponent<Engine::LightComponent>();
        light.SetIntensity(isNight ? kMoonLightIntensity : (isEnvironment ? kSunIntensity : 0.0f));
        light.SetColor(isNight ? kMoonLightColor : Engine::Vector3(1.0f, 1.0f, 1.0f));
    }
    if (Engine::GameObject* camera = Resolve(m_camera); camera != nullptr) {
        Engine::SkyComponent& sky = camera->GetComponent<Engine::SkyComponent>();
        sky.SetEnvironmentLightingEnabled(isEnvironment || isNight);
        sky.SetSunDirectionOverrideEnabled(isNight);
        sky.SetSunElevation(isNight ? kNightSunElevationDegrees : kSunElevationDegrees);
        sky.SetSunAzimuth(kSunAzimuthDegrees);
        sky.SetMoonEnabled(isNight);
        sky.SetMoonElevation(kMoonElevationDegrees);
        sky.SetMoonAzimuth(kMoonAzimuthDegrees);
        const Engine::Vector3 position = isNight ? kNightCameraPosition : kCameraPosition;
        const Engine::Vector3 target = isNight ? kNightCameraTarget : kCameraTarget;
        camera->GetTransform().SetLocalPosition(position);
        camera->GetTransform().LookAt(target);
        camera->GetComponent<Engine::SceneViewCameraController>().SetPivotDistance(std::max(kMinPivotDistance, (target - position).Length()));
    }
    if (Engine::GameObject* lights = Resolve(m_lights); lights != nullptr) {
        lights->SetActive(mode == Mode::Lights);
    }
    if (Engine::GameObject* day = Resolve(m_dayObjects); day != nullptr) {
        day->SetActive(!isNight);
    }
    if (Engine::GameObject* night = Resolve(m_nightObjects); night != nullptr) {
        night->SetActive(isNight);
    }
}

void PathTraceEnvironmentTestScene::OnLoad() {
    const PhotoKit& kit = *m_context.m_kit;
    const Engine::InputActions& actions = GetServices().GetInputActions();
    m_environmentAction = FindTestAction(actions, GameActions::kTestVariant1);
    m_lightsAction = FindTestAction(actions, GameActions::kTestVariant2);
    m_nightAction = FindTestAction(actions, GameActions::kTestVariant3);

    // カメラ（空と環境の光。ブルームとディザは付けない。トーンマップと露出は Engine の既定のまま）。マウスとキーで動かせる（README の「カメラの操作」）
    Engine::GameObject& camera = CreateObject("MainCamera");
    m_camera = camera.GetHandle();
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.AddComponent<Engine::CameraComponent>();
    cameraComponent.SetFieldOfView(Engine::Math::ToRadians(kFieldOfViewDegrees));
    Engine::SkyComponent& sky = camera.AddComponent<Engine::SkyComponent>();
    sky.SetGroundColor(kSkyGroundColor);
    sky.SetEnvironmentLightingEnabled(true);
    camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance(std::max(kMinPivotDistance, (kCameraTarget - kCameraPosition).Length()));
    // この Scene の説明とキー（Game の窓の左上に重ねる）
    CreateObject("TestSceneHelp").AddComponent<TestSceneHelp>(kHelpText);

    // 太陽（環境光は黒。環境の光が on の間は読まれず、off の 2 では光 32 個だけになる）
    Engine::GameObject& sunObject = CreateObject("Sun");
    m_sun = sunObject.GetHandle();
    sunObject.GetTransform().SetLocalRotation(
        Engine::Quaternion::LookRotation(ComputeSunlightDirection(kSunElevationDegrees, kSunAzimuthDegrees), Engine::Vector3::Up()));
    Engine::LightComponent& sun = sunObject.AddComponent<Engine::LightComponent>();
    sun.SetIntensity(kSunIntensity);
    sun.SetAmbientColor(Engine::Vector3(0.0f, 0.0f, 0.0f));
    sun.SetDebugLinesEnabled(false);

    // 1・2 の床と球の親と、3 の絵の床と金属の球の親（ApplyMode が片方だけ有効にする）
    Engine::GameObject& dayObjects = CreateObject("DayObjects");
    m_dayObjects = dayObjects.GetHandle();
    Engine::GameObject& nightObjects = CreateObject("NightObjects");
    m_nightObjects = nightObjects.GetHandle();
    Engine::Transform* meshParent = &dayObjects.GetTransform();
    const auto createMesh = [this, &meshParent](std::string name, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
                                const Engine::Vector3& position, const Engine::Vector3& scale) {
        Engine::GameObject& object = CreateObject(std::move(name));
        object.GetTransform().SetParent(meshParent, false);
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(mesh);
        renderer.SetMaterial(std::move(material));
    };
    const auto makePbr = [&kit](float roughness) {
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, kWhite);
        material->SetMetallic(0.0f);
        material->SetRoughness(roughness);
        return material;
    };

    // 床と球
    createMesh("Floor", kit.m_meshes.m_plane, std::make_shared<Engine::Material>(kit.m_litShader, kFloorColor), Engine::Vector3(0.0f, 0.0f, 0.0f),
        Engine::Vector3(kFloorSize, 1.0f, kFloorSize));
    const Engine::Vector3 sphereScale(kSphereScale, kSphereScale, kSphereScale);
    createMesh("Diffuse", kit.m_meshes.m_sphere, std::make_shared<Engine::Material>(kit.m_litShader, kWhite), Engine::Vector3(-kSphereSpacing, kSphereScale * 0.5f, 0.0f),
        sphereScale);
    for (std::size_t index = 0; index < kRoughnesses.size(); ++index) {
        createMesh(std::format("Dielectric_R{}", index), kit.m_meshes.m_sphere, makePbr(kRoughnesses[index]),
            Engine::Vector3(static_cast<float>(index) * kSphereSpacing, kSphereScale * 0.5f, 0.0f), sphereScale);
    }

    // 3 の絵の床と金属の球（1・2 の球はそのまま使わず、同じ並びを複製する。床だけ絵にする）
    meshParent = &nightObjects.GetTransform();
    auto checkerMaterial = makePbr(kCheckerRoughness);
    checkerMaterial->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kCheckerTexturePath));
    checkerMaterial->SetTriplanar(kCheckerTileSize);
    createMesh("CheckerFloor", kit.m_meshes.m_plane, std::move(checkerMaterial), Engine::Vector3(0.0f, 0.0f, 0.0f), Engine::Vector3(kFloorSize, 1.0f, kFloorSize));
    createMesh("NightDiffuse", kit.m_meshes.m_sphere, std::make_shared<Engine::Material>(kit.m_litShader, kWhite),
        Engine::Vector3(-kSphereSpacing, kSphereScale * 0.5f, 0.0f), sphereScale);
    for (std::size_t index = 0; index < kRoughnesses.size(); ++index) {
        createMesh(std::format("NightDielectric_R{}", index), kit.m_meshes.m_sphere, makePbr(kRoughnesses[index]),
            Engine::Vector3(static_cast<float>(index) * kSphereSpacing, kSphereScale * 0.5f, 0.0f), sphereScale);
    }
    for (std::size_t index = 0; index < kMetalRoughnesses.size(); ++index) {
        auto metal = std::make_shared<Engine::Material>(kit.m_pbrShader, kMetalColor);
        metal->SetMetallic(1.0f);
        metal->SetRoughness(kMetalRoughnesses[index]);
        createMesh(std::format("NightMetal_R{}", index), kit.m_meshes.m_sphere, std::move(metal),
            Engine::Vector3(index == 0 ? -kMetalSphereX : kMetalSphereX, kSphereScale * 0.5f, 0.0f), sphereScale);
    }

    // 光 32 個（2 で有効にする。影は落とさない（点の光の影の枠を使わない。パストレースは影のレイで遮る））
    Engine::GameObject& lights = CreateObject("Lights");
    m_lights = lights.GetHandle();
    for (std::uint32_t row = 0; row < kLightRows; ++row) {
        for (std::uint32_t column = 0; column < kLightColumns; ++column) {
            Engine::GameObject& object = CreateObject(std::format("Light_{}_{}", row, column));
            object.GetTransform().SetParent(&lights.GetTransform(), false);
            const float x = (static_cast<float>(column) - 0.5f * static_cast<float>(kLightColumns - 1)) * kLightSpacing;
            const float z = (static_cast<float>(row) - 0.5f * static_cast<float>(kLightRows - 1)) * kLightSpacing;
            object.GetTransform().SetLocalPosition(Engine::Vector3(x, kLightHeight, z));
            Engine::LightComponent& light = object.AddComponent<Engine::LightComponent>();
            const bool isSpot = (column % 2) == 1;
            light.SetType(isSpot ? Engine::LightType::Spot : Engine::LightType::Point);
            if (isSpot) {
                object.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(Engine::Vector3(0.0f, -1.0f, 0.0f), Engine::Vector3(0.0f, 0.0f, 1.0f)));
                light.SetSpotAngle(Engine::Math::ToRadians(kSpotAngleDegrees));
                light.SetSpotInnerAngle(Engine::Math::ToRadians(kSpotInnerAngleDegrees));
            }
            light.SetColor(kLightColors[(row * kLightColumns + column) % kLightColors.size()]);
            light.SetIntensity(kLightIntensity);
            light.SetRange(kLightRange);
            light.SetDistanceFadeEnabled(false);
            light.SetDebugLinesEnabled(false);
        }
    }
    ApplyMode(Mode::Environment);
}

void PathTraceEnvironmentTestScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // 操作は InputActions の名前で読む（割り当ては GameMain::RegisterInputActions。FW12-INP-001）
    const Engine::InputActions& actions = GetServices().GetInputActions();
    if (actions.IsPressed(m_environmentAction)) {
        ApplyMode(Mode::Environment);
    }
    else if (actions.IsPressed(m_lightsAction)) {
        ApplyMode(Mode::Lights);
    }
    else if (actions.IsPressed(m_nightAction)) {
        ApplyMode(Mode::Night);
    }
}
