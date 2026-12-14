#include "Game/Scenes/Demo/DemoWetnessScene.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/Wetness.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/WeatherSystem.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSakuraAssets.h"

namespace {
    /// @brief 5 つの物の材質（濡れの見え方の値は DemoScene の材質の違う濡れの見本と同じ考え方。基本色は見た目の色）。
    struct WetSample final {
        const char* m_name;
        Engine::Vector4 m_color;
        float m_roughness;
        float m_metallic;
        Engine::MaterialWetnessResponse m_response;
    };
    constexpr std::array<WetSample, 5> kSamples = { {
        { "Cloth", Engine::Vector4(0.62f, 0.22f, 0.22f, 1.0f), 0.92f, 0.0f, { 1.0f, 0.45f, 0.0f, 1.0f } },
        { "Wood", Engine::Vector4(1.0f, 0.95f, 0.9f, 1.0f), 0.8f, 0.0f, { 0.75f, 0.3f, 0.2f, 1.0f } },
        { "Stone", Engine::Vector4(0.62f, 0.6f, 0.56f, 1.0f), 0.85f, 0.0f, { 0.5f, 0.2f, 0.8f, 1.0f } },
        { "Metal", Engine::Vector4(0.8f, 0.8f, 0.82f, 1.0f), 0.45f, 1.0f, { 0.0f, 0.08f, 0.0f, 1.0f } },
        { "Skin", Engine::Vector4(0.9f, 0.72f, 0.62f, 1.0f), 0.6f, 0.0f, { 0.2f, 0.2f, 0.0f, 1.0f } },
    } };
    /// @brief 物を並べる間隔（m）と台の大きさ。
    constexpr float kSpacing = 0.62f;
    const Engine::Vector3 kSlabSize(3.8f, 0.24f, 1.6f);
    /// @brief 濡れの 5 段の列（奥に並べる同じ青の球）。
    constexpr std::array<float, 5> kLevels = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    const Engine::Vector4 kLevelColor(0.25f, 0.45f, 0.85f, 1.0f);
    /// @brief 雨の強さ（天気の雨）。
    constexpr float kRainIntensity = 1.0f;
} // namespace

DemoWetnessScene::DemoWetnessScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Wetness, context, L"濡れ（同じ物の乾きと濡れ、雨の筋と水滴）", L"1: 乾き ⇄ 濡れ、2: 雨 off ⇄ on、3: 濡れの 5 段の列") {}

void DemoWetnessScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    const std::shared_ptr<const PhotoSakuraAssets> sakura = GetKit().m_loadSakuraAssets ? GetKit().m_loadSakuraAssets() : nullptr;

    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(38.0f, 215.0f), 2.2f);
    sun.SetShadowDistance(12.0f);
    GetCameraObject().GetComponent<Engine::SkyComponent>().SetEnvironmentLightingEnabled(true);

    // 地面と台（石の台も濡らす。くぼみの水は遮蔽の絵の暗い所に溜まる）
    auto groundMaterial = MakePbr(Engine::Vector4(0.30f, 0.27f, 0.22f, 1.0f), 0.0f, 0.98f);
    auto slabMaterial = MakePbr(Engine::Vector4(0.48f, 0.46f, 0.43f, 1.0f), 0.0f, 0.85f);
    auto woodMaterialSource = MakePbr(kSamples[1].m_color, kSamples[1].m_metallic, kSamples[1].m_roughness);
    if (sakura != nullptr) {
        slabMaterial->SetNormalTexture(sakura->m_dirtSurface.m_normal);
        slabMaterial->SetOcclusionTexture(sakura->m_dirtSurface.m_surface);
        slabMaterial->SetTriplanar(1.2f);
        woodMaterialSource->SetBaseColorTexture(sakura->m_barkSurface.m_baseColor);
        woodMaterialSource->SetNormalTexture(sakura->m_barkSurface.m_normal);
    }
    else {
        woodMaterialSource->SetBaseColor(Engine::Vector4(0.6f, 0.42f, 0.25f, 1.0f));
    }
    slabMaterial->SetWetnessResponse({ 0.6f, 0.15f, 1.0f, 1.0f });
    const auto addWetness = [this](Engine::GameObject& object) {
        Engine::Wetness& wet = object.AddComponent<Engine::Wetness>();
        wet.SetFlowEnabled(true);
        m_wetObjects.push_back(object.GetHandle());
    };
    CreateMeshObject("Ground", meshes.m_plane, std::move(groundMaterial), Engine::Vector3::Zero(), Engine::Vector3(200.0f, 1.0f, 200.0f));
    addWetness(CreateMeshObject("Slab", meshes.m_cube, std::move(slabMaterial), Engine::Vector3(0.0f, kSlabSize.y * 0.5f, 0.0f), kSlabSize));

    // 5 つの物（左から布の球、木の丸太、石、金属の輪、肌の球）
    const std::shared_ptr<Engine::Mesh> stoneMesh = sakura != nullptr && !sakura->m_rocks.m_variants.empty() ? sakura->m_rocks.m_variants[2][0] : meshes.m_sphere;
    for (std::size_t i = 0; i < kSamples.size(); ++i) {
        const WetSample& sample = kSamples[i];
        std::shared_ptr<Engine::Material> material = i == 1 ? woodMaterialSource : MakePbr(sample.m_color, sample.m_metallic, sample.m_roughness);
        material->SetWetnessResponse(sample.m_response);
        const float x = (static_cast<float>(i) - 2.0f) * kSpacing;
        const float top = kSlabSize.y;
        std::shared_ptr<Engine::Mesh> mesh = meshes.m_sphere;
        Engine::Vector3 position(x, top + 0.2f, 0.0f);
        Engine::Vector3 scale(0.4f, 0.4f, 0.4f);
        Engine::Quaternion rotation = Engine::Quaternion::Identity();
        switch (i) {
        case 1: // 横にした丸太
            mesh = meshes.m_cylinder;
            position = Engine::Vector3(x, top + 0.14f, 0.0f);
            scale = Engine::Vector3(0.28f, 0.5f, 0.28f);
            rotation = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), 0.4f) * Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::kPi * 0.5f);
            break;
        case 2: // 割れた石
            mesh = stoneMesh;
            position = Engine::Vector3(x, top + 0.08f, 0.0f);
            scale = stoneMesh == meshes.m_sphere ? Engine::Vector3(0.42f, 0.3f, 0.36f) : Engine::Vector3(1.3f, 1.3f, 1.3f);
            break;
        case 3: // 立てた金属の輪
            mesh = meshes.m_torus;
            position = Engine::Vector3(x, top + 0.2f, 0.0f);
            scale = Engine::Vector3(0.3f, 0.3f, 0.3f);
            rotation = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::kPi * 0.5f);
            break;
        default:
            break;
        }
        addWetness(CreateMeshObject(sample.m_name, mesh, std::move(material), position, scale, rotation));
    }

    // 濡れの 5 段の列（奥。左から濡れ 0〜1。乾かない）
    Engine::GameObject& row = CreateObject("WetnessLevels");
    m_levelRow = row.GetHandle();
    for (std::size_t i = 0; i < kLevels.size(); ++i) {
        auto material = MakePbr(kLevelColor, 0.0f, 0.75f);
        Engine::GameObject& sphere =
            CreateMeshObject(std::format("Level{}", i), meshes.m_sphere, std::move(material), Engine::Vector3((static_cast<float>(i) - 2.0f) * kSpacing, kSlabSize.y + 0.16f, 0.55f),
                Engine::Vector3(0.3f, 0.3f, 0.3f));
        sphere.GetTransform().SetParent(&row.GetTransform(), true);
        Engine::Wetness& wet = sphere.AddComponent<Engine::Wetness>();
        wet.SetWetness(kLevels[i]);
        wet.SetDryingEnabled(false);
        wet.SetRainExposure(0.0f);
    }

    // カメラの置き場所: 1 は台の正面に寄る、2 は金属と石に近く寄る（筋と水滴）、3 は斜め上から全体
    SetCameraPoses({
        { Engine::Vector3(0.0f, 0.75f, -2.4f), Engine::Vector3(0.0f, 0.38f, 0.0f), 48.0f },
        { Engine::Vector3(0.75f, 0.5f, -0.95f), Engine::Vector3(0.3f, 0.38f, 0.0f), 40.0f },
        { Engine::Vector3(-2.2f, 1.7f, -2.6f), Engine::Vector3(0.0f, 0.3f, 0.1f), 50.0f },
    });
    ApplyState();
}

void DemoWetnessScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isWet = !m_isWet;
        m_isRaining = false;
        break;
    case 1:
        m_isRaining = !m_isRaining;
        m_isWet = false;
        break;
    case 2:
        m_isLevelRowVisible = !m_isLevelRowVisible;
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoWetnessScene::ApplyState() {
    // 雨のときは乾いた所から天気の雨で濡らす（乾きもする）。雨でないときは、決めた濡れのまま止める
    for (const Engine::GameObjectHandle handle : m_wetObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            Engine::Wetness& wet = object->GetComponent<Engine::Wetness>();
            wet.SetRainExposure(m_isRaining ? 1.0f : 0.0f);
            wet.SetDryingEnabled(m_isRaining);
            wet.SetWetness(m_isWet ? 1.0f : 0.0f);
        }
    }
    GetWeather().SetRainIntensity(m_isRaining ? kRainIntensity : 0.0f);
    if (Engine::GameObject* row = Resolve(m_levelRow)) {
        row->SetActive(m_isLevelRowVisible);
    }
    ShowStatus(std::format(L"状態: {}　濡れの 5 段: {}", m_isRaining ? L"雨" : (m_isWet ? L"濡れ" : L"乾き"), m_isLevelRowVisible ? L"出す" : L"消す"));
}
