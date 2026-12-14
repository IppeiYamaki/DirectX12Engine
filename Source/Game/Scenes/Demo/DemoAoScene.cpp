#include "Game/Scenes/Demo/DemoAoScene.h"

#include <array>
#include <cstddef>
#include <format>

#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 太陽（弱め）と環境光（明るめ。AO はこの光に掛かる）。
    const Engine::Vector3 kSunDirection(-0.35f, -0.85f, 0.4f);
    constexpr float kSunIntensity = 0.7f;
    constexpr Engine::Vector3 kAmbientColor(0.55f, 0.55f, 0.6f);
    /// @brief AO の半径（m）と強さ。
    constexpr float kAoRadius = 1.2f;
    constexpr float kAoStrength = 1.0f;
    /// @brief 部屋の色（明るい漆喰の色。暗くなる所が見えやすい）。
    constexpr Engine::Vector4 kRoomColor(0.86f, 0.84f, 0.8f, 1.0f);

    /// @brief 角に積む箱（位置は底の真ん中、大きさ、Y の回転）。
    struct StackedBox {
        Engine::Vector3 m_position;
        Engine::Vector3 m_size;
        float m_yaw;
    };
    const std::array<StackedBox, 6> kStackedBoxes = { {
        { Engine::Vector3(-2.35f, 0.0f, 2.35f), Engine::Vector3(1.2f, 1.0f, 1.2f), 0.0f },
        { Engine::Vector3(-1.05f, 0.0f, 2.4f), Engine::Vector3(1.0f, 0.8f, 1.0f), 0.12f },
        { Engine::Vector3(-2.4f, 0.0f, 1.1f), Engine::Vector3(0.9f, 0.6f, 0.9f), -0.2f },
        { Engine::Vector3(-2.3f, 1.0f, 2.3f), Engine::Vector3(0.9f, 0.8f, 0.9f), 0.25f },
        { Engine::Vector3(-1.1f, 0.8f, 2.4f), Engine::Vector3(0.6f, 0.5f, 0.6f), -0.35f },
        { Engine::Vector3(-2.2f, 1.8f, 2.4f), Engine::Vector3(0.55f, 0.45f, 0.55f), 0.5f },
    } };
} // namespace

DemoAoScene::DemoAoScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Ao, context, L"5 レイトレーシングの AO", L"1: 遮蔽（AO）　2: 太陽（消すと、環境光と AO の濃淡だけ）") {}

void DemoAoScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetAmbientColor(kAmbientColor);
    sun.SetShadowDistance(20.0f);
    m_sun = sun.GetGameObject().GetHandle();
    Engine::CameraComponent& camera = GetCamera();
    camera.SetAmbientOcclusionRadius(kAoRadius);
    camera.SetAmbientOcclusionStrength(kAoStrength);

    // 部屋の角: 床、奥の壁、左の壁（厚みのある箱。角で接する）
    CreateMeshObject("Floor", meshes.m_cube, MakePbr(kRoomColor, 0.0f, 0.9f), Engine::Vector3(0.5f, -0.1f, 0.5f), Engine::Vector3(7.0f, 0.2f, 7.0f));
    CreateMeshObject("BackWall", meshes.m_cube, MakePbr(kRoomColor, 0.0f, 0.9f), Engine::Vector3(0.5f, 2.0f, 3.1f), Engine::Vector3(7.0f, 4.0f, 0.2f));
    CreateMeshObject("LeftWall", meshes.m_cube, MakePbr(kRoomColor, 0.0f, 0.9f), Engine::Vector3(-3.1f, 2.0f, 0.5f), Engine::Vector3(0.2f, 4.0f, 7.0f));

    // 角に積んだ箱（木の色の違い）
    for (std::size_t i = 0; i < kStackedBoxes.size(); ++i) {
        const StackedBox& box = kStackedBoxes[i];
        const float shade = 0.55f + 0.07f * static_cast<float>(i % 3);
        CreateMeshObject(std::format("Box{}", i), meshes.m_cube, MakePbr(Engine::Vector4(shade, shade * 0.78f, shade * 0.55f, 1.0f), 0.0f, 0.75f),
            box.m_position + Engine::Vector3(0.0f, box.m_size.y * 0.5f, 0.0f), box.m_size, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), box.m_yaw));
    }

    // 床に立つ柱と、横に倒した柱（床と接する線の暗さ）
    for (std::size_t i = 0; i < 3; ++i) {
        const float x = 0.6f + static_cast<float>(i) * 1.1f;
        CreateMeshObject(std::format("Pillar{}", i), meshes.m_cylinder, MakePbr(kRoomColor, 0.0f, 0.8f), Engine::Vector3(x, 1.2f, 1.4f - static_cast<float>(i) * 0.5f),
            Engine::Vector3(0.45f, 2.4f, 0.45f));
    }
    CreateMeshObject("LyingPillar", meshes.m_cylinder, MakePbr(kRoomColor, 0.0f, 0.8f), Engine::Vector3(1.2f, 0.25f, -0.9f), Engine::Vector3(0.5f, 2.2f, 0.5f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3(0.0f, 0.0f, 1.0f), 1.5708f) * Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), 0.3f));
    CreateMeshObject("Ball", meshes.m_sphere, MakePbr(Engine::Vector4(0.7f, 0.25f, 0.2f, 1.0f), 0.0f, 0.5f), Engine::Vector3(-0.4f, 0.4f, 0.2f),
        Engine::Vector3(0.8f, 0.8f, 0.8f));

    SetCameraPoses({
        { Engine::Vector3(2.6f, 2.4f, -3.8f), Engine::Vector3(-0.9f, 0.9f, 1.6f), 55.0f },
        { Engine::Vector3(0.2f, 1.2f, -1.4f), Engine::Vector3(-2.0f, 0.6f, 2.2f), 50.0f },
    });
    ApplyState();
}

void DemoAoScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isAoOn = !m_isAoOn;
    }
    else if (index == 1) {
        m_isSunOn = !m_isSunOn;
    }
    else {
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"遮蔽（AO） {}　太陽 {}", OnOff(m_isAoOn), OnOff(m_isSunOn)));
}

void DemoAoScene::ApplyState() {
    GetCamera().SetAmbientOcclusionEnabled(m_isAoOn);
    // 太陽は、強さを 0 にして消す（LightComponent を止めると、その環境光も無くなるため）
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        sun->GetComponent<Engine::LightComponent>().SetIntensity(m_isSunOn ? kSunIntensity : 0.0f);
    }
}
