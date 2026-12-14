#include "Game/Scenes/Demo/DemoWaterScene.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Terrain/TerrainLayers.h"
#include "Engine/Scene/Components/FogVolumeComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/TerrainComponent.h"
#include "Engine/Scene/Components/WaterSprayComponent.h"
#include "Engine/Scene/Components/WaterSurface.h"
#include "Engine/Scene/Components/Waterfall.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoWaterAssets.h"

namespace {
    // 地形の層の絵（DemoScene の地形の見本と同じ絵。Assets/README.md）
    constexpr std::string_view kGrassBaseColorPath = "Textures/Terrain/Grass_BaseColor.png";
    constexpr std::string_view kGrassSurfacePath = "Textures/Terrain/Grass_Surface.png";
    constexpr std::string_view kRockBaseColorPath = "Textures/Terrain/Rock_BaseColor.png";
    constexpr std::string_view kRockNormalPath = "Textures/Terrain/Rock_Normal.png";
    constexpr std::string_view kRockSurfacePath = "Textures/Terrain/Rock_Surface.png";
    constexpr std::string_view kGravelBaseColorPath = "Textures/Terrain/Gravel_BaseColor.png";
    constexpr std::string_view kGravelSurfacePath = "Textures/Terrain/Gravel_Surface.png";
    const Engine::Vector3 kDirtColor(0.36f, 0.28f, 0.20f);
    constexpr std::array<float, 4> kLayerTileSizes = { 4.0f, 4.0f, 2.6f, 1.6f };
    constexpr std::array<float, 4> kLayerHeightBlends = { 0.5f, 0.4f, 0.6f, 0.8f };
    constexpr std::array<float, 3> kLodDistances = { 40.0f, 80.0f, 140.0f };
    /// @brief 滝つぼのしぶき（R の水しぶき。上へ・下流へ飛ばす速さ（m/秒）と、密なしぶきの毎秒の数）。
    constexpr float kSprayUpSpeed = 3.2f;
    constexpr float kSprayForwardSpeed = 1.4f;
    constexpr float kSprayCloudRate = 70.0f;
    /// @brief 滝つぼの霧の箱（大きさ（m）と濃さ（1/m））。
    const Engine::Vector3 kMistSize(16.0f, 4.0f, 14.0f);
    constexpr float kMistDensity = 0.10f;
    /// @brief 昼と夕方の太陽（高さと方角は度）。
    constexpr float kDaySunElevation = 42.0f;
    constexpr float kDaySunAzimuth = 200.0f;
    constexpr float kDuskSunElevation = 6.0f;
    constexpr float kDuskSunAzimuth = 250.0f;
} // namespace

DemoWaterScene::DemoWaterScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Water, context, L"水面と滝（屈折と水際、滝の幕、しぶきと霧）", L"1: 水 off ⇄ on、2: しぶきと霧 off ⇄ on、3: 昼 ⇄ 夕方") {}

void DemoWaterScene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kDaySunElevation, kDaySunAzimuth), 3.0f);
    sun.SetShadowDistance(60.0f);
    m_sun = sun.GetGameObject().GetHandle();
    Engine::SkyComponent& sky = GetCameraObject().GetComponent<Engine::SkyComponent>();
    sky.SetEnvironmentLightingEnabled(true);
    sky.SetSunSize(0.012f);
    sky.SetSunSizeConvergence(9.0f);
    sky.SetCloudCoverage(0.35f);

    const std::shared_ptr<const PhotoWaterAssets> water = GetKit().m_loadWaterAssets ? GetKit().m_loadWaterAssets() : nullptr;
    if (water == nullptr || GetKit().m_terrainShader == nullptr) {
        CreateMeshObject("Ground", GetKit().m_meshes.m_plane, MakePbr(Engine::Vector4(0.3f, 0.42f, 0.2f, 1.0f), 0.0f, 0.95f), Engine::Vector3::Zero(),
            Engine::Vector3(200.0f, 1.0f, 200.0f));
        SetCameraPoses({ { Engine::Vector3(0.0f, 3.0f, -10.0f), Engine::Vector3(0.0f, 1.0f, 10.0f), 60.0f } });
        ApplyState();
        return;
    }

    // 地形（層 0 草、1 土、2 岩、3 砂利）
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::GameObject& terrain = CreateObject("WaterTerrain");
    terrain.GetTransform().SetLocalPosition(water->m_origin);
    Engine::TerrainComponent& component = terrain.AddComponent<Engine::TerrainComponent>();
    component.SetTerrain(water->m_field, water->m_meshes);
    component.SetChunkMaxLods(water->m_chunkMaxLods);
    component.SetLodDistances(kLodDistances);
    auto material = std::make_shared<Engine::Material>(GetKit().m_terrainShader, Engine::Vector4(kDirtColor.x, kDirtColor.y, kDirtColor.z, 1.0f));
    material->SetRoughness(0.95f);
    component.SetMaterial(std::move(material));
    component.SetSurfaceMaps(water->m_surfaceMaps);
    std::array<Engine::TerrainLayerDesc, 4> layers;
    layers[0].m_baseColorTexture = assets.LoadTexture(kGrassBaseColorPath);
    layers[0].m_surfaceTexture = assets.LoadTexture(kGrassSurfacePath, Engine::TextureColorSpace::Data);
    layers[1].m_baseColor = kDirtColor;
    layers[1].m_roughness = 0.95f;
    layers[2].m_baseColorTexture = assets.LoadTexture(kRockBaseColorPath);
    layers[2].m_normalTexture = assets.LoadTexture(kRockNormalPath, Engine::TextureColorSpace::Data);
    layers[2].m_surfaceTexture = assets.LoadTexture(kRockSurfacePath, Engine::TextureColorSpace::Data);
    layers[2].m_isTriplanar = true;
    layers[3].m_baseColorTexture = assets.LoadTexture(kGravelBaseColorPath);
    layers[3].m_surfaceTexture = assets.LoadTexture(kGravelSurfacePath, Engine::TextureColorSpace::Data);
    for (std::size_t layer = 0; layer < layers.size(); ++layer) {
        layers[layer].m_tileSize = kLayerTileSizes[layer];
        layers[layer].m_heightBlend = kLayerHeightBlends[layer];
    }
    component.SetLayers(layers);

    // 水面（川の線から作った点。格子はワールドに置くので、地形の位置を足す）
    if (!water->m_waterSamples.empty()) {
        Engine::GameObject& surfaceObject = CreateObject("WaterSurface");
        Engine::WaterSurface& surface = surfaceObject.AddComponent<Engine::WaterSurface>();
        Engine::WaterGridDesc grid;
        grid.m_origin = water->m_origin;
        grid.m_cellSize = water->m_cellSize;
        grid.m_width = water->m_sampleCount;
        grid.m_height = water->m_sampleCount;
        std::vector<Engine::WaterSample> samples = water->m_waterSamples;
        for (Engine::WaterSample& sample : samples) {
            sample.m_surfaceHeight += water->m_origin.y;
        }
        if (surface.SetGrid(grid)) {
            static_cast<void>(surface.SetSamples(samples));
        }
        m_waterObjects.push_back(surfaceObject.GetHandle());
    }
    // 滝
    for (std::size_t index = 0; index < water->m_waterfalls.size(); ++index) {
        Engine::GameObject& fall = CreateObject(std::format("Waterfall{}", index));
        Engine::WaterfallDesc desc = water->m_waterfalls[index];
        desc.m_lipStart += water->m_origin;
        desc.m_lipEnd += water->m_origin;
        desc.m_poolHeight += water->m_origin.y;
        fall.GetTransform().SetLocalPosition((desc.m_lipStart + desc.m_lipEnd) * 0.5f);
        fall.AddComponent<Engine::Waterfall>().SetDesc(desc);
        m_waterObjects.push_back(fall.GetHandle());
    }

    // 滝つぼのしぶき（R の水しぶき）と霧の箱
    const Engine::Vector3 pool = water->m_origin + water->m_poolCenter;
    Engine::WaterSpraySource source;
    source.m_position = pool + water->m_downstream * -3.5f; // 滝の落ちる所の近く（滝つぼの奥）
    source.m_velocity = Engine::Vector3(0.0f, kSprayUpSpeed, 0.0f) + water->m_downstream * kSprayForwardSpeed;
    source.m_cloudRate = kSprayCloudRate;
    Engine::GameObject& spray = CreateObject("PoolSpray");
    spray.AddComponent<Engine::WaterSprayComponent>().SetSources(std::span<const Engine::WaterSpraySource>(&source, 1));
    m_sprayObjects.push_back(spray.GetHandle());
    Engine::GameObject& mist = CreateObject("PoolMist");
    mist.GetTransform().SetLocalPosition(pool + Engine::Vector3(0.0f, 1.2f, 0.0f));
    Engine::FogVolumeComponent& volume = mist.AddComponent<Engine::FogVolumeComponent>();
    volume.SetSize(kMistSize);
    volume.SetDensity(kMistDensity);
    volume.SetEdgeSoftness(0.7f);
    volume.SetHeightFalloff(0.6f);
    m_sprayObjects.push_back(mist.GetHandle());

    // カメラの置き場所: 1 は下流から池と滝を見上げる、2 は池の水際に低く寄る（屈折と水際）、3 は崖の横の上から見下ろす
    const Engine::Vector3 fallCenter = water->m_waterfalls.empty() ? pool + Engine::Vector3(0.0f, 4.0f, 8.0f)
                                                                   : water->m_origin + (water->m_waterfalls[0].m_lipStart + water->m_waterfalls[0].m_lipEnd) * 0.5f;
    SetCameraPoses({
        { pool + Engine::Vector3(5.0f, 2.6f, -17.0f), (pool + fallCenter) * 0.5f + Engine::Vector3(0.0f, 1.0f, 0.0f), 60.0f },
        { pool + Engine::Vector3(3.5f, 0.9f, -6.5f), pool + Engine::Vector3(-1.0f, 0.2f, 2.0f), 55.0f },
        { pool + Engine::Vector3(-14.0f, 12.0f, 4.0f), pool + Engine::Vector3(0.0f, 0.0f, 2.0f), 60.0f },
    });
    ApplyState();
}

void DemoWaterScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isWaterOn = !m_isWaterOn;
        break;
    case 1:
        m_isSprayOn = !m_isSprayOn;
        break;
    case 2:
        m_isDusk = !m_isDusk;
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoWaterScene::ApplyState() {
    for (const Engine::GameObjectHandle handle : m_waterObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(m_isWaterOn);
        }
    }
    for (const Engine::GameObjectHandle handle : m_sprayObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(m_isWaterOn && m_isSprayOn);
        }
    }
    if (Engine::GameObject* sunObject = Resolve(m_sun)) {
        const float elevation = m_isDusk ? kDuskSunElevation : kDaySunElevation;
        const float azimuth = m_isDusk ? kDuskSunAzimuth : kDaySunAzimuth;
        sunObject->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(ComputeSunlightDirection(elevation, azimuth), Engine::Vector3::Up()));
        Engine::LightComponent& sun = sunObject->GetComponent<Engine::LightComponent>();
        sun.SetColor(m_isDusk ? Engine::Vector3(1.0f, 0.58f, 0.32f) : Engine::Vector3(1.0f, 0.97f, 0.92f));
        sun.SetIntensity(m_isDusk ? 1.6f : 3.0f);
    }
    ShowStatus(std::format(L"水: {}　しぶきと霧: {}　時間: {}", OnOff(m_isWaterOn), OnOff(m_isSprayOn), m_isDusk ? L"夕方" : L"昼"));
}
