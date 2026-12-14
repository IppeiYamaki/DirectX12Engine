#include "Game/Scenes/Demo/DemoRayShadowScene.h"

#include <cstddef>
#include <format>
#include <memory>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Render/ShadowTechnique.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    constexpr std::string_view kLatticeTexturePath = "Textures/Lattice.png";
    constexpr std::string_view kLeafTexturePath = "Textures/PhotoLeaf.png";
    constexpr std::string_view kFenceTexturePath = "Textures/PhotoFence.png";

    /// @brief 太陽の方角（左の奥の空。光は右の手前へ進み、影が手前の地面に伸びる）と、低いときと高いときの高さ（度）。
    constexpr float kSunAzimuthDegrees = -38.0f;
    constexpr float kSunLowElevationDegrees = 26.0f;
    constexpr float kSunHighElevationDegrees = 52.0f;
    constexpr float kSunIntensity = 1.8f;
    constexpr float kShadowDistance = 28.0f;

    /// @brief 地面の色（明るい灰色。影の形が見えやすい）。
    constexpr Engine::Vector4 kGroundColor(0.64f, 0.63f, 0.6f, 1.0f);
    /// @brief 柵の板 1 枚の大きさ（幅と高さ）と数。
    constexpr float kFencePanelSize = 1.6f;
    constexpr std::size_t kFencePanelCount = 4;
    /// @brief 細い柱の数、いちばん太い柱と細い柱の直径、高さ。
    constexpr std::size_t kThinPillarCount = 7;
    constexpr float kThinPillarMaxDiameter = 0.12f;
    constexpr float kThinPillarMinDiameter = 0.02f;
    constexpr float kThinPillarHeight = 2.4f;
} // namespace

DemoRayShadowScene::DemoRayShadowScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::RayShadow, context, L"4 レイトレーシングの影", L"1: シャドウマップ ⇄ レイの影　2: 太陽の高さ（低い ⇄ 高い）") {}

void DemoRayShadowScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kSunLowElevationDegrees, kSunAzimuthDegrees), kSunIntensity);
    sun.SetShadowDistance(kShadowDistance);
    m_sun = sun.GetGameObject().GetHandle();

    CreateMeshObject("Ground", meshes.m_plane, MakePbr(kGroundColor, 0.0f, 0.9f), Engine::Vector3(0.0f, 0.0f, 0.0f), Engine::Vector3(60.0f, 1.0f, 60.0f));

    // 格子の箱（切り抜きと両面。穴を通った光が、箱の中と地面に格子の影を落とす）。台の上に載せる
    auto latticeMaterial = MakeLit(Engine::Vector4(0.95f, 0.95f, 0.92f, 1.0f));
    latticeMaterial->SetBaseColorTexture(assets.LoadTexture(kLatticeTexturePath));
    latticeMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
    latticeMaterial->SetDoubleSided(true);
    CreateMeshObject("LatticePedestal", meshes.m_cube, MakePbr(Engine::Vector4(0.5f, 0.5f, 0.52f, 1.0f), 0.0f, 0.8f), Engine::Vector3(-3.4f, 0.2f, 1.2f),
        Engine::Vector3(0.5f, 0.4f, 0.5f));
    CreateMeshObject("LatticeCube", meshes.m_cube, std::move(latticeMaterial), Engine::Vector3(-3.4f, 1.15f, 1.2f), Engine::Vector3(1.5f, 1.5f, 1.5f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(28.0f)));

    // 切り抜きの柵（板を横に並べる。板は立てて、表を手前（−Z）に向ける。両面）
    auto fenceMaterial = MakeLit(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
    fenceMaterial->SetBaseColorTexture(assets.LoadTexture(kFenceTexturePath));
    fenceMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
    fenceMaterial->SetDoubleSided(true);
    const Engine::Quaternion standing = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-90.0f));
    for (std::size_t i = 0; i < kFencePanelCount; ++i) {
        const float x = -1.2f + static_cast<float>(i) * kFencePanelSize;
        CreateMeshObject(std::format("FencePanel{}", i), meshes.m_plane, fenceMaterial, Engine::Vector3(x, kFencePanelSize * 0.5f, 2.6f),
            Engine::Vector3(kFencePanelSize, 1.0f, kFencePanelSize), standing);
    }

    // 切り抜きの葉の木（幹は細い円柱、葉は板）
    CreateLeafTree(Engine::Vector3(-0.9f, 0.0f, 0.4f), 2.6f, 7, 0.0f);
    CreateLeafTree(Engine::Vector3(4.6f, 0.0f, 1.6f), 3.2f, 9, 0.7f);

    // 細い柱の列（左から右へ細くなる。細い影が、シャドウマップでは途切れるか太る）と、柱をつなぐ細い横木
    const auto pillarMaterial = MakePbr(Engine::Vector4(0.3f, 0.32f, 0.36f, 1.0f), 1.0f, 0.45f);
    for (std::size_t i = 0; i < kThinPillarCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kThinPillarCount - 1);
        const float diameter = kThinPillarMaxDiameter + (kThinPillarMinDiameter - kThinPillarMaxDiameter) * t;
        const float x = 1.4f + static_cast<float>(i) * 0.42f;
        CreateMeshObject(std::format("ThinPillar{}", i), meshes.m_cylinder, pillarMaterial, Engine::Vector3(x, kThinPillarHeight * 0.5f, 0.2f),
            Engine::Vector3(diameter, kThinPillarHeight, diameter));
    }
    const float railLength = static_cast<float>(kThinPillarCount - 1) * 0.42f;
    for (std::size_t i = 0; i < 3; ++i) {
        const float thickness = 0.04f - 0.012f * static_cast<float>(i);
        CreateMeshObject(std::format("ThinRail{}", i), meshes.m_cube, pillarMaterial, Engine::Vector3(1.4f + railLength * 0.5f, 0.9f + 0.6f * static_cast<float>(i), 0.2f),
            Engine::Vector3(railLength, thickness, thickness));
    }

    // 人形の置き場所（柵の手前。カメラの方を向く）
    CreateDollSlot("DollSlot_Walker", Engine::Vector3(0.6f, 0.0f, -0.4f), Engine::Vector3(0.6f, 0.0f, -6.0f));

    SetCameraPoses({
        { Engine::Vector3(1.6f, 3.0f, -6.4f), Engine::Vector3(0.9f, 0.5f, 0.6f), 50.0f },
        { Engine::Vector3(4.2f, 1.5f, -3.0f), Engine::Vector3(2.4f, 0.3f, -0.4f), 45.0f },
        { Engine::Vector3(-1.4f, 1.6f, -2.6f), Engine::Vector3(-2.6f, 0.4f, 0.4f), 45.0f },
    });
    ApplyState();
}

void DemoRayShadowScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isRayTraced = !m_isRayTraced;
    }
    else if (index == 1) {
        m_isSunHigh = !m_isSunHigh;
    }
    else {
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"影: {}　太陽: {}", m_isRayTraced ? L"レイの影" : L"シャドウマップ", m_isSunHigh ? L"高い（52°）" : L"低い（26°）"));
}

void DemoRayShadowScene::ApplyState() {
    Engine::GameObject* sun = Resolve(m_sun);
    if (sun == nullptr) {
        return;
    }
    sun->GetComponent<Engine::LightComponent>().SetShadowTechnique(m_isRayTraced ? Engine::ShadowTechnique::RayTraced : Engine::ShadowTechnique::ShadowMap);
    const Engine::Vector3 direction = ComputeSunlightDirection(m_isSunHigh ? kSunHighElevationDegrees : kSunLowElevationDegrees, kSunAzimuthDegrees);
    sun->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(direction, Engine::Vector3::Up()));
}

void DemoRayShadowScene::CreateLeafTree(const Engine::Vector3& base, float height, std::size_t leafCount, float yawOffset) {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    CreateMeshObject("LeafTreeTrunk", meshes.m_cylinder, MakePbr(Engine::Vector4(0.34f, 0.26f, 0.18f, 1.0f), 0.0f, 0.9f), base + Engine::Vector3(0.0f, height * 0.5f, 0.0f),
        Engine::Vector3(0.09f, height, 0.09f));
    auto leafMaterial = MakeLit(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
    leafMaterial->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLeafTexturePath));
    leafMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
    leafMaterial->SetDoubleSided(true);
    // 葉の板は、幹の上の方から、向きを黄金角ずつ回しながら付ける（絵の下の端（枝の根元）が幹の側。平面の Mesh は、絵の上が +Z）
    constexpr float kGoldenAngle = 2.39996f;
    for (std::size_t i = 0; i < leafCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(leafCount);
        const float yaw = yawOffset + kGoldenAngle * static_cast<float>(i);
        const float elevation = Engine::Math::ToRadians(72.0f - 48.0f * t); // 上の葉ほど立て、下の葉ほど外へ寝かせる
        const float size = 1.1f - 0.3f * t;
        const float y = height * (0.98f - 0.42f * t);
        // X 軸の周りに起こしてから（絵の上の +Z が、仰角 elevation の向きになる）、幹の周りへ回す（Quaternion の積は、左の回転が先）
        const Engine::Quaternion rotation = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), -elevation) *
                                            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), yaw);
        // 板の真ん中は、幹の付け根から、絵の上の向きへ板の半分だけ先
        const Engine::Vector3 tipDirection = rotation.Rotate(Engine::Vector3(0.0f, 0.0f, 1.0f));
        CreateMeshObject(std::format("Leaf{}", i), meshes.m_plane, leafMaterial, base + Engine::Vector3(0.0f, y, 0.0f) + tipDirection * (size * 0.5f),
            Engine::Vector3(size, 1.0f, size), rotation);
    }
}
