#include "Game/Scenes/Demo/DemoPunctualShadowScene.h"

#include <cstddef>
#include <format>
#include <initializer_list>
#include <string_view>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 床の半分の幅（m）、奥の壁の位置・高さ・厚さ、右の低い壁。
    constexpr float kFloorHalf = 7.0f;
    constexpr float kBackWallZ = 4.5f;
    constexpr float kBackWallHeight = 4.0f;
    constexpr float kWallThickness = 0.25f;
    const Engine::Vector3 kSideWallPosition(4.2f, 0.6f, 1.0f);
    const Engine::Vector3 kSideWallScale(kWallThickness, 1.2f, 7.0f);
    /// @brief 床と壁の色（暗い石）。
    constexpr Engine::Vector4 kFloorColor(0.42f, 0.41f, 0.40f, 1.0f);
    constexpr Engine::Vector4 kWallColor(0.55f, 0.53f, 0.50f, 1.0f);
    /// @brief 影を落とす物（床に接する）。
    const Engine::Vector3 kBoxPosition(-1.3f, 0.45f, 0.3f);
    constexpr float kBoxSize = 0.9f;
    constexpr float kBoxYawDegrees = 25.0f;
    const Engine::Vector3 kColumnPosition(0.3f, 1.1f, 1.3f);
    constexpr float kColumnDiameter = 0.35f;
    constexpr float kColumnHeight = 2.2f;
    const Engine::Vector3 kSpherePosition(1.4f, 0.4f, -0.2f);
    constexpr float kSphereDiameter = 0.8f;
    /// @brief 低い柵（細い柱を並べる。影の縞が床に落ちる）。
    constexpr std::size_t kFencePostCount = 9;
    constexpr float kFenceStartX = -3.4f;
    constexpr float kFenceSpacing = 0.32f;
    constexpr float kFenceZ = -1.2f;
    constexpr float kFencePostWidth = 0.08f;
    constexpr float kFenceHeight = 0.9f;
    /// @brief 影を落とすスポット（左の手前の上から、箱と柱へ。暖かい色）。
    const Engine::Vector3 kSpotPosition(-3.6f, 3.4f, -2.6f);
    const Engine::Vector3 kSpotTarget(-0.6f, 0.0f, 0.9f);
    const Engine::Vector3 kSpotColor(1.0f, 0.86f, 0.66f);
    constexpr float kSpotIntensity = 12.0f;
    constexpr float kSpotRange = 12.0f;
    constexpr float kSpotAngleDegrees = 38.0f;
    constexpr float kSpotInnerAngleDegrees = 24.0f;
    /// @brief 影を落とす点光源（球の右の低い所。橙）。
    const Engine::Vector3 kPointPosition(2.6f, 0.9f, -0.9f);
    const Engine::Vector3 kPointColor(1.0f, 0.55f, 0.3f);
    constexpr float kPointIntensity = 6.0f;
    constexpr float kPointRange = 6.0f;
    /// @brief 模様のスポット（右の上から奥の壁へ。青み。影は落とさない）。
    const Engine::Vector3 kCookieSpotPosition(1.6f, 2.6f, 0.6f);
    const Engine::Vector3 kCookieSpotTarget(2.2f, 1.6f, kBackWallZ);
    const Engine::Vector3 kCookieSpotColor(0.7f, 0.82f, 1.0f);
    constexpr float kCookieSpotIntensity = 24.0f;
    constexpr float kCookieSpotRange = 8.0f;
    constexpr float kCookieSpotAngleDegrees = 30.0f;
    constexpr float kCookieSpotInnerAngleDegrees = 22.0f;
    /// @brief 光の模様の絵（9e5b の b④。Assets の中の自作の絵）。
    constexpr std::string_view kCookiePath = "Textures/CookieFlashlight.png";
    /// @brief 夕暮れの明かり（弱い月と環境光で、形と床が見える明るさ。月は影を落とさない（影 off の絵に月の影を残さない。床の影は点の光とスポットだけ））。
    const Engine::Vector3 kMoonDirection(0.3f, -1.0f, 0.4f);
    constexpr float kMoonIntensity = 0.35f;
    const Engine::Vector3 kAmbientColor(0.06f, 0.06f, 0.075f);
    /// @brief 背景（夜空の代わりの暗い青）。
    constexpr Engine::Vector4 kClearColor(0.01f, 0.012f, 0.025f, 1.0f);

    /// @brief position から target を向くスポットを作る（光の線は出さない）。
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
        light.SetDebugLinesEnabled(false);
        return light;
    }
} // namespace

DemoPunctualShadowScene::DemoPunctualShadowScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::PunctualShadow, context, L"点の光とスポットの影（光の模様）", L"1: 影 on ⇄ off　2: 模様 on ⇄ off") {}

void DemoPunctualShadowScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    GetCamera().SetClearColor(kClearColor);

    Engine::LightComponent& moon = CreateSun(kMoonDirection, kMoonIntensity);
    moon.SetAmbientColor(kAmbientColor);
    moon.SetShadowCastingEnabled(false);
    moon.SetDebugLinesEnabled(false);

    // 床と壁
    CreateMeshObject("Floor", meshes.m_plane, MakePbr(kFloorColor, 0.0f, 0.85f), Engine::Vector3::Zero(), Engine::Vector3(kFloorHalf * 2.0f, 1.0f, kFloorHalf * 2.0f));
    const auto wall = MakePbr(kWallColor, 0.0f, 0.8f);
    CreateMeshObject("BackWall", meshes.m_cube, wall, Engine::Vector3(0.0f, kBackWallHeight * 0.5f, kBackWallZ + kWallThickness * 0.5f),
        Engine::Vector3(kFloorHalf * 2.0f, kBackWallHeight, kWallThickness));
    CreateMeshObject("SideWall", meshes.m_cube, wall, kSideWallPosition, kSideWallScale);

    // 影を落とす物
    CreateMeshObject("Box", meshes.m_cube, MakePbr(Engine::Vector4(0.78f, 0.45f, 0.22f, 1.0f), 0.0f, 0.6f), kBoxPosition, Engine::Vector3(kBoxSize, kBoxSize, kBoxSize),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(kBoxYawDegrees)));
    CreateMeshObject("Column", meshes.m_cylinder, MakePbr(Engine::Vector4(0.78f, 0.77f, 0.72f, 1.0f), 0.0f, 0.6f), kColumnPosition,
        Engine::Vector3(kColumnDiameter, kColumnHeight, kColumnDiameter));
    CreateMeshObject("Sphere", meshes.m_sphere, MakePbr(Engine::Vector4(0.32f, 0.58f, 0.85f, 1.0f), 0.0f, 0.35f), kSpherePosition,
        Engine::Vector3(kSphereDiameter, kSphereDiameter, kSphereDiameter));
    const auto fence = MakePbr(Engine::Vector4(0.45f, 0.32f, 0.22f, 1.0f), 0.0f, 0.8f);
    for (std::size_t i = 0; i < kFencePostCount; ++i) {
        CreateMeshObject(std::format("FencePost{}", i), meshes.m_cube, fence,
            Engine::Vector3(kFenceStartX + kFenceSpacing * static_cast<float>(i), kFenceHeight * 0.5f, kFenceZ), Engine::Vector3(kFencePostWidth, kFenceHeight, kFencePostWidth));
    }

    // 光
    Engine::GameObject& spot = CreateObject("ShadowSpot");
    AddSpot(spot, kSpotPosition, kSpotTarget, kSpotColor, kSpotIntensity, kSpotRange, kSpotAngleDegrees, kSpotInnerAngleDegrees);
    m_spot = spot.GetHandle();

    Engine::GameObject& point = CreateObject("ShadowPoint");
    point.GetTransform().SetLocalPosition(kPointPosition);
    Engine::LightComponent& pointLight = point.AddComponent<Engine::LightComponent>();
    pointLight.SetType(Engine::LightType::Point);
    pointLight.SetColor(kPointColor);
    pointLight.SetIntensity(kPointIntensity);
    pointLight.SetRange(kPointRange);
    pointLight.SetDebugLinesEnabled(false);
    m_point = point.GetHandle();

    Engine::GameObject& cookieSpot = CreateObject("CookieSpot");
    AddSpot(cookieSpot, kCookieSpotPosition, kCookieSpotTarget, kCookieSpotColor, kCookieSpotIntensity, kCookieSpotRange, kCookieSpotAngleDegrees,
        kCookieSpotInnerAngleDegrees);
    m_cookieSpot = cookieSpot.GetHandle();
    m_cookie = GetServices().GetAssetManager().LoadTexture(kCookiePath); // 読めない理由は AssetManager が Error で出す

    // カメラ: 全体（影の on と off を比べる）、奥の壁の模様の寄り
    SetCameraPoses({
        { Engine::Vector3(-0.4f, 2.6f, -7.2f), Engine::Vector3(0.0f, 0.7f, 1.0f), 50.0f },
        { Engine::Vector3(2.4f, 1.5f, 0.2f), Engine::Vector3(2.2f, 1.6f, kBackWallZ), 55.0f }, // 柱（x 0.3）が入らない右の手前から
    });
    ApplyState();
}

void DemoPunctualShadowScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isShadowOn = !m_isShadowOn;
        break;
    case 1:
        m_isCookieOn = !m_isCookieOn;
        break;
    default:
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"影: {}　模様: {}", OnOff(m_isShadowOn), OnOff(m_isCookieOn)));
}

void DemoPunctualShadowScene::ApplyState() {
    for (const Engine::GameObjectHandle& handle : { m_spot, m_point }) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->GetComponent<Engine::LightComponent>().SetPunctualShadowEnabled(m_isShadowOn);
        }
    }
    if (Engine::GameObject* object = Resolve(m_cookieSpot)) {
        object->GetComponent<Engine::LightComponent>().SetCookie(m_isCookieOn ? m_cookie : nullptr);
    }
}
