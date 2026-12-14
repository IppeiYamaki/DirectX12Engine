#include "Game/Scenes/Demo/DemoShowcaseScene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Render/ShadowTechnique.h"
#include "Engine/Render/ToneMappingMode.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    constexpr std::string_view kLatticeTexturePath = "Textures/Lattice.png";
    constexpr std::string_view kEmissiveStripesTexturePath = "Textures/PbrEmissiveStripes.png";
    constexpr std::string_view kBumpNormalTexturePath = "Textures/PbrBumpNormal.png";
    constexpr std::string_view kBumpMetallicRoughnessTexturePath = "Textures/PbrBumpMetallicRoughness.png";
    constexpr std::string_view kBumpOcclusionTexturePath = "Textures/PbrBumpOcclusion.png";

    /// @brief 太陽（右の手前の上から。影が左の奥へ伸びる）、影の距離、露出。
    const Engine::Vector3 kSunDirection(-0.5f, -0.62f, 0.6f);
    constexpr float kSunIntensity = 2.6f;
    constexpr float kShadowDistance = 45.0f;
    constexpr float kExposure = 0.9f;
    /// @brief 丸い台の半径と高さ。
    constexpr float kPlatformRadius = 2.2f;
    constexpr float kPlatformHeight = 0.25f;
    /// @brief 後ろの柱の弧: 柱の数、弧の半径、柱の太さと高さ。
    constexpr std::size_t kArcPillarCount = 7;
    constexpr float kArcRadius = 7.5f;
    constexpr float kArcPillarDiameter = 0.7f;
    constexpr float kArcPillarHeight = 5.0f;
    /// @brief 球の並びの粗さ（左から右）。上の段が金属、下の段が金属でない物。
    constexpr std::array<float, 5> kSphereRoughnesses = { 0.05f, 0.25f, 0.45f, 0.7f, 1.0f };
    /// @brief 発光の色と強さ。
    constexpr Engine::Vector3 kEmissiveWarm(1.0f, 0.6f, 0.25f);
    constexpr Engine::Vector3 kEmissiveCool(0.35f, 0.75f, 1.0f);
} // namespace

DemoShowcaseScene::DemoShowcaseScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Showcase, context, L"1 全体（2 描画のパスの流れ・13 エディターも、この Scene で撮る）",
          L"1: 遮蔽（AO）　2: シャドウマップ ⇄ レイの影　3: ブルーム　4: 出口の曲線（S 字 ⇄ 切るだけ）") {}

void DemoShowcaseScene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowDistance(kShadowDistance);
    m_sun = sun.GetGameObject().GetHandle();
    GetCamera().SetExposure(kExposure);

    CreateStage();
    CreateMaterialSpheres();
    CreateProps();

    // 人形の置き場所（丸い台の上に 2 つ。カメラの方を向く）
    CreateDollSlot("DollSlot_XBot", Engine::Vector3(-0.8f, kPlatformHeight, 0.0f), Engine::Vector3(-1.2f, 0.0f, -8.0f));
    CreateDollSlot("DollSlot_VRoid", Engine::Vector3(0.8f, kPlatformHeight, 0.2f), Engine::Vector3(1.2f, 0.0f, -8.0f));

    SetCameraPoses({
        { Engine::Vector3(0.0f, 2.2f, -10.4f), Engine::Vector3(-0.4f, 1.2f, 0.8f), 48.0f },
        { Engine::Vector3(5.5f, 5.2f, -10.5f), Engine::Vector3(0.0f, 1.0f, 1.0f), 45.0f },
        { Engine::Vector3(5.9f, 1.7f, -3.0f), Engine::Vector3(4.3f, 1.9f, 0.9f), 40.0f },
    });
    ApplyState();
}

void DemoShowcaseScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isAoOn = !m_isAoOn;
        break;
    case 1:
        m_isRayTraced = !m_isRayTraced;
        break;
    case 2:
        m_isBloomOn = !m_isBloomOn;
        break;
    case 3:
        m_isFilmic = !m_isFilmic;
        break;
    default:
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"遮蔽（AO） {}　影: {}　ブルーム {}　出口の曲線: {}", OnOff(m_isAoOn), m_isRayTraced ? L"レイの影" : L"シャドウマップ", OnOff(m_isBloomOn),
        m_isFilmic ? L"S 字" : L"切るだけ"));
}

void DemoShowcaseScene::ApplyState() {
    Engine::CameraComponent& camera = GetCamera();
    camera.SetAmbientOcclusionEnabled(m_isAoOn);
    camera.SetBloomEnabled(m_isBloomOn);
    camera.SetToneMappingMode(m_isFilmic ? Engine::ToneMappingMode::Filmic : Engine::ToneMappingMode::None);
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        sun->GetComponent<Engine::LightComponent>().SetShadowTechnique(m_isRayTraced ? Engine::ShadowTechnique::RayTraced : Engine::ShadowTechnique::ShadowMap);
    }
}

void DemoShowcaseScene::CreateStage() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    // 遠くまで続く床（磨いた石。少し映り込む）と、真ん中の丸い台
    CreateMeshObject("Floor", meshes.m_plane, MakePbr(Engine::Vector4(0.56f, 0.55f, 0.53f, 1.0f), 0.0f, 0.42f), Engine::Vector3(0.0f, 0.0f, 20.0f),
        Engine::Vector3(160.0f, 1.0f, 160.0f));
    CreateMeshObject("Platform", meshes.m_cylinder, MakePbr(Engine::Vector4(0.8f, 0.78f, 0.74f, 1.0f), 0.0f, 0.55f), Engine::Vector3(0.0f, kPlatformHeight * 0.5f, 0.1f),
        Engine::Vector3(kPlatformRadius * 2.0f, kPlatformHeight, kPlatformRadius * 2.0f));
    // 台の下の金の縁（台より少し広い、低い円柱）
    CreateMeshObject("PlatformRim", meshes.m_cylinder, MakePbr(Engine::Vector4(1.0f, 0.82f, 0.5f, 1.0f), 1.0f, 0.3f), Engine::Vector3(0.0f, 0.04f, 0.1f),
        Engine::Vector3(kPlatformRadius * 2.0f + 0.3f, 0.08f, kPlatformRadius * 2.0f + 0.3f));

    // 後ろの柱の弧（影を落とす。柱の上に梁を渡す）
    const auto pillarMaterial = MakePbr(Engine::Vector4(0.84f, 0.82f, 0.78f, 1.0f), 0.0f, 0.65f);
    for (std::size_t i = 0; i < kArcPillarCount; ++i) {
        // 弧は、奥を中心に左右 60 度ずつ
        const float angle = Engine::Math::ToRadians(-60.0f + 120.0f * static_cast<float>(i) / static_cast<float>(kArcPillarCount - 1));
        const Engine::Vector3 position(std::sin(angle) * kArcRadius, kArcPillarHeight * 0.5f, std::cos(angle) * kArcRadius + 0.5f);
        CreateMeshObject(std::format("ArcPillar{}", i), meshes.m_cylinder, pillarMaterial, position, Engine::Vector3(kArcPillarDiameter, kArcPillarHeight, kArcPillarDiameter));
        CreateMeshObject(std::format("ArcPillarCap{}", i), meshes.m_cube, pillarMaterial, Engine::Vector3(position.x, kArcPillarHeight + 0.15f, position.z),
            Engine::Vector3(1.05f, 0.3f, 1.05f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), angle));
    }
}

void DemoShowcaseScene::CreateMaterialSpheres() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    // 左の手前に、台座つきの球を 2 段（上の段が金の金属、下の段が青い金属でない物。左から右へ粗くなる）
    const auto pedestalMaterial = MakePbr(Engine::Vector4(0.3f, 0.3f, 0.32f, 1.0f), 0.0f, 0.6f);
    for (std::size_t row = 0; row < 2; ++row) {
        const bool isMetal = row == 1;
        for (std::size_t column = 0; column < kSphereRoughnesses.size(); ++column) {
            const float x = -6.2f + static_cast<float>(column) * 0.95f;
            const float z = -1.6f + static_cast<float>(row) * 1.1f + static_cast<float>(column) * 0.35f;
            const float pedestalHeight = isMetal ? 0.9f : 0.45f;
            CreateMeshObject(std::format("SpherePedestal{}_{}", row, column), meshes.m_cylinder, pedestalMaterial, Engine::Vector3(x, pedestalHeight * 0.5f, z),
                Engine::Vector3(0.5f, pedestalHeight, 0.5f));
            const Engine::Vector4 color = isMetal ? Engine::Vector4(1.0f, 0.82f, 0.5f, 1.0f) : Engine::Vector4(0.2f, 0.42f, 0.85f, 1.0f);
            CreateMeshObject(std::format("MaterialSphere{}_{}", row, column), meshes.m_sphere, MakePbr(color, isMetal ? 1.0f : 0.0f, kSphereRoughnesses[column]),
                Engine::Vector3(x, pedestalHeight + 0.36f, z), Engine::Vector3(0.72f, 0.72f, 0.72f));
        }
    }
}

void DemoShowcaseScene::CreateProps() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::AssetManager& assets = GetServices().GetAssetManager();

    // 右: 空を映す金属のトーラスの像（台座の上で、ゆっくり回る）
    CreateMeshObject("StatuePedestal", meshes.m_cube, MakePbr(Engine::Vector4(0.25f, 0.25f, 0.27f, 1.0f), 0.0f, 0.5f), Engine::Vector3(4.4f, 0.5f, 0.9f),
        Engine::Vector3(1.3f, 1.0f, 1.3f));
    // 回すのは空の親（縦の軸の周り）。トーラスは子にして、輪を起こしておく（輪の面が、回りながらカメラの方を向く）
    Engine::GameObject& statuePivot = CreateObject("StatuePivot");
    statuePivot.GetTransform().SetLocalPosition(Engine::Vector3(4.4f, 2.0f, 0.9f));
    statuePivot.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(12.0f));
    Engine::GameObject& statue = CreateMeshObject("Statue", meshes.m_torus, MakePbr(Engine::Vector4(0.95f, 0.95f, 0.97f, 1.0f), 1.0f, 0.08f), Engine::Vector3::Zero(),
        Engine::Vector3(1.9f, 1.9f, 1.9f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-75.0f)));
    statue.GetTransform().SetParent(&statuePivot.GetTransform(), false);
    CreateMeshObject("StatueCore", meshes.m_sphere, MakePbr(Engine::Vector4(0.9f, 0.45f, 0.3f, 1.0f), 1.0f, 0.3f), Engine::Vector3(4.4f, 2.0f, 0.9f),
        Engine::Vector3(0.7f, 0.7f, 0.7f));

    // 発光の柱（縞の絵。暖かい色と冷たい色を 1 本ずつ）と、台の上に浮く発光の球
    const std::array<Engine::Vector3, 2> pillarPositions = { Engine::Vector3(-3.2f, 1.4f, 2.6f), Engine::Vector3(3.0f, 1.4f, 3.0f) };
    const std::array<Engine::Vector3, 2> pillarColors = { kEmissiveWarm, kEmissiveCool };
    for (std::size_t i = 0; i < pillarPositions.size(); ++i) {
        auto material = MakePbr(Engine::Vector4(0.06f, 0.06f, 0.07f, 1.0f), 0.0f, 0.4f);
        material->SetEmissiveColor(pillarColors[i]);
        material->SetEmissiveTexture(assets.LoadTexture(kEmissiveStripesTexturePath));
        material->SetEmissionStrength(5.0f);
        Engine::GameObject& pillar = CreateMeshObject(std::format("EmissivePillar{}", i), meshes.m_cylinder, std::move(material), pillarPositions[i],
            Engine::Vector3(0.36f, 2.8f, 0.36f));
        pillar.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);
    }
    auto orbMaterial = MakePbr(Engine::Vector4(0.08f, 0.08f, 0.08f, 1.0f), 0.0f, 0.4f);
    orbMaterial->SetEmissiveColor(kEmissiveWarm);
    orbMaterial->SetEmissionStrength(9.0f);
    Engine::GameObject& orb = CreateMeshObject("EmissiveOrb", meshes.m_sphere, std::move(orbMaterial), Engine::Vector3(0.0f, 3.1f, 0.6f), Engine::Vector3(0.32f, 0.32f, 0.32f));
    orb.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);

    // 右の手前: 積んだ箱（木の色）と、切り抜きの格子の箱
    const auto crateMaterial = MakePbr(Engine::Vector4(0.6f, 0.44f, 0.28f, 1.0f), 0.0f, 0.75f);
    CreateMeshObject("CrateA", meshes.m_cube, crateMaterial, Engine::Vector3(2.6f, 0.4f, -2.4f), Engine::Vector3(0.8f, 0.8f, 0.8f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(12.0f)));
    CreateMeshObject("CrateB", meshes.m_cube, crateMaterial, Engine::Vector3(3.5f, 0.3f, -2.1f), Engine::Vector3(0.6f, 0.6f, 0.6f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(-22.0f)));
    CreateMeshObject("CrateC", meshes.m_cube, crateMaterial, Engine::Vector3(2.7f, 1.05f, -2.35f), Engine::Vector3(0.5f, 0.5f, 0.5f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(38.0f)));
    auto latticeMaterial = MakeLit(Engine::Vector4(0.95f, 0.95f, 0.92f, 1.0f));
    latticeMaterial->SetBaseColorTexture(assets.LoadTexture(kLatticeTexturePath));
    latticeMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
    latticeMaterial->SetDoubleSided(true);
    Engine::GameObject& lattice = CreateMeshObject("LatticeCube", meshes.m_cube, std::move(latticeMaterial), Engine::Vector3(-2.6f, 0.6f, -2.8f), Engine::Vector3(1.0f, 1.0f, 1.0f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(20.0f)));
    lattice.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(10.0f));

    // 左の奥: 法線マップの出っ張りの板（立てて、少し内へ向ける）
    auto boardMaterial = MakePbr(Engine::Vector4(0.8f, 0.8f, 0.82f, 1.0f), 1.0f, 1.0f);
    boardMaterial->SetNormalTexture(assets.LoadTexture(kBumpNormalTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetMetallicRoughnessTexture(assets.LoadTexture(kBumpMetallicRoughnessTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetOcclusionTexture(assets.LoadTexture(kBumpOcclusionTexturePath, Engine::TextureColorSpace::Data));
    CreateMeshObject("BumpBoard", meshes.m_plane, std::move(boardMaterial), Engine::Vector3(-5.2f, 1.5f, 3.4f), Engine::Vector3(2.4f, 1.0f, 2.4f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-90.0f)) *
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(28.0f)));
}
