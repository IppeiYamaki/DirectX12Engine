#include "Game/Scenes/Demo/DemoWeatherScene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/Wetness.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/WeatherSystem.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSakuraAssets.h"

namespace {
    /// @brief 天気ごとの値（雨・雪の強さ、霧の濃さ（1/m）、雲の量、太陽の強さ）。
    struct WeatherPreset final {
        const wchar_t* m_name;
        float m_rain;
        float m_snow;
        float m_fog;
        float m_clouds;
        float m_sunIntensity;
        bool m_isThunder;
    };
    constexpr std::array<WeatherPreset, 5> kPresets = { {
        { L"晴れ", 0.0f, 0.0f, 0.0f, 0.3f, 3.0f, false },
        { L"雨", 1.0f, 0.0f, 0.004f, 0.85f, 0.9f, false },
        { L"雪", 0.0f, 1.0f, 0.006f, 0.85f, 1.1f, false },
        { L"霧", 0.0f, 0.0f, 0.06f, 0.6f, 1.4f, false },
        { L"雷", 1.0f, 0.0f, 0.006f, 0.95f, 0.35f, true },
    } };
    /// @brief 太陽（高さと方角は度）、霞の距離の倍率、霧の基準の高さ（m）と上への落ち方（1/m）。
    constexpr float kSunElevation = 30.0f;
    constexpr float kSunAzimuth = 330.0f;
    constexpr float kHazeDistanceScale = 12.0f;
    constexpr float kFogBaseHeight = 0.0f;
    constexpr float kFogHeightFalloff = 0.08f;
    /// @brief 強い風（m/秒。+X の向き）と、雷を落とす間（秒）と所（カメラの奥の地面）。
    constexpr float kStrongWind = 9.0f;
    constexpr float kLightningInterval = 4.0f;
    const Engine::Vector3 kLightningGround(-4.0f, 0.0f, 110.0f);
} // namespace

DemoWeatherScene::DemoWeatherScene(const PhotoContext& context)
    : DemoLandscapeScene(PhotoSceneId::Weather, context, L"天気（晴れ・雨・雪・霧・雷）", L"1: 天気（晴れ → 雨 → 雪 → 霧 → 雷）、2: 風（なし ⇄ 強い）、3: 雷をすぐ落とす（雷のとき）、4: 稲妻を止める ⇄ 戻す（雷のとき）") {}

void DemoWeatherScene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kSunElevation, kSunAzimuth), kPresets[0].m_sunIntensity);
    sun.SetShadowDistance(40.0f);
    m_sun = sun.GetGameObject().GetHandle();
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetEnvironmentLightingEnabled(true);
    sky.SetSunSize(0.012f);
    sky.SetSunSizeConvergence(9.0f);
    sky.SetHazeDistanceScale(kHazeDistanceScale);
    CreateLandscape();

    // 小屋（木の壁と、2 枚の板の屋根）と、石と木の幹。どれも雨で濡れる
    const PhotoMeshes& meshes = GetKit().m_meshes;
    const auto addWet = [](Engine::GameObject& object) { object.AddComponent<Engine::Wetness>().SetFlowEnabled(true); };
    const auto wallMaterial = MakePbr(Engine::Vector4(0.55f, 0.40f, 0.27f, 1.0f), 0.0f, 0.8f);
    const auto roofMaterial = MakePbr(Engine::Vector4(0.30f, 0.26f, 0.24f, 1.0f), 0.0f, 0.7f);
    const Engine::Vector3 hutPosition(-3.0f, 0.0f, 4.0f);
    addWet(CreateMeshObject("HutBody", meshes.m_cube, wallMaterial, hutPosition + Engine::Vector3(0.0f, 1.1f, 0.0f), Engine::Vector3(3.2f, 2.2f, 2.6f)));
    for (int side = 0; side < 2; ++side) {
        const float sign = side == 0 ? 1.0f : -1.0f;
        addWet(CreateMeshObject(std::format("HutRoof{}", side), meshes.m_cube, roofMaterial, hutPosition + Engine::Vector3(0.0f, 2.75f, sign * 0.72f),
            Engine::Vector3(3.6f, 0.08f, 1.75f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), sign * 0.62f)));
    }
    const auto rockMaterial = MakePbr(Engine::Vector4(0.55f, 0.53f, 0.5f, 1.0f), 0.0f, 0.85f);
    addWet(CreateMeshObject("RockA", meshes.m_sphere, rockMaterial, Engine::Vector3(1.6f, 0.2f, 1.0f), Engine::Vector3(1.0f, 0.55f, 0.8f)));
    addWet(CreateMeshObject("RockB", meshes.m_sphere, rockMaterial, Engine::Vector3(2.5f, 0.12f, 2.1f), Engine::Vector3(0.6f, 0.35f, 0.5f)));
    // 木: 桜とたき火の Scene の森と同じ手続きの木（レーン N の生成器。コナラ 3 種とスギ 3 種）を、近くに 1 本ずつの Mesh で置く。材料が無ければ球と円柱の仮の木
    constexpr std::array<std::array<float, 5>, 5> kTrees = { { // x、z、大きさ、向き（ラジアン）、変種
        { 5.5f, 8.0f, 0.75f, 0.3f, 0.0f }, { 9.0f, 3.0f, 0.62f, 1.9f, 1.0f }, { -8.5f, 9.5f, 0.85f, 4.1f, 3.0f }, { -11.0f, 3.5f, 0.7f, 2.6f, 4.0f },
        { 2.0f, 14.0f, 0.9f, 5.2f, 2.0f } } };
    const std::shared_ptr<const PhotoSakuraAssets>& landscape = GetLandscapeAssets();
    if (landscape != nullptr && !landscape->m_forestBark.m_variants.empty() && landscape->m_forestBark.m_variants.size() == landscape->m_forestLeaves.m_variants.size()) {
        const auto barkMaterial = MakePbr(Engine::Vector4(0.20f, 0.15f, 0.11f, 1.0f), 0.0f, 0.9f);
        auto leafMaterial = MakePbr(Engine::Vector4(0.62f, 0.78f, 0.55f, 1.0f), 0.0f, 0.75f);
        leafMaterial->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture("Textures/PhotoLeaf.png"));
        leafMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
        leafMaterial->SetDoubleSided(true);
        for (std::size_t i = 0; i < kTrees.size(); ++i) {
            const auto& tree = kTrees[i];
            const std::size_t variant = static_cast<std::size_t>(tree[4]) % landscape->m_forestBark.m_variants.size();
            const Engine::Vector3 position(tree[0], 0.0f, tree[1]);
            const Engine::Vector3 scale(tree[2], tree[2], tree[2]);
            const Engine::Quaternion rotation = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), tree[3]);
            addWet(CreateMeshObject(std::format("TreeBark{}", i), landscape->m_forestBark.m_variants[variant][0], barkMaterial, position, scale, rotation));
            CreateMeshObject(std::format("TreeLeaves{}", i), landscape->m_forestLeaves.m_variants[variant][0], leafMaterial, position, scale, rotation);
        }
    }
    else {
        const auto trunkMaterial = MakePbr(Engine::Vector4(0.36f, 0.27f, 0.19f, 1.0f), 0.0f, 0.9f);
        const auto leafMaterial = MakePbr(Engine::Vector4(0.22f, 0.38f, 0.14f, 1.0f), 0.0f, 0.8f);
        for (std::size_t i = 0; i < kTrees.size(); ++i) {
            const auto& tree = kTrees[i];
            addWet(CreateMeshObject(std::format("TreeTrunk{}", i), meshes.m_cylinder, trunkMaterial, Engine::Vector3(tree[0], 2.0f, tree[1]), Engine::Vector3(0.3f, 4.0f, 0.3f)));
            CreateMeshObject(std::format("TreeCrown{}", i), meshes.m_sphere, leafMaterial, Engine::Vector3(tree[0], 4.6f, tree[1]), Engine::Vector3(2.6f, 3.0f, 2.6f));
        }
    }

    // カメラの置き場所: 1 は小屋と石と遠い山（雨と雪の筋が見える高さ）、2 は小屋の軒に寄る（濡れと水しぶき）、3 は引いて空と雷を入れる
    SetCameraPoses({
        { Engine::Vector3(2.0f, 1.7f, -6.0f), Engine::Vector3(-1.5f, 1.8f, 4.0f), 60.0f },
        { Engine::Vector3(-0.8f, 1.6f, 0.6f), Engine::Vector3(-3.0f, 1.8f, 4.0f), 55.0f },
        { Engine::Vector3(6.0f, 3.0f, -16.0f), Engine::Vector3(-6.0f, 10.0f, 40.0f), 65.0f },
    });
    ApplyState();
}

void DemoWeatherScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_weatherIndex = (m_weatherIndex + 1) % kPresets.size();
        m_lightningTimer = 0.5f;
        m_isLightningHeld = false;
        break;
    case 1:
        m_isWindy = !m_isWindy;
        break;
    case 2:
        if (kPresets[m_weatherIndex].m_isThunder) {
            TriggerLightning();
        }
        return;
    case 3:
        if (kPresets[m_weatherIndex].m_isThunder) {
            m_isLightningHeld = !m_isLightningHeld;
            if (m_isLightningHeld) {
                TriggerLightning();
            }
        }
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoWeatherScene::ApplyState() {
    const WeatherPreset& preset = kPresets[m_weatherIndex];
    Engine::WeatherSystem& weather = GetWeather();
    weather.SetRainIntensity(preset.m_rain);
    weather.SetSnowIntensity(preset.m_snow);
    weather.SetFogDensity(preset.m_fog);
    weather.SetFogBaseHeight(kFogBaseHeight);
    weather.SetFogHeightFalloff(kFogHeightFalloff);
    weather.SetWind(Engine::Vector3(1.0f, 0.0f, 0.3f), m_isWindy ? kStrongWind : 0.0f);
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetCloudCoverage(preset.m_clouds);
    // 雷の空（雲 0.95）は HDR で真っ白になり、加算で足す稲妻の帯が見えないので、雷のときだけ空の露出を下げる（場面も雷雨らしく暗くなる）
    sky.SetExposure(Engine::SkyComponent::kDefaultExposure * (preset.m_isThunder ? 0.25f : 1.0f));
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        sun->GetComponent<Engine::LightComponent>().SetIntensity(preset.m_sunIntensity);
    }
    ShowStatus(std::format(L"天気: {}　風: {}　稲妻: {}", preset.m_name, m_isWindy ? L"強い" : L"なし", m_isLightningHeld ? L"止める" : L"流れる"));
}

void DemoWeatherScene::TriggerLightning() {
    // 落ちる所を少しずつずらす（決まった並び）
    const float angle = static_cast<float>(m_lightningCount % 5) * 0.9f;
    ++m_lightningCount;
    m_heldGround = kLightningGround + Engine::Vector3(std::cos(angle) * 8.0f, 0.0f, std::sin(angle) * 6.0f);
    GetWeather().TriggerLightning(m_heldGround);
    m_lightningTimer = kLightningInterval;
}

void DemoWeatherScene::OnUpdate(float deltaTime) {
    if (!kPresets[m_weatherIndex].m_isThunder) {
        return;
    }
    if (m_isLightningHeld) {
        // 落とし直すと、経った時間が 0 に戻るので、稲妻（最初の 0.2 秒だけ出る）と光が出たままになる
        GetWeather().TriggerLightning(m_heldGround);
        return;
    }
    m_lightningTimer -= deltaTime;
    if (m_lightningTimer <= 0.0f) {
        TriggerLightning();
    }
}
