#include "Game/Scenes/Demo/DemoFireScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <vector>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/FireVolumeComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSakuraAssets.h"

namespace {
    /// @brief たき火の真ん中（原点）。
    const Engine::Vector3 kFirePosition(0.0f, 0.0f, 0.0f);
    /// @brief 地面の 1 辺（m）と、土の絵 1 枚の大きさ（m）。
    constexpr float kGroundSize = 400.0f;
    constexpr float kDirtTileSize = 3.4f;
    /// @brief 薪 1 本の形（桜とたき火の Scene と同じ値。角度はたき火の真ん中から見た向き、傾きは立てた向きから倒す角度）。
    struct LogShape {
        float m_angleDegrees;
        float m_offset;
        float m_height;
        float m_tiltDegrees;
        float m_length;
        float m_radius;
    };
    constexpr std::array<LogShape, 9> kLogs = { {
        { 14.0f, 0.27f, 0.17f, 62.0f, 0.92f, 0.075f },
        { 83.0f, 0.29f, 0.16f, 65.0f, 0.86f, 0.068f },
        { 160.0f, 0.26f, 0.18f, 60.0f, 0.95f, 0.080f },
        { 228.0f, 0.28f, 0.17f, 64.0f, 0.84f, 0.065f },
        { 301.0f, 0.27f, 0.16f, 61.0f, 0.90f, 0.072f },
        { 40.0f, 0.08f, 0.31f, 80.0f, 0.66f, 0.042f },
        { 125.0f, 0.10f, 0.29f, 78.0f, 0.58f, 0.038f },
        { 205.0f, 0.06f, 0.33f, 82.0f, 0.62f, 0.045f },
        { 275.0f, 0.11f, 0.30f, 79.0f, 0.55f, 0.035f },
    } };
    /// @brief たき火の明かり（桜とたき火の Scene と同じ値）。
    const Engine::Vector3 kFireLightColor(1.0f, 0.52f, 0.22f);
    constexpr float kFireLightIntensity = 2.6f;
    constexpr float kFireLightRange = 8.0f;
    constexpr float kFireHeatFollowRate = 0.6f;
    constexpr float kFireHeatResponse = 0.8f;
    constexpr float kFireLightMinHeight = 0.25f;
    constexpr float kFireLightMaxHeight = 1.0f;
    /// @brief 炎の明るさ（夜）と、夕方に掛ける倍率。煙が受ける空の明るさ。
    constexpr float kNightFireBrightness = 32.0f;
    constexpr float kDuskFireBrightnessScale = 2.2f;
    const Engine::Vector3 kSmokeColor(0.32f, 0.31f, 0.30f);
    constexpr float kNightSmokeLight = 0.08f;
    constexpr float kDuskSmokeLight = 0.35f;
    /// @brief キー 2 の風の速さ（m/秒。+X の向き）。
    constexpr std::array<float, 3> kWindSpeeds = { 0.0f, 0.5f, 1.3f };
    constexpr std::array<const wchar_t*, 3> kWindNames = { L"なし", L"弱い", L"強い" };
    /// @brief 夜の月明かり（青い弱い平行光源）と、夕方の太陽（高さと方角は度）。
    constexpr float kMoonElevation = 32.0f;
    constexpr float kMoonAzimuth = 20.0f;
    constexpr float kMoonLightIntensity = 0.05f;
    const Engine::Vector3 kMoonLightColor(0.62f, 0.72f, 1.0f);
    constexpr float kDuskSunElevation = 4.0f;
    constexpr float kDuskSunAzimuth = 300.0f;
    constexpr float kDuskSunIntensity = 1.1f;
    const Engine::Vector3 kDuskSunColor(1.0f, 0.55f, 0.30f);
} // namespace

DemoFireScene::DemoFireScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Fire, context, L"体積の火（夜のたき火と、照らされる周り）", L"1: 火 off ⇄ on、2: 風（なし・弱い・強い）、3: 夜 ⇄ 夕方") {}

void DemoFireScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    const std::shared_ptr<const PhotoSakuraAssets> sakura = GetKit().m_loadSakuraAssets ? GetKit().m_loadSakuraAssets() : nullptr;

    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kMoonElevation, kMoonAzimuth), kMoonLightIntensity);
    sun.SetShadowDistance(20.0f);
    m_sun = sun.GetGameObject().GetHandle();
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetEnvironmentLightingEnabled(true);
    sky.SetMoonEnabled(true);
    sky.SetMoonElevation(kMoonElevation);
    sky.SetMoonAzimuth(kMoonAzimuth);

    // 地面（土の絵を三平面で敷く）
    auto groundMaterial = MakePbr(Engine::Vector4(0.62f, 0.52f, 0.44f, 1.0f), 0.0f, 0.95f);
    if (sakura != nullptr) {
        groundMaterial->SetBaseColorTexture(sakura->m_dirtSurface.m_baseColor);
        groundMaterial->SetNormalTexture(sakura->m_dirtSurface.m_normal);
        groundMaterial->SetTriplanar(kDirtTileSize);
    }
    CreateMeshObject("Ground", meshes.m_plane, std::move(groundMaterial), Engine::Vector3::Zero(), Engine::Vector3(kGroundSize, 1.0f, kGroundSize));

    // 周りの物（火に照らされる）: 樹皮の材質の切り株・腰掛けの丸太・木の幹と、石
    auto barkMaterial = MakePbr(Engine::Vector4(0.9f, 0.85f, 0.8f, 1.0f), 0.0f, 0.9f);
    if (sakura != nullptr) {
        barkMaterial->SetBaseColorTexture(sakura->m_barkSurface.m_baseColor);
        barkMaterial->SetNormalTexture(sakura->m_barkSurface.m_normal);
    }
    else {
        barkMaterial->SetBaseColor(Engine::Vector4(0.36f, 0.26f, 0.18f, 1.0f));
    }
    CreateMeshObject("Stump", meshes.m_cylinder, barkMaterial, Engine::Vector3(1.7f, 0.22f, 0.9f), Engine::Vector3(0.62f, 0.44f, 0.62f));
    CreateMeshObject("BenchLog", meshes.m_cylinder, barkMaterial, Engine::Vector3(-1.5f, 0.2f, 1.2f), Engine::Vector3(0.4f, 2.2f, 0.4f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), 0.5f) * Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::kPi * 0.5f));
    constexpr std::array<std::array<float, 3>, 7> kTrees = { { { -3.6f, 3.8f, 0.42f }, { 2.9f, 4.6f, 0.5f }, { 5.2f, 1.2f, 0.36f }, { -5.8f, -0.6f, 0.46f },
        { 0.4f, 6.4f, 0.55f }, { -2.2f, 7.8f, 0.4f }, { 6.6f, 6.0f, 0.48f } } };
    for (std::size_t i = 0; i < kTrees.size(); ++i) {
        const auto& tree = kTrees[i];
        CreateMeshObject(std::format("Trunk{}", i), meshes.m_cylinder, barkMaterial, Engine::Vector3(tree[0], 5.0f, tree[1]), Engine::Vector3(tree[2], 10.0f, tree[2]));
    }
    const std::vector<std::shared_ptr<Engine::Mesh>> rockMeshes = [&] {
        std::vector<std::shared_ptr<Engine::Mesh>> result;
        if (sakura != nullptr) {
            for (const auto& lods : sakura->m_rocks.m_variants) {
                result.push_back(lods[0]);
            }
        }
        return result;
    }();
    const auto rockMaterial = MakePbr(Engine::Vector4(0.55f, 0.53f, 0.5f, 1.0f), 0.0f, 0.9f);
    constexpr std::array<std::array<float, 4>, 5> kRocks = { { { 2.4f, -1.6f, 2.6f, 0.4f }, { -2.6f, -1.2f, 3.2f, 1.7f }, { 3.6f, 2.6f, 2.0f, 2.9f },
        { -1.0f, 2.8f, 1.6f, 4.0f }, { 1.1f, -2.6f, 1.4f, 5.1f } } };
    for (std::size_t i = 0; i < kRocks.size(); ++i) {
        const auto& rock = kRocks[i];
        const bool hasMesh = !rockMeshes.empty();
        CreateMeshObject(std::format("Rock{}", i), hasMesh ? rockMeshes[i % rockMeshes.size()] : meshes.m_sphere, rockMaterial, Engine::Vector3(rock[0], 0.05f, rock[1]),
            hasMesh ? Engine::Vector3(rock[2], rock[2], rock[2]) : Engine::Vector3(0.5f, 0.3f, 0.4f) * rock[2], Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), rock[3]));
    }

    // たき火（桜とたき火の Scene と同じ形）: 石の輪、灰と熾き、薪 9 本
    constexpr int kStoneCount = 10;
    constexpr float kStoneRingRadius = 0.62f;
    for (int i = 0; i < kStoneCount; ++i) {
        const float angle = Engine::Math::kPi * 2.0f * static_cast<float>(i) / static_cast<float>(kStoneCount);
        const float stoneScale = 0.72f + 0.1f * static_cast<float>((i * 3) % 4);
        const bool hasMesh = !rockMeshes.empty();
        CreateMeshObject(std::format("Stone{}", i), hasMesh ? rockMeshes[static_cast<std::size_t>(i) % rockMeshes.size()] : meshes.m_sphere, rockMaterial,
            kFirePosition + Engine::Vector3(std::cos(angle) * kStoneRingRadius, 0.07f, std::sin(angle) * kStoneRingRadius),
            hasMesh ? Engine::Vector3(stoneScale, stoneScale, stoneScale) : Engine::Vector3(0.26f, 0.17f, 0.22f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), -angle * 1.7f));
    }
    const bool hasFireTextures = sakura != nullptr && sakura->m_fireTextures.m_emberEmissive != nullptr;
    CreateMeshObject("Ash", meshes.m_sphere, MakePbr(Engine::Vector4(0.40f, 0.38f, 0.36f, 1.0f), 0.0f, 0.95f), kFirePosition, Engine::Vector3(1.15f, 0.08f, 1.15f));
    auto emberMaterial = MakePbr(hasFireTextures ? Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f) : Engine::Vector4(0.06f, 0.03f, 0.02f, 1.0f), 0.0f, 0.9f);
    emberMaterial->SetEmissiveColor(Engine::Vector3(1.0f, 0.32f, 0.06f));
    emberMaterial->SetEmissionStrength(hasFireTextures ? 2.4f : 1.1f);
    if (hasFireTextures) {
        emberMaterial->SetBaseColorTexture(sakura->m_fireTextures.m_emberBaseColor);
        emberMaterial->SetEmissiveTexture(sakura->m_fireTextures.m_emberEmissive);
    }
    m_embers = CreateMeshObject("Embers", meshes.m_sphere, std::move(emberMaterial), kFirePosition + Engine::Vector3(0.0f, 0.03f, 0.0f), Engine::Vector3(0.78f, 0.12f, 0.78f))
                   .GetHandle();
    m_logMaterial = MakePbr(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f), 0.0f, 0.85f);
    if (hasFireTextures) {
        m_logMaterial->SetBaseColorTexture(sakura->m_fireTextures.m_charBaseColor);
        m_logMaterial->SetEmissiveTexture(sakura->m_fireTextures.m_charEmissive);
        m_logMaterial->SetEmissiveColor(Engine::Vector3(1.0f, 0.28f, 0.05f));
        m_logEmission = 3.0f;
    }
    else {
        m_logMaterial->SetBaseColor(Engine::Vector4(0.30f, 0.20f, 0.12f, 1.0f));
    }
    Engine::FireVolumeSettings fireSettings;
    const Engine::Vector3 fireBoxMin = kFirePosition - Engine::Vector3(static_cast<float>(Engine::kFireVolumeGridX) * Engine::kFireVolumeCellSize * 0.5f, 0.0f,
                                                           static_cast<float>(Engine::kFireVolumeGridZ) * Engine::kFireVolumeCellSize * 0.5f);
    for (std::size_t i = 0; i < kLogs.size(); ++i) {
        const LogShape& shape = kLogs[i];
        const float angle = Engine::Math::ToRadians(shape.m_angleDegrees);
        const Engine::Vector3 outward(std::cos(angle), 0.0f, std::sin(angle));
        const Engine::Vector3 axis = outward.Cross(Engine::Vector3::Up());
        const Engine::Quaternion rotation = Engine::Quaternion::FromAxisAngle(axis, Engine::Math::ToRadians(shape.m_tiltDegrees));
        const Engine::Vector3 center = kFirePosition + outward * shape.m_offset + Engine::Vector3(0.0f, shape.m_height, 0.0f);
        CreateMeshObject(std::format("Log{}", i), meshes.m_cylinder, m_logMaterial, center, Engine::Vector3(shape.m_radius * 2.0f, shape.m_length, shape.m_radius * 2.0f), rotation);
        const Engine::Vector3 halfAxis = rotation.Rotate(Engine::Vector3::Up()) * (shape.m_length * 0.5f);
        Engine::FireVolumeLog& log = fireSettings.m_logs[i];
        log.m_start = center - halfAxis - fireBoxMin;
        log.m_end = center + halfAxis - fireBoxMin;
        log.m_radius = shape.m_radius;
    }
    fireSettings.m_logCount = static_cast<std::uint32_t>(kLogs.size());
    Engine::GameObject& fireVolume = CreateObject("FireVolume");
    fireVolume.GetTransform().SetLocalPosition(kFirePosition);
    fireVolume.AddComponent<Engine::FireVolumeComponent>().SetSettings(fireSettings);
    m_fireVolume = fireVolume.GetHandle();

    Engine::GameObject& fireLight = CreateObject("FireLight");
    fireLight.GetTransform().SetLocalPosition(kFirePosition + Engine::Vector3(0.0f, 0.55f, 0.0f));
    Engine::LightComponent& light = fireLight.AddComponent<Engine::LightComponent>();
    light.SetType(Engine::LightType::Point);
    light.SetColor(kFireLightColor);
    light.SetIntensity(kFireLightIntensity);
    light.SetRange(kFireLightRange);
    m_fireLight = fireLight.GetHandle();

    // カメラの置き場所: 1 はたき火と周りを斜めから、2 は炎に寄る、3 は低く引いて木々と空を入れる
    SetCameraPoses({
        { Engine::Vector3(-3.2f, 1.6f, -4.2f), Engine::Vector3(0.4f, 0.6f, 0.8f), 55.0f },
        { Engine::Vector3(-1.3f, 0.8f, -1.6f), Engine::Vector3(0.0f, 0.55f, 0.0f), 45.0f },
        { Engine::Vector3(2.0f, 0.9f, -8.5f), Engine::Vector3(0.0f, 1.8f, 2.0f), 60.0f },
    });
    ApplyState();
}

void DemoFireScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isFireOn = !m_isFireOn;
        break;
    case 1:
        m_windLevel = (m_windLevel + 1) % kWindSpeeds.size();
        break;
    case 2:
        m_isDusk = !m_isDusk;
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoFireScene::ApplyState() {
    // 空と光: 夜は月（月明かりの弱い青い平行光源）、夕方は低い太陽
    if (Engine::GameObject* sunObject = Resolve(m_sun)) {
        Engine::LightComponent& sun = sunObject->GetComponent<Engine::LightComponent>();
        const float elevation = m_isDusk ? kDuskSunElevation : -20.0f;
        const float azimuth = m_isDusk ? kDuskSunAzimuth : kMoonAzimuth;
        sunObject->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(ComputeSunlightDirection(elevation, azimuth), Engine::Vector3::Up()));
        sun.SetColor(m_isDusk ? kDuskSunColor : kMoonLightColor);
        sun.SetIntensity(m_isDusk ? kDuskSunIntensity : kMoonLightIntensity);
        // 夜の月明かりは、空の太陽の向き（地平線の下）と別の向きから当てる: 光の向きは月の側へ戻す
        if (!m_isDusk) {
            sunObject->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(ComputeSunlightDirection(kMoonElevation, kMoonAzimuth), Engine::Vector3::Up()));
        }
    }
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetSunDirectionOverrideEnabled(true);
    sky.SetSunElevation(m_isDusk ? kDuskSunElevation : -20.0f);
    sky.SetSunAzimuth(m_isDusk ? kDuskSunAzimuth : kMoonAzimuth + 180.0f);
    sky.SetMoonEnabled(!m_isDusk);

    // 火
    if (Engine::GameObject* fire = Resolve(m_fireVolume)) {
        fire->SetActive(m_isFireOn);
        Engine::FireVolumeComponent& component = fire->GetComponent<Engine::FireVolumeComponent>();
        Engine::FireVolumeSettings settings = component.GetSettings();
        settings.m_wind = Engine::Vector3(kWindSpeeds[m_windLevel], 0.0f, 0.0f);
        component.SetSettings(settings);
        Engine::FireVolumeRenderSettings render = component.GetRenderSettings();
        render.m_brightness = kNightFireBrightness * (m_isDusk ? kDuskFireBrightnessScale : 1.0f);
        render.m_smokeColor = kSmokeColor * (m_isDusk ? kDuskSmokeLight : kNightSmokeLight);
        component.SetRenderSettings(render);
    }
    if (Engine::GameObject* fireLight = Resolve(m_fireLight)) {
        fireLight->SetActive(m_isFireOn);
    }
    if (Engine::GameObject* embers = Resolve(m_embers)) {
        embers->SetActive(m_isFireOn);
    }
    if (m_logMaterial != nullptr) {
        m_logMaterial->SetEmissionStrength(m_isFireOn ? m_logEmission : 0.0f);
    }
    ShowStatus(std::format(L"火: {}　風: {}　時間: {}", OnOff(m_isFireOn), kWindNames[m_windLevel], m_isDusk ? L"夕方" : L"夜"));
}

void DemoFireScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // たき火の明かり（桜とたき火の Scene と同じ形）: 体積の火が読み戻した熱の合計で強さを、熱の中心で高さを決める
    Engine::GameObject* const fireLight = Resolve(m_fireLight);
    const Engine::GameObject* const fire = Resolve(m_fireVolume);
    if (fireLight == nullptr || fire == nullptr || !m_isFireOn) {
        return;
    }
    const Engine::FireVolumeHeatStats& heat = fire->GetComponent<Engine::FireVolumeComponent>().GetHeatStats();
    if (!heat.m_isValid || heat.m_total <= 0.0f) {
        return;
    }
    m_heatAverage = m_heatAverage > 0.0f ? m_heatAverage + (heat.m_total - m_heatAverage) * std::min(deltaTime * kFireHeatFollowRate, 1.0f) : heat.m_total;
    const float ratio = std::clamp(heat.m_total / m_heatAverage, 0.4f, 2.0f);
    fireLight->GetComponent<Engine::LightComponent>().SetIntensity(kFireLightIntensity * std::pow(ratio, kFireHeatResponse));
    const Engine::Vector3 boxMin = kFirePosition - Engine::Vector3(static_cast<float>(Engine::kFireVolumeGridX) * Engine::kFireVolumeCellSize * 0.5f, 0.0f,
                                                       static_cast<float>(Engine::kFireVolumeGridZ) * Engine::kFireVolumeCellSize * 0.5f);
    const Engine::Vector3 center = boxMin + heat.m_center;
    fireLight->GetTransform().SetLocalPosition(Engine::Vector3(center.x, std::clamp(center.y, kFireLightMinHeight, kFireLightMaxHeight), center.z));
}
