#include "Game/Scenes/Demo/DemoPathTraceRoomScene.h"

#include <format>
#include <memory>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 部屋の内側の大きさ（m。x は −kRoomHalfWidth〜kRoomHalfWidth、y は 0〜kRoomHeight、z は 0〜kRoomDepth。手前の z = 0 は開ける）と壁の厚さ。
    constexpr float kRoomHalfWidth = 2.0f;
    constexpr float kRoomHeight = 4.0f;
    constexpr float kRoomDepth = 4.0f;
    constexpr float kWallThickness = 0.1f;
    /// @brief 壁の色（見た目の色）。白は床・天井・奥と箱、赤は左、緑は右。
    constexpr Engine::Vector4 kWhite(0.80f, 0.80f, 0.78f, 1.0f);
    constexpr Engine::Vector4 kRed(0.75f, 0.10f, 0.08f, 1.0f);
    constexpr Engine::Vector4 kGreen(0.16f, 0.58f, 0.14f, 1.0f);
    constexpr float kWallRoughness = 0.9f;
    /// @brief 背の高い箱（奥の左）と低い箱（手前の右）。y の回転（度）で少し向きを変える。
    const Engine::Vector3 kTallBoxPosition(-0.75f, 1.2f, 2.7f);
    const Engine::Vector3 kTallBoxScale(1.1f, 2.4f, 1.1f);
    constexpr float kTallBoxYawDegrees = 18.0f;
    const Engine::Vector3 kShortBoxPosition(0.8f, 0.6f, 1.5f);
    const Engine::Vector3 kShortBoxScale(1.1f, 1.2f, 1.1f);
    constexpr float kShortBoxYawDegrees = -17.0f;
    /// @brief 低い箱の上の金属の球（直径 m）。
    constexpr float kMetalSphereDiameter = 0.7f;
    const Engine::Vector3 kMetalSpherePosition(0.8f, 1.2f + kMetalSphereDiameter * 0.5f, 1.5f);
    constexpr Engine::Vector4 kMetalColor(0.95f, 0.93f, 0.88f, 1.0f);
    constexpr float kMetalRoughness = 0.08f;
    /// @brief 天井の発光の板（天井のすぐ下。大きさ m と発光の強さ。Lit の発光は 基本色 × 強さ）。
    const Engine::Vector3 kPanelScale(1.0f, 0.02f, 1.0f);
    constexpr float kPanelEmission = 6.0f;
    /// @brief 天井の近くの点光源（ラスターの絵も照らす。影を落とす）。
    const Engine::Vector3 kPointLightPosition(0.0f, 3.55f, 2.0f);
    const Engine::Vector3 kPointLightColor(1.0f, 0.93f, 0.82f);
    constexpr float kPointLightIntensity = 6.0f;
    constexpr float kPointLightRange = 9.0f;
    /// @brief 太陽は強さ 0（影なし）。環境光はごく弱く（開いた手前から入る光の代わり。パストレースでは環境の光になる）。
    const Engine::Vector3 kSunDirection(0.0f, -1.0f, 0.3f);
    const Engine::Vector3 kAmbientColor(0.02f, 0.02f, 0.022f);
    /// @brief 背景（部屋の外）の色。
    constexpr Engine::Vector4 kClearColor(0.0f, 0.0f, 0.0f, 1.0f);
} // namespace

DemoPathTraceRoomScene::DemoPathTraceRoomScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::PathTraceRoom, context, L"パストレースの部屋（照り返し）", L"1: 通常 ⇄ パストレース") {}

PhotoRenderOverrides DemoPathTraceRoomScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_isPathTraced = m_isPathTraced;
    return overrides;
}

void DemoPathTraceRoomScene::OnVariantKey(std::size_t index) {
    if (index != 0) {
        return;
    }
    m_isPathTraced = !m_isPathTraced;
    ShowStatus(std::format(L"描き方: {}", m_isPathTraced ? L"パストレース（サンプルが目標に届くまで待つ）" : L"通常"));
}

void DemoPathTraceRoomScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    GetCamera().SetClearColor(kClearColor);

    Engine::LightComponent& sun = CreateSun(kSunDirection, 0.0f);
    sun.SetShadowCastingEnabled(false);
    sun.SetAmbientColor(kAmbientColor);
    sun.SetDebugLinesEnabled(false); // 光の向きの線は、比べる 2 枚の両方に重なるので出さない（Debug）

    // 壁（内側の面が部屋の境になるよう、厚さの半分だけ外へ出す）
    const auto white = MakePbr(kWhite, 0.0f, kWallRoughness);
    const float centerZ = kRoomDepth * 0.5f;
    const float outerWidth = kRoomHalfWidth * 2.0f + kWallThickness * 2.0f;
    CreateMeshObject("Floor", meshes.m_cube, white, Engine::Vector3(0.0f, -kWallThickness * 0.5f, centerZ), Engine::Vector3(outerWidth, kWallThickness, kRoomDepth));
    CreateMeshObject("Ceiling", meshes.m_cube, white, Engine::Vector3(0.0f, kRoomHeight + kWallThickness * 0.5f, centerZ),
        Engine::Vector3(outerWidth, kWallThickness, kRoomDepth));
    CreateMeshObject("BackWall", meshes.m_cube, white, Engine::Vector3(0.0f, kRoomHeight * 0.5f, kRoomDepth + kWallThickness * 0.5f),
        Engine::Vector3(outerWidth, kRoomHeight + kWallThickness * 2.0f, kWallThickness));
    CreateMeshObject("LeftWall", meshes.m_cube, MakePbr(kRed, 0.0f, kWallRoughness), Engine::Vector3(-kRoomHalfWidth - kWallThickness * 0.5f, kRoomHeight * 0.5f, centerZ),
        Engine::Vector3(kWallThickness, kRoomHeight, kRoomDepth));
    CreateMeshObject("RightWall", meshes.m_cube, MakePbr(kGreen, 0.0f, kWallRoughness), Engine::Vector3(kRoomHalfWidth + kWallThickness * 0.5f, kRoomHeight * 0.5f, centerZ),
        Engine::Vector3(kWallThickness, kRoomHeight, kRoomDepth));

    // 箱と金属の球
    CreateMeshObject("TallBox", meshes.m_cube, white, kTallBoxPosition, kTallBoxScale,
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(kTallBoxYawDegrees)));
    CreateMeshObject("ShortBox", meshes.m_cube, white, kShortBoxPosition, kShortBoxScale,
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(kShortBoxYawDegrees)));
    CreateMeshObject("MetalSphere", meshes.m_sphere, MakePbr(kMetalColor, 1.0f, kMetalRoughness), kMetalSpherePosition,
        Engine::Vector3(kMetalSphereDiameter, kMetalSphereDiameter, kMetalSphereDiameter));

    // 天井の発光の板（影は落とさない。点光源を遮らない）
    auto panelMaterial = MakeLit(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
    panelMaterial->SetEmissionStrength(kPanelEmission);
    Engine::GameObject& panel = CreateMeshObject("LightPanel", meshes.m_cube, std::move(panelMaterial),
        Engine::Vector3(0.0f, kRoomHeight - kPanelScale.y * 0.5f, centerZ), kPanelScale);
    panel.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);

    // 天井の近くの点光源（影を落とす）
    Engine::GameObject& pointObject = CreateObject("PointLight");
    pointObject.GetTransform().SetLocalPosition(kPointLightPosition);
    Engine::LightComponent& point = pointObject.AddComponent<Engine::LightComponent>();
    point.SetType(Engine::LightType::Point);
    point.SetColor(kPointLightColor);
    point.SetIntensity(kPointLightIntensity);
    point.SetRange(kPointLightRange);
    point.SetPunctualShadowEnabled(true);
    point.SetDebugLinesEnabled(false);

    // カメラ: 正面（部屋全体）、寄り（低い箱と球と、緑の壁の照り返し）
    SetCameraPoses({
        { Engine::Vector3(0.0f, 2.0f, -6.2f), Engine::Vector3(0.0f, 1.95f, 2.0f), 40.0f },
        { Engine::Vector3(-0.6f, 1.6f, -1.6f), Engine::Vector3(0.7f, 1.0f, 1.8f), 45.0f },
    });
}
