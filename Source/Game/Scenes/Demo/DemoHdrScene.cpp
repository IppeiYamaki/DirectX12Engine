#include "Game/Scenes/Demo/DemoHdrScene.h"

#include <array>
#include <format>
#include <memory>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Render/ToneMappingMode.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 出口の曲線の 3 通り（数字のキー 1・2・3 の順）と、状態の文に出す名前。
    constexpr std::array<Engine::ToneMappingMode, 3> kModes = { Engine::ToneMappingMode::None, Engine::ToneMappingMode::Shoulder, Engine::ToneMappingMode::Filmic };
    constexpr std::array<const wchar_t*, 3> kModeLabels = { L"切るだけ", L"肩", L"S 字" };

    /// @brief 太陽の向きと強さ（白い板が 1 を大きく超える明るさになる強さ）。
    const Engine::Vector3 kSunDirection(0.55f, -0.62f, 0.56f);
    constexpr float kSunIntensity = 3.0f;
    /// @brief 露出（3 通りとも同じ）。
    constexpr float kExposure = 1.0f;
    /// @brief 発光の球の強さ（左から右へ強くなる）と色。
    constexpr std::array<float, 3> kOrbStrengths = { 3.0f, 8.0f, 20.0f };
    constexpr Engine::Vector3 kOrbColor(1.0f, 0.62f, 0.28f);
} // namespace

DemoHdrScene::DemoHdrScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Hdr, context, L"7 線形の色と HDR", L"1: 切るだけ　2: 肩　3: S 字（出口の曲線）　4: ブルーム") {}

void DemoHdrScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowDistance(30.0f);
    GetCamera().SetExposure(kExposure);

    // 地面（明るい砂の色。日なたは 1 を超える）
    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.7f, 0.66f, 0.58f, 1.0f), 0.0f, 0.85f), Engine::Vector3(0.0f, 0.0f, 3.0f),
        Engine::Vector3(40.0f, 1.0f, 40.0f));

    // 左: 暗い所。屋根と 3 枚の壁の小屋の中に、色の違う箱（陰の中で、環境光だけを受ける）
    const Engine::Vector4 wallColor(0.45f, 0.42f, 0.4f, 1.0f);
    CreateMeshObject("ShedRoof", meshes.m_cube, MakePbr(wallColor, 0.0f, 0.9f), Engine::Vector3(-2.6f, 2.3f, 1.2f), Engine::Vector3(3.6f, 0.15f, 3.4f));
    CreateMeshObject("ShedBack", meshes.m_cube, MakePbr(wallColor, 0.0f, 0.9f), Engine::Vector3(-2.6f, 1.15f, 2.85f), Engine::Vector3(3.6f, 2.3f, 0.12f));
    CreateMeshObject("ShedLeft", meshes.m_cube, MakePbr(wallColor, 0.0f, 0.9f), Engine::Vector3(-4.35f, 1.15f, 1.2f), Engine::Vector3(0.12f, 2.3f, 3.4f));
    CreateMeshObject("ShedRight", meshes.m_cube, MakePbr(wallColor, 0.0f, 0.9f), Engine::Vector3(-0.85f, 1.15f, 1.9f), Engine::Vector3(0.12f, 2.3f, 2.0f));
    CreateMeshObject("ShedBoxRed", meshes.m_cube, MakePbr(Engine::Vector4(0.7f, 0.18f, 0.12f, 1.0f), 0.0f, 0.6f), Engine::Vector3(-3.3f, 0.35f, 1.8f),
        Engine::Vector3(0.7f, 0.7f, 0.7f));
    CreateMeshObject("ShedBoxBlue", meshes.m_cube, MakePbr(Engine::Vector4(0.15f, 0.3f, 0.7f, 1.0f), 0.0f, 0.6f), Engine::Vector3(-2.3f, 0.25f, 1.4f),
        Engine::Vector3(0.5f, 0.5f, 0.5f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), 0.5f));
    CreateMeshObject("ShedBoxGreen", meshes.m_cube, MakePbr(Engine::Vector4(0.2f, 0.55f, 0.25f, 1.0f), 0.0f, 0.6f), Engine::Vector3(-3.4f, 0.95f, 1.8f),
        Engine::Vector3(0.45f, 0.5f, 0.45f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), -0.3f));

    // 右: とても明るい物。太陽を正面に受ける白い板（傾けて光に向ける）と、強さの違う発光の球、太陽を映す滑らかな金属の球
    const Engine::Vector3 boardNormal = -kSunDirection.Normalized();
    CreateMeshObject("SunlitBoard", meshes.m_plane, MakePbr(Engine::Vector4(0.95f, 0.95f, 0.95f, 1.0f), 0.0f, 0.5f), Engine::Vector3(2.2f, 1.2f, 2.0f),
        Engine::Vector3(1.6f, 1.0f, 1.6f), Engine::Quaternion::FromTo(Engine::Vector3::Up(), boardNormal));
    for (std::size_t i = 0; i < kOrbStrengths.size(); ++i) {
        auto material = MakePbr(Engine::Vector4(0.08f, 0.08f, 0.08f, 1.0f), 0.0f, 0.4f);
        material->SetEmissiveColor(kOrbColor);
        material->SetEmissionStrength(kOrbStrengths[i]);
        CreateMeshObject(std::format("Orb{}", i), meshes.m_sphere, std::move(material), Engine::Vector3(0.4f + static_cast<float>(i) * 0.75f, 0.3f, 0.2f),
            Engine::Vector3(0.55f, 0.55f, 0.55f));
    }
    CreateMeshObject("ChromeBall", meshes.m_sphere, MakePbr(Engine::Vector4(0.95f, 0.95f, 0.95f, 1.0f), 1.0f, 0.05f), Engine::Vector3(3.6f, 0.6f, 0.6f),
        Engine::Vector3(1.2f, 1.2f, 1.2f));

    SetCameraPoses({ { Engine::Vector3(0.2f, 1.7f, -5.2f), Engine::Vector3(0.0f, 0.9f, 1.4f), 50.0f } });
    ApplyState(false);
}

void DemoHdrScene::OnVariantKey(std::size_t index) {
    if (index < kModes.size()) {
        m_modeIndex = index;
    }
    else {
        m_isBloomOn = !m_isBloomOn;
    }
    ApplyState(true);
}

void DemoHdrScene::ApplyState(bool showStatus) {
    Engine::CameraComponent& camera = GetCamera();
    camera.SetToneMappingMode(kModes[m_modeIndex]);
    camera.SetBloomEnabled(m_isBloomOn);
    if (showStatus) {
        ShowStatus(std::format(L"出口の曲線: {}　ブルーム {}", kModeLabels[m_modeIndex], OnOff(m_isBloomOn)));
    }
}
