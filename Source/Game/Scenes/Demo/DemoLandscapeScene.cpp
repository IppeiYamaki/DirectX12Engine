#include "Game/Scenes/Demo/DemoLandscapeScene.h"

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
    // 地形の層の絵と色（桜とたき火の Scene と同じ値）
    constexpr std::string_view kRockBaseColorPath = "Textures/Terrain/Rock_BaseColor.png";
    constexpr std::string_view kRockSurfacePath = "Textures/Terrain/Rock_Surface.png";
    constexpr std::string_view kGravelBaseColorPath = "Textures/Terrain/Gravel_BaseColor.png";
    constexpr std::string_view kGravelSurfacePath = "Textures/Terrain/Gravel_Surface.png";
    constexpr std::string_view kLeafTexturePath = "Textures/PhotoLeaf.png";
    const Engine::Vector3 kDirtColor(0.42f, 0.33f, 0.24f);
    const Engine::Vector3 kDirtTint(0.58f, 0.48f, 0.40f);
    const Engine::Vector4 kGrassColor(0.42f, 0.62f, 0.22f, 1.0f);
    const Engine::Vector3 kMeadowColor(0.20f, 0.31f, 0.10f);
    const Engine::Vector3 kFarMeadowColor(0.12f, 0.20f, 0.07f);
    constexpr std::array<float, 3> kNearLodDistances = { 40.0f, 80.0f, 140.0f };
    constexpr std::array<float, 3> kFarLodDistances = { 220.0f, 420.0f, 700.0f };
    constexpr float kFarClip = 2500.0f;
    constexpr float kGrassMaxDistance = 115.0f;
    constexpr float kGrassLodDistance = 16.0f;
} // namespace

bool DemoLandscapeScene::CreateLandscape() {
    GetCamera().SetClipPlanes(Engine::CameraComponent::kDefaultNearZ, kFarClip);
    const std::shared_ptr<const PhotoSakuraAssets> loaded = GetKit().m_loadSakuraAssets ? GetKit().m_loadSakuraAssets() : nullptr;
    if (loaded == nullptr || GetKit().m_terrainShader == nullptr) {
        CreateMeshObject("Ground", GetKit().m_meshes.m_plane, MakePbr(Engine::Vector4(0.27f, 0.38f, 0.16f, 1.0f), 0.0f, 0.95f), Engine::Vector3::Zero(),
            Engine::Vector3(400.0f, 1.0f, 400.0f));
        return false;
    }
    m_landscapeAssets = loaded;
    const PhotoSakuraAssets& sakura = *loaded;
    // 桜とたき火の Scene の CreateTerrainAndTree から、地形・草・石・森を写した物（桜と地面の花びらは置かない）
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const auto createTerrain = [this](std::string name, const PhotoSakuraTerrain& source, const std::array<float, 3>& lodDistances,
                                   std::span<const Engine::TerrainLayerDesc> layers) -> Engine::GameObject& {
        Engine::GameObject& terrain = CreateObject(std::move(name));
        terrain.GetTransform().SetLocalPosition(source.m_origin);
        Engine::TerrainComponent& component = terrain.AddComponent<Engine::TerrainComponent>();
        component.SetTerrain(source.m_field, source.m_meshes);
        component.SetLodDistances(lodDistances);
        auto material = std::make_shared<Engine::Material>(GetKit().m_terrainShader, Engine::Vector4(kDirtColor.x, kDirtColor.y, kDirtColor.z, 1.0f));
        material->SetRoughness(0.92f);
        component.SetMaterial(std::move(material));
        component.SetSurfaceMaps(source.m_surfaceMaps);
        component.SetLayers(layers);
        return terrain;
    };
    const auto makeLayer = [&assets](std::string_view baseColor, std::string_view surface, float tileSize, float heightBlend) {
        Engine::TerrainLayerDesc layer;
        layer.m_baseColorTexture = assets.LoadTexture(baseColor);
        layer.m_surfaceTexture = assets.LoadTexture(surface, Engine::TextureColorSpace::Data);
        layer.m_tileSize = tileSize;
        layer.m_heightBlend = heightBlend;
        return layer;
    };
    const auto makeFlatLayer = [](const Engine::Vector3& color) {
        Engine::TerrainLayerDesc layer;
        layer.m_baseColor = color;
        layer.m_roughness = 0.95f;
        layer.m_heightBlend = 0.4f;
        return layer;
    };
    std::array<Engine::TerrainLayerDesc, 4> nearLayers = {
        makeFlatLayer(kMeadowColor),
        Engine::TerrainLayerDesc{ sakura.m_dirtSurface.m_baseColor, sakura.m_dirtSurface.m_normal, sakura.m_dirtSurface.m_surface },
        makeLayer(kGravelBaseColorPath, kGravelSurfacePath, 1.6f, 0.8f),
        Engine::TerrainLayerDesc{ sakura.m_dirtSurface.m_baseColor, sakura.m_dirtSurface.m_normal, sakura.m_dirtSurface.m_surface },
    };
    for (const std::size_t index : { std::size_t{ 1 }, std::size_t{ 3 } }) {
        nearLayers[index].m_tileSize = 3.4f;
        nearLayers[index].m_normalStrength = 1.5f;
        nearLayers[index].m_heightBlend = 0.6f;
        nearLayers[index].m_baseColor = kDirtTint;
    }
    Engine::GameObject& nearTerrain = createTerrain("NearTerrain", sakura.m_nearTerrain, kNearLodDistances, nearLayers);
    std::array<Engine::TerrainLayerDesc, 3> farLayers = {
        makeFlatLayer(kFarMeadowColor),
        makeLayer(kRockBaseColorPath, kRockSurfacePath, 60.0f, 0.5f),
        Engine::TerrainLayerDesc{},
    };
    farLayers[1].m_baseColor = Engine::Vector3(0.60f, 0.60f, 0.56f);
    farLayers[1].m_isTriplanar = true;
    farLayers[2].m_baseColor = Engine::Vector3(0.15f, 0.21f, 0.10f);
    farLayers[2].m_roughness = 0.95f;
    Engine::GameObject& farTerrain = createTerrain("FarTerrain", sakura.m_farTerrain, kFarLodDistances, farLayers);

    const auto addPlants = [](Engine::VegetationComponent& plants, const PhotoSakuraPlantType& source, std::shared_ptr<Engine::Material> material,
                               const std::array<float, 2>& lodDistances, float maxDistance) {
        Engine::VegetationMeshTypeDesc desc;
        for (const std::array<std::shared_ptr<Engine::Mesh>, 3>& lods : source.m_variants) {
            Engine::VegetationMeshVariant& variant = desc.m_variants.emplace_back();
            for (std::uint32_t lod = 0; lod < source.m_lodCount; ++lod) {
                variant.m_lodMeshes[lod] = lods[lod];
            }
        }
        desc.m_lodCount = source.m_lodCount;
        desc.m_lodDistances[0] = lodDistances[0];
        desc.m_lodDistances[1] = lodDistances[1];
        desc.m_lodDistances[2] = lodDistances[1] + 1.0f;
        desc.m_maxDistance = maxDistance;
        desc.m_material = std::move(material);
        if (const std::optional<std::uint32_t> type = plants.AddMeshType(desc)) {
            plants.SetInstances(*type, source.m_instances);
        }
    };
    const auto makeGrass = [this](const Engine::Vector4& color) {
        auto material = MakePbr(color, 0.0f, 0.85f);
        material->SetDoubleSided(true);
        return material;
    };
    Engine::GameObject& nearPlantsObject = CreateObject("NearPlants");
    nearPlantsObject.GetTransform().SetParent(&nearTerrain.GetTransform(), false);
    Engine::VegetationComponent& nearPlants = nearPlantsObject.AddComponent<Engine::VegetationComponent>();
    addPlants(nearPlants, sakura.m_tallGrass, makeGrass(kGrassColor), { kGrassLodDistance, 80.0f }, kGrassMaxDistance);
    addPlants(nearPlants, sakura.m_shortGrass, makeGrass(Engine::Vector4(0.50f, 0.68f, 0.26f, 1.0f)), { kGrassLodDistance, 80.0f }, kGrassMaxDistance);
    auto rockMaterial = MakePbr(Engine::Vector4(0.62f, 0.60f, 0.56f, 1.0f), 0.0f, 0.9f);
    rockMaterial->SetBaseColorTexture(assets.LoadTexture(kRockBaseColorPath));
    addPlants(nearPlants, sakura.m_rocks, std::move(rockMaterial), { 40.0f, 80.0f }, 60.0f);

    Engine::GameObject& forestObject = CreateObject("Forest");
    forestObject.GetTransform().SetParent(&farTerrain.GetTransform(), false);
    Engine::VegetationComponent& forest = forestObject.AddComponent<Engine::VegetationComponent>();
    addPlants(forest, sakura.m_forestBark, MakePbr(Engine::Vector4(0.20f, 0.15f, 0.11f, 1.0f), 0.0f, 0.9f), { 110.0f, 260.0f }, 1400.0f);
    auto leafMaterial = MakePbr(Engine::Vector4(0.62f, 0.78f, 0.55f, 1.0f), 0.0f, 0.75f);
    leafMaterial->SetBaseColorTexture(assets.LoadTexture(kLeafTexturePath));
    leafMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
    leafMaterial->SetDoubleSided(true);
    addPlants(forest, sakura.m_forestLeaves, std::move(leafMaterial), { 110.0f, 260.0f }, 1400.0f);
    return true;
}
