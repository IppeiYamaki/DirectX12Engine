#include "Game/Scenes/Demo/DemoMsaaScene.h"

#include <cstddef>
#include <format>
#include <memory>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    constexpr std::string_view kLatticeTexturePath = "Textures/Lattice.png";
    const Engine::Vector3 kSunDirection(0.5f, -0.7f, 0.5f);
    /// @brief 斜めの棒の柵: 棒の数（片方の向き）、間隔、太さ、長さ、傾き（度）。
    constexpr std::size_t kBarCount = 9;
    constexpr float kBarSpacing = 0.32f;
    constexpr float kBarThickness = 0.025f;
    constexpr float kBarLength = 2.6f;
    constexpr float kBarTiltDegrees = 32.0f;
    /// @brief 少しだけ傾けた薄い板の数と、傾き（度。水平に近い縁ほど、段の幅が広いぎざぎざになる）。
    constexpr std::size_t kSlatCount = 5;
    constexpr float kSlatTiltStepDegrees = 3.5f;
} // namespace

DemoMsaaScene::DemoMsaaScene(const PhotoContext& context) : PhotoScene(PhotoSceneId::Msaa, context, L"9 MSAA", L"1: MSAA（4x ⇄ なし）　2: FXAA") {}

PhotoRenderOverrides DemoMsaaScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_msaaSampleCount = m_isMsaaOn ? 4u : 1u;
    return overrides;
}

void DemoMsaaScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isMsaaOn = !m_isMsaaOn;
    }
    else if (index == 1) {
        m_isFxaaOn = !m_isFxaaOn;
        GetCamera().SetFxaaEnabled(m_isFxaaOn);
    }
    else {
        return;
    }
    ShowStatus(std::format(L"MSAA {}　FXAA {}", m_isMsaaOn ? L"4x" : L"なし（1x）", OnOff(m_isFxaaOn)));
}

void DemoMsaaScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::LightComponent& sun = CreateSun(kSunDirection, 1.6f);
    sun.SetShadowDistance(20.0f);
    GetCamera().SetFxaaEnabled(m_isFxaaOn);

    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.72f, 0.72f, 0.7f, 1.0f), 0.0f, 0.9f), Engine::Vector3::Zero(), Engine::Vector3(40.0f, 1.0f, 40.0f));

    // 斜めの細い棒を組んだ柵（暗い色。明るい地面と空を背にする）。右上がりと右下がりを、奥行きを少しずらして重ねる
    const auto barMaterial = MakePbr(Engine::Vector4(0.08f, 0.08f, 0.1f, 1.0f), 0.0f, 0.6f);
    for (std::size_t direction = 0; direction < 2; ++direction) {
        const float tilt = Engine::Math::ToRadians(direction == 0 ? kBarTiltDegrees : -kBarTiltDegrees);
        for (std::size_t i = 0; i < kBarCount; ++i) {
            const float x = -2.4f + (static_cast<float>(i) - static_cast<float>(kBarCount - 1) * 0.5f) * kBarSpacing;
            CreateMeshObject(std::format("Bar{}_{}", direction, i), meshes.m_cube, barMaterial,
                Engine::Vector3(x, 1.15f, 0.6f + 0.03f * static_cast<float>(direction)), Engine::Vector3(kBarThickness, kBarLength, kBarThickness),
                Engine::Quaternion::FromAxisAngle(Engine::Vector3(0.0f, 0.0f, 1.0f), tilt));
        }
    }

    // 少しだけ傾けた薄い板（白。暗い壁を背にする）
    CreateMeshObject("DarkWall", meshes.m_cube, MakePbr(Engine::Vector4(0.1f, 0.11f, 0.14f, 1.0f), 0.0f, 0.9f), Engine::Vector3(1.9f, 1.4f, 1.6f), Engine::Vector3(3.2f, 2.8f, 0.2f));
    const auto slatMaterial = MakePbr(Engine::Vector4(0.95f, 0.95f, 0.93f, 1.0f), 0.0f, 0.5f);
    for (std::size_t i = 0; i < kSlatCount; ++i) {
        const float tilt = Engine::Math::ToRadians(kSlatTiltStepDegrees * static_cast<float>(i + 1));
        CreateMeshObject(std::format("Slat{}", i), meshes.m_cube, slatMaterial, Engine::Vector3(1.9f, 0.45f + 0.5f * static_cast<float>(i), 1.2f),
            Engine::Vector3(2.4f, 0.03f, 0.3f), Engine::Quaternion::FromAxisAngle(Engine::Vector3(0.0f, 0.0f, 1.0f), tilt));
    }

    // 切り抜きの格子の箱（MSAA では、切り抜きの縁もアルファ・トゥ・カバレッジでなめらかになる）
    auto latticeMaterial = MakeLit(Engine::Vector4(0.95f, 0.95f, 0.92f, 1.0f));
    latticeMaterial->SetBaseColorTexture(assets.LoadTexture(kLatticeTexturePath));
    latticeMaterial->SetAlphaMode(Engine::AlphaMode::Cutout);
    latticeMaterial->SetDoubleSided(true);
    CreateMeshObject("LatticeCube", meshes.m_cube, std::move(latticeMaterial), Engine::Vector3(-0.2f, 0.55f, -0.6f), Engine::Vector3(1.1f, 1.1f, 1.1f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(24.0f)));

    // 輪郭線の付いた Toon の球と、空を背にした暗いトーラス（曲がった縁）
    auto toonMaterial = MakeToon(Engine::Vector4(0.95f, 0.6f, 0.3f, 1.0f));
    toonMaterial->SetOutlineEnabled(true);
    toonMaterial->SetOutlineColor(Engine::Vector4(0.05f, 0.04f, 0.04f, 1.0f));
    toonMaterial->SetOutlineSize(2.5f);
    CreateMeshObject("ToonBall", meshes.m_sphere, std::move(toonMaterial), Engine::Vector3(0.9f, 0.45f, -1.0f), Engine::Vector3(0.9f, 0.9f, 0.9f));
    CreateMeshObject("Torus", meshes.m_torus, MakePbr(Engine::Vector4(0.12f, 0.2f, 0.45f, 1.0f), 0.0f, 0.35f), Engine::Vector3(-0.6f, 2.3f, 1.0f),
        Engine::Vector3(1.2f, 1.2f, 1.2f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(70.0f)));

    // 人形の置き場所（カメラの近く）
    CreateDollSlot("DollSlot_Close", Engine::Vector3(2.0f, 0.0f, -1.4f), Engine::Vector3(0.4f, 0.0f, -4.5f));

    SetCameraPoses({
        { Engine::Vector3(0.2f, 1.5f, -4.4f), Engine::Vector3(0.0f, 1.0f, 0.4f), 42.0f },
        { Engine::Vector3(-1.6f, 1.3f, -1.6f), Engine::Vector3(-2.4f, 1.2f, 0.6f), 35.0f },
        { Engine::Vector3(1.4f, 1.2f, -1.4f), Engine::Vector3(1.9f, 1.3f, 1.2f), 35.0f },
    });
}
