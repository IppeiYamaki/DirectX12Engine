#include "Game/Scenes/Demo/DemoSkyScene.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Terrain/TerrainLayers.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/TerrainComponent.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSakuraAssets.h"

namespace {
    /// @brief 太陽（桜とたき火の Scene に近い値）と夜の月（高さと方角は度。方角 0 が奥（+Z））。
    constexpr float kSunSize = 0.012f;
    constexpr float kSunSizeConvergence = 9.0f;
    constexpr float kHazeDistanceScale = 12.0f;
    struct TimeOfDay final {
        const wchar_t* m_name;
        float m_elevation;
        float m_azimuth;
        float m_intensity;
        Engine::Vector3 m_color;
    };
    constexpr std::array<TimeOfDay, 3> kTimes = { {
        { L"昼", 34.0f, 330.0f, 3.0f, Engine::Vector3(1.0f, 0.97f, 0.92f) },
        { L"夕方", 3.5f, 300.0f, 1.6f, Engine::Vector3(1.0f, 0.55f, 0.30f) },
        { L"夜", -18.0f, 120.0f, 0.0f, Engine::Vector3(1.0f, 1.0f, 1.0f) },
    } };
    constexpr float kMoonElevation = 32.0f;
    constexpr float kMoonAzimuth = 15.0f;
    constexpr float kMoonLightIntensity = 0.06f;
    const Engine::Vector3 kMoonLightColor(0.62f, 0.72f, 1.0f);
    /// @brief キー 2 の雲の量。
    constexpr std::array<float, 3> kCloudCoverages = { 0.0f, 0.4f, 0.78f };
    constexpr std::array<const wchar_t*, 3> kCloudNames = { L"なし", L"薄い", L"厚い" };
    /// @brief キー 5 の雲の描き方と、その中の積乱雲の番号・厚み（km。2D と積雲は SkyComponent の既定の厚み）。
    constexpr std::array<const wchar_t*, 3> kCloudTypes = { L"2D", L"積雲", L"積乱雲" };
    constexpr std::size_t kStormCloudType = 2;
    constexpr float kStormCloudLayerDepth = 7.5f;
} // namespace

DemoSkyScene::DemoSkyScene(const PhotoContext& context)
    : DemoLandscapeScene(PhotoSceneId::Sky, context, L"大気の空（昼・夕方・夜、雲と雲の影、霞）", L"1: 時間（昼・夕方・夜）、2: 雲（なし・薄い・厚い）、3: 霞 off ⇄ on、4: 雲の影 off ⇄ on、5: 雲 2D → 積雲 → 積乱雲（内蔵の GPU では、いつも 2D）") {}

void DemoSkyScene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kTimes[0].m_elevation, kTimes[0].m_azimuth), kTimes[0].m_intensity);
    sun.SetShadowDistance(60.0f);
    m_sun = sun.GetGameObject().GetHandle();
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetEnvironmentLightingEnabled(true);
    sky.SetSunSize(kSunSize);
    sky.SetSunSizeConvergence(kSunSizeConvergence);
    sky.SetMoonElevation(kMoonElevation);
    sky.SetMoonAzimuth(kMoonAzimuth);

    CreateLandscape();

    // カメラの置き場所: 1 は草地から山並みと空を見る（空を広く）、2 は低く見上げて雲を入れる、3 は高い所から谷と雲の影を見下ろす、
    // 4 は 1 と同じ所から反対の向きに、昼の順光で積乱雲を見る
    SetCameraPoses({
        { Engine::Vector3(-1.2f, 2.2f, -15.0f), Engine::Vector3(0.0f, 9.0f, 30.0f), 62.0f },
        { Engine::Vector3(4.0f, 1.2f, -8.0f), Engine::Vector3(-6.0f, 30.0f, 40.0f), 70.0f },
        { Engine::Vector3(30.0f, 42.0f, -60.0f), Engine::Vector3(0.0f, 0.0f, 120.0f), 60.0f },
        { Engine::Vector3(-1.2f, 2.2f, -15.0f), Engine::Vector3(2.7f, 16.0f, -59.8f), 62.0f },
    });
    ApplyState();
}

void DemoSkyScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_timeIndex = (m_timeIndex + 1) % kTimes.size();
        break;
    case 1:
        m_cloudIndex = (m_cloudIndex + 1) % kCloudCoverages.size();
        break;
    case 2:
        m_isHazeOn = !m_isHazeOn;
        break;
    case 3:
        m_isCloudShadowOn = !m_isCloudShadowOn;
        break;
    case 4:
        m_cloudType = (m_cloudType + 1) % kCloudTypes.size();
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoSkyScene::ApplyState() {
    const TimeOfDay& time = kTimes[m_timeIndex];
    const bool isNight = time.m_elevation < 0.0f;
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    if (Engine::GameObject* sunObject = Resolve(m_sun)) {
        // 夜の光は月明かり（月の側から当てる弱い青い光）。空の太陽の向きは、光と別に、地平線の下に置く
        const float elevation = isNight ? kMoonElevation : time.m_elevation;
        const float azimuth = isNight ? kMoonAzimuth : time.m_azimuth;
        sunObject->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(ComputeSunlightDirection(elevation, azimuth), Engine::Vector3::Up()));
        Engine::LightComponent& sun = sunObject->GetComponent<Engine::LightComponent>();
        sun.SetColor(isNight ? kMoonLightColor : time.m_color);
        sun.SetIntensity(isNight ? kMoonLightIntensity : time.m_intensity);
    }
    sky.SetSunDirectionOverrideEnabled(true);
    sky.SetSunElevation(time.m_elevation);
    sky.SetSunAzimuth(time.m_azimuth);
    sky.SetMoonEnabled(isNight);
    sky.SetCloudCoverage(kCloudCoverages[m_cloudIndex]);
    sky.SetVolumetricCloudsEnabled(m_cloudType != 0);
    sky.SetStormCloudEnabled(m_cloudType == kStormCloudType);
    sky.SetCloudLayerDepth(m_cloudType == kStormCloudType ? kStormCloudLayerDepth : Engine::SkyComponent::kDefaultCloudLayerDepth);
    sky.SetCloudShadowStrength(m_isCloudShadowOn ? Engine::SkyComponent::kDefaultCloudShadowStrength : 0.0f);
    sky.SetHazeDistanceScale(m_isHazeOn ? kHazeDistanceScale : 0.0f);
    ShowStatus(std::format(L"時間: {}　雲: {}（{}）　霞: {}　雲の影: {}", time.m_name, kCloudNames[m_cloudIndex], kCloudTypes[m_cloudType], OnOff(m_isHazeOn), OnOff(m_isCloudShadowOn)));
}
