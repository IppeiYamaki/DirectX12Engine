#include "Game/Scenes/Demo/DemoDx11Scene.h"

#include <cstddef>
#include <format>
#include <memory>
#include <utility>

#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/ParticleEmitter.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 太陽（低い。左の手前から右の奥へ。柱の影が道を横切って長く伸びる）と、影の距離と段の数。
    const Engine::Vector3 kSunDirection(0.72f, -0.38f, 0.3f);
    constexpr float kSunIntensity = 1.7f;
    constexpr float kShadowDistance = 120.0f;
    constexpr std::uint32_t kShadowCascadeCount = 4;
    /// @brief 柱の列: 組の数、奥行きの間隔、道の幅の半分、柱の太さと高さ。
    constexpr std::size_t kPillarPairCount = 26;
    constexpr float kPillarSpacing = 4.5f;
    constexpr float kPathHalfWidth = 3.2f;
    constexpr float kPillarDiameter = 0.55f;
    constexpr float kPillarHeight = 3.6f;
    /// @brief 灯り（柱の上の発光の球）の色と強さ（1 を大きく超えるので、ブルームでにじむ）。
    constexpr Engine::Vector3 kLanternColor(1.0f, 0.72f, 0.38f);
    constexpr float kLanternStrength = 6.0f;
    /// @brief 火鉢の位置（道の左の手前）。
    const Engine::Vector3 kBrazierPosition(-1.6f, 0.0f, 3.2f);
    /// @brief 火花（加算）と煙（アルファ）の色（DemoScene の見本と同じ色）。
    constexpr Engine::Vector4 kSparksStartColor(1.0f, 0.3f, 0.0f, 0.8f);
    constexpr Engine::Vector4 kSparksEndColor(1.0f, 0.35f, 0.0f, 0.0f);
    constexpr Engine::Vector4 kSmokeStartColor(0.3f, 0.3f, 0.33f, 0.5f);
    constexpr Engine::Vector4 kSmokeEndColor(0.45f, 0.45f, 0.48f, 0.0f);
    /// @brief 輪郭線の色と太さ。
    constexpr Engine::Vector4 kOutlineColor(0.06f, 0.05f, 0.08f, 1.0f);
    constexpr float kOutlineSize = 2.5f;

    // HUD（基準の解像度 1280 × 720 の画素。y は上向き）
    constexpr Engine::Vector4 kHudPanelColor(0.04f, 0.05f, 0.08f, 0.6f);
    constexpr Engine::Vector4 kHudFrameColor(0.85f, 0.8f, 0.65f, 0.9f);
    constexpr Engine::Vector4 kHudGaugeBackColor(0.12f, 0.12f, 0.14f, 0.85f);
    constexpr Engine::Vector4 kHudGaugeFillColor(0.35f, 0.85f, 0.45f, 1.0f);
    constexpr Engine::Vector4 kHudTextColor(1.0f, 1.0f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kHudOutlineColor(0.0f, 0.0f, 0.0f, 1.0f);
    constexpr float kHudGaugeWidth = 260.0f;
    constexpr float kHudGaugeRatio = 0.86f;
} // namespace

DemoDx11Scene::DemoDx11Scene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Dx11, context, L"10 DirectX11 版から移した描画", L"1: UI を出す・消す　2: ブルーム　3: 火花と煙　4: 輪郭線") {}

void DemoDx11Scene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowDistance(kShadowDistance);
    sun.SetShadowCascadeCount(kShadowCascadeCount);

    CreateColonnade();
    CreateBrazier();
    CreateToonProps();
    CreateHud();

    // 人形の置き場所（道の真ん中。カメラの方を向く）
    CreateDollSlot("DollSlot_Toon", Engine::Vector3(0.6f, 0.0f, 4.6f), Engine::Vector3(0.0f, 0.0f, -4.0f));

    SetCameraPoses({
        { Engine::Vector3(0.0f, 2.0f, -3.4f), Engine::Vector3(0.0f, 1.5f, 12.0f), 55.0f },
        { Engine::Vector3(0.4f, 1.5f, 0.2f), kBrazierPosition + Engine::Vector3(0.0f, 1.3f, 0.0f), 45.0f },
        { Engine::Vector3(-0.6f, 1.6f, 1.4f), Engine::Vector3(1.4f, 0.9f, 5.2f), 45.0f },
    });
}

void DemoDx11Scene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isHudOn = !m_isHudOn;
        break;
    case 1:
        m_isBloomOn = !m_isBloomOn;
        break;
    case 2:
        m_areParticlesOn = !m_areParticlesOn;
        break;
    case 3:
        m_isOutlineOn = !m_isOutlineOn;
        break;
    default:
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"UI {}　ブルーム {}　火花と煙 {}　輪郭線 {}", OnOff(m_isHudOn), OnOff(m_isBloomOn), OnOff(m_areParticlesOn), OnOff(m_isOutlineOn)));
}

void DemoDx11Scene::ApplyState() {
    for (const Engine::GameObjectHandle& handle : m_hudObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(m_isHudOn);
        }
    }
    GetCamera().SetBloomEnabled(m_isBloomOn);
    for (const Engine::GameObjectHandle& handle : m_particleObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(m_areParticlesOn);
        }
    }
    for (const std::shared_ptr<Engine::Material>& material : m_outlinedMaterials) {
        material->SetOutlineEnabled(m_isOutlineOn);
    }
}

void DemoDx11Scene::CreateColonnade() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    const float length = static_cast<float>(kPillarPairCount) * kPillarSpacing;
    // 地面（広い砂の色）と、道の石畳（少し明るい色の長い板）
    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.62f, 0.58f, 0.5f, 1.0f), 0.0f, 0.9f), Engine::Vector3(0.0f, 0.0f, length * 0.5f),
        Engine::Vector3(160.0f, 1.0f, length + 120.0f));
    CreateMeshObject("Path", meshes.m_cube, MakePbr(Engine::Vector4(0.74f, 0.72f, 0.68f, 1.0f), 0.0f, 0.75f), Engine::Vector3(0.0f, 0.01f, length * 0.5f - 4.0f),
        Engine::Vector3(kPathHalfWidth * 2.0f - 1.2f, 0.04f, length + 8.0f));

    const auto pillarMaterial = MakePbr(Engine::Vector4(0.82f, 0.8f, 0.76f, 1.0f), 0.0f, 0.7f);
    const auto capMaterial = MakePbr(Engine::Vector4(0.7f, 0.68f, 0.64f, 1.0f), 0.0f, 0.7f);
    for (std::size_t i = 0; i < kPillarPairCount; ++i) {
        const float z = 2.0f + static_cast<float>(i) * kPillarSpacing;
        for (std::size_t side = 0; side < 2; ++side) {
            const float x = side == 0 ? -kPathHalfWidth : kPathHalfWidth;
            CreateMeshObject(std::format("Pillar{}_{}", side, i), meshes.m_cylinder, pillarMaterial, Engine::Vector3(x, kPillarHeight * 0.5f, z),
                Engine::Vector3(kPillarDiameter, kPillarHeight, kPillarDiameter));
            CreateMeshObject(std::format("PillarCap{}_{}", side, i), meshes.m_cube, capMaterial, Engine::Vector3(x, kPillarHeight + 0.1f, z), Engine::Vector3(0.85f, 0.2f, 0.85f));
            // 灯りは 1 組おきに、左右を入れ替えて置く
            if ((i + side) % 2 == 0) {
                auto lanternMaterial = MakePbr(Engine::Vector4(0.1f, 0.08f, 0.06f, 1.0f), 0.0f, 0.5f);
                lanternMaterial->SetEmissiveColor(kLanternColor);
                lanternMaterial->SetEmissionStrength(kLanternStrength);
                Engine::GameObject& lantern = CreateMeshObject(std::format("Lantern{}_{}", side, i), meshes.m_sphere, std::move(lanternMaterial),
                    Engine::Vector3(x, kPillarHeight + 0.45f, z), Engine::Vector3(0.42f, 0.42f, 0.42f));
                // 光る球は影を落とさない（柱の頭の影だけにする）
                lantern.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);
            }
        }
    }
}

void DemoDx11Scene::CreateBrazier() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    // 火鉢（暗い金属の円柱と、中の赤く光る炭）
    CreateMeshObject("BrazierStand", meshes.m_cylinder, MakePbr(Engine::Vector4(0.16f, 0.15f, 0.15f, 1.0f), 1.0f, 0.55f), kBrazierPosition + Engine::Vector3(0.0f, 0.35f, 0.0f),
        Engine::Vector3(0.28f, 0.7f, 0.28f));
    CreateMeshObject("BrazierBowl", meshes.m_cylinder, MakePbr(Engine::Vector4(0.16f, 0.15f, 0.15f, 1.0f), 1.0f, 0.55f), kBrazierPosition + Engine::Vector3(0.0f, 0.8f, 0.0f),
        Engine::Vector3(0.9f, 0.22f, 0.9f));
    auto coalMaterial = MakePbr(Engine::Vector4(0.08f, 0.03f, 0.02f, 1.0f), 0.0f, 0.9f);
    coalMaterial->SetEmissiveColor(Engine::Vector3(1.0f, 0.35f, 0.1f));
    coalMaterial->SetEmissionStrength(4.0f);
    CreateMeshObject("BrazierCoal", meshes.m_cylinder, std::move(coalMaterial), kBrazierPosition + Engine::Vector3(0.0f, 0.9f, 0.0f), Engine::Vector3(0.74f, 0.06f, 0.74f));

    // 火花: 上へ細く噴き、重力で落ちながら小さく暗くなる（加算。重なった所が明るく、ブルームでにじむ）
    Engine::GameObject& sparks = CreateObject("Sparks");
    sparks.GetTransform().SetLocalPosition(kBrazierPosition + Engine::Vector3(0.0f, 0.95f, 0.0f));
    Engine::ParticleEmitter& sparksEmitter = sparks.AddComponent<Engine::ParticleEmitter>();
    sparksEmitter.SetEmissionRate(90.0f);
    sparksEmitter.SetLifetime(0.7f, 1.3f);
    sparksEmitter.SetSpeed(2.2f, 3.6f);
    sparksEmitter.SetConeAngle(Engine::Math::ToRadians(24.0f));
    sparksEmitter.SetSpawnRadius(0.12f);
    sparksEmitter.SetAcceleration(Engine::Vector3(0.0f, -9.8f, 0.0f));
    sparksEmitter.SetDamping(0.5f);
    sparksEmitter.SetStartSize(0.09f);
    sparksEmitter.SetEndSize(0.02f);
    sparksEmitter.SetStartColor(kSparksStartColor);
    sparksEmitter.SetEndColor(kSparksEndColor);
    sparksEmitter.SetMaxParticles(300);
    m_particleObjects.push_back(sparks.GetHandle());

    // 煙: ゆっくり昇りながら大きくなり、薄れて消える（アルファ。遠い粒から描く）
    Engine::GameObject& smoke = CreateObject("Smoke");
    smoke.GetTransform().SetLocalPosition(kBrazierPosition + Engine::Vector3(0.0f, 1.2f, 0.0f));
    Engine::ParticleEmitter& smokeEmitter = smoke.AddComponent<Engine::ParticleEmitter>();
    smokeEmitter.SetEmissionRate(10.0f);
    smokeEmitter.SetLifetime(3.0f, 4.5f);
    smokeEmitter.SetSpeed(0.4f, 0.7f);
    smokeEmitter.SetConeAngle(Engine::Math::ToRadians(14.0f));
    smokeEmitter.SetSpawnRadius(0.18f);
    smokeEmitter.SetAcceleration(Engine::Vector3(0.12f, 0.12f, 0.0f));
    smokeEmitter.SetStartSize(0.35f);
    smokeEmitter.SetEndSize(1.3f);
    smokeEmitter.SetStartColor(kSmokeStartColor);
    smokeEmitter.SetEndColor(kSmokeEndColor);
    smokeEmitter.SetBlendMode(Engine::ParticleBlendMode::AlphaBlend);
    smokeEmitter.SetMaxParticles(96);
    m_particleObjects.push_back(smoke.GetHandle());
}

void DemoDx11Scene::CreateToonProps() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    const auto makeOutlined = [this](const Engine::Vector4& color, bool usesAveragedNormals) {
        std::shared_ptr<Engine::Material> material = MakeToon(color);
        material->SetOutlineEnabled(true);
        material->SetOutlineColor(kOutlineColor);
        material->SetOutlineSize(kOutlineSize);
        material->SetOutlineAveragedNormalsEnabled(usesAveragedNormals);
        m_outlinedMaterials.push_back(material);
        return material;
    };
    // 道の右の手前に、台と、その上で回る Toon のトーラスと球
    CreateMeshObject("ToonPedestal", meshes.m_cube, makeOutlined(Engine::Vector4(0.8f, 0.78f, 0.72f, 1.0f), true), Engine::Vector3(1.9f, 0.35f, 5.4f),
        Engine::Vector3(0.9f, 0.7f, 0.9f));
    Engine::GameObject& torus = CreateMeshObject("ToonTorus", meshes.m_torus, makeOutlined(Engine::Vector4(0.95f, 0.5f, 0.3f, 1.0f), false), Engine::Vector3(1.9f, 1.35f, 5.4f),
        Engine::Vector3(0.9f, 0.9f, 0.9f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-70.0f)));
    torus.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(30.0f));
    CreateMeshObject("ToonBall", meshes.m_sphere, makeOutlined(Engine::Vector4(0.4f, 0.7f, 0.95f, 1.0f), false), Engine::Vector3(-0.7f, 0.4f, 6.4f),
        Engine::Vector3(0.8f, 0.8f, 0.8f));
}

Engine::UiImage& DemoDx11Scene::AddHudImage(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position,
    const Engine::Vector2& size, const Engine::Vector4& color, std::uint16_t orderInLayer) {
    Engine::GameObject& object = CreateObject(std::move(name));
    m_hudObjects.push_back(object.GetHandle());
    Engine::UiImage& image = object.AddComponent<Engine::UiImage>();
    image.SetAnchors(anchor, anchor);
    image.SetPivot(pivot);
    image.SetAnchoredPosition(position);
    image.SetSizeDelta(size);
    image.SetColor(color);
    image.SetOrderInLayer(orderInLayer);
    return image;
}

Engine::UiText& DemoDx11Scene::AddHudText(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position,
    const Engine::Vector2& size, float fontSize, std::uint16_t orderInLayer) {
    Engine::GameObject& object = CreateObject(std::move(name));
    m_hudObjects.push_back(object.GetHandle());
    Engine::UiText& text = object.AddComponent<Engine::UiText>();
    text.SetAnchors(anchor, anchor);
    text.SetPivot(pivot);
    text.SetAnchoredPosition(position);
    text.SetSizeDelta(size);
    text.SetFont(GetKit().m_uiFont);
    text.SetFontSize(fontSize);
    text.SetColor(kHudTextColor);
    text.SetOutlineColor(kHudOutlineColor);
    text.SetOutlineWidth(2.0f);
    text.SetWrapEnabled(false);
    text.SetOrderInLayer(orderInLayer);
    return text;
}

void DemoDx11Scene::CreateHud() {
    const Engine::Vector2 topLeft(0.0f, 1.0f);
    const Engine::Vector2 topCenter(0.5f, 1.0f);
    const Engine::Vector2 bottomLeft(0.0f, 0.0f);
    const Engine::Vector2 bottomRight(1.0f, 0.0f);

    // 左上: 体力のゲージ（名前、地、済んだ分、数）
    AddHudText("HudHpLabel", topLeft, topLeft, Engine::Vector2(28.0f, -22.0f), Engine::Vector2(80.0f, 30.0f), 22.0f, 2).SetText(L"体力");
    AddHudImage("HudHpFrame", topLeft, topLeft, Engine::Vector2(96.0f, -24.0f), Engine::Vector2(kHudGaugeWidth + 6.0f, 26.0f), kHudFrameColor, 0);
    AddHudImage("HudHpBack", topLeft, topLeft, Engine::Vector2(99.0f, -27.0f), Engine::Vector2(kHudGaugeWidth, 20.0f), kHudGaugeBackColor, 1);
    AddHudImage("HudHpFill", topLeft, topLeft, Engine::Vector2(99.0f, -27.0f), Engine::Vector2(kHudGaugeWidth * kHudGaugeRatio, 20.0f), kHudGaugeFillColor, 2);
    AddHudText("HudHpValue", topLeft, topLeft, Engine::Vector2(96.0f + kHudGaugeWidth + 18.0f, -22.0f), Engine::Vector2(140.0f, 30.0f), 20.0f, 2).SetText(L"86 / 100");

    // 上の真ん中: 場所の名前（大きな字に黒の縁取り）と、下の細い線
    Engine::UiText& areaName = AddHudText("HudAreaName", topCenter, topCenter, Engine::Vector2(0.0f, -70.0f), Engine::Vector2(700.0f, 64.0f), 46.0f, 2);
    areaName.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    areaName.SetOutlineWidth(3.0f);
    areaName.SetText(L"森の奥へ");
    AddHudImage("HudAreaLine", topCenter, topCenter, Engine::Vector2(0.0f, -136.0f), Engine::Vector2(320.0f, 2.0f), kHudFrameColor, 1);

    // 左下: ひと言の窓（暗い板と枠の線、折り返す日本語の文）
    AddHudImage("HudMessagePanel", bottomLeft, bottomLeft, Engine::Vector2(28.0f, 28.0f), Engine::Vector2(560.0f, 110.0f), kHudPanelColor, 0);
    AddHudImage("HudMessageLine", bottomLeft, bottomLeft, Engine::Vector2(28.0f, 136.0f), Engine::Vector2(560.0f, 2.0f), kHudFrameColor, 1);
    Engine::UiText& message = AddHudText("HudMessage", bottomLeft, bottomLeft, Engine::Vector2(48.0f, 40.0f), Engine::Vector2(520.0f, 84.0f), 22.0f, 2);
    message.SetWrapEnabled(true);
    message.SetOutlineWidth(0.0f);
    message.SetText(L"古い街道には、まだ灯りが残っている。火鉢に火を入れて、先へ進もう。");

    // 右下: 数える欄（灯りの印と数）
    AddHudImage("HudCountPanel", bottomRight, bottomRight, Engine::Vector2(-28.0f, 28.0f), Engine::Vector2(210.0f, 54.0f), kHudPanelColor, 0);
    // 印は、真ん中を軸にして 45 度回した四角（ひし形）
    AddHudImage("HudCountIcon", bottomRight, Engine::Vector2(0.5f, 0.5f), Engine::Vector2(-210.0f, 55.0f), Engine::Vector2(22.0f, 22.0f), Engine::Vector4(1.0f, 0.75f, 0.35f, 1.0f), 1)
        .SetRotation(Engine::Math::ToRadians(45.0f));
    Engine::UiText& count = AddHudText("HudCount", bottomRight, bottomRight, Engine::Vector2(-44.0f, 38.0f), Engine::Vector2(140.0f, 34.0f), 24.0f, 2);
    count.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Right);
    count.SetText(L"灯り  3 / 5");
}
