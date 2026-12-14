#include "Game/Scenes/Demo/DemoRecordingScene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 並べる数（1 辺）と間隔。
    constexpr std::size_t kSide = 50;
    constexpr float kSpacing = 1.1f;
    const Engine::Vector3 kSunDirection(0.45f, -0.7f, 0.55f);
} // namespace

DemoRecordingScene::DemoRecordingScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Recording, context, L"3 複数スレッドの記録", L"1: 並べて記録する（影の束をワーカーで）") {}

PhotoRenderOverrides DemoRecordingScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_isParallelRecordingEnabled = m_isParallelRecordingOn;
    return overrides;
}

void DemoRecordingScene::OnVariantKey(std::size_t index) {
    if (index != 0) {
        return;
    }
    m_isParallelRecordingOn = !m_isParallelRecordingOn;
    ShowStatus(std::format(L"並べて記録する {}（「デバッグ」の窓の「描画の時間」で、区切りごとの時間を見る）", OnOff(m_isParallelRecordingOn)));
}

void DemoRecordingScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, 1.4f);
    sun.SetShadowDistance(60.0f);

    const float extent = static_cast<float>(kSide) * kSpacing;
    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.55f, 0.56f, 0.58f, 1.0f), 0.0f, 0.85f), Engine::Vector3::Zero(),
        Engine::Vector3(extent + 6.0f, 1.0f, extent + 6.0f));

    // 形と色は 3 つずつ回す（Material は形ごとに分け合う。描く要求は物の数だけ積まれる）
    const std::array<std::shared_ptr<Engine::Mesh>, 3> shapes = { meshes.m_cube, meshes.m_sphere, meshes.m_cylinder };
    const std::array<std::shared_ptr<Engine::Material>, 3> materials = { MakePbr(Engine::Vector4(0.8f, 0.35f, 0.25f, 1.0f), 0.0f, 0.5f),
        MakePbr(Engine::Vector4(0.9f, 0.9f, 0.92f, 1.0f), 1.0f, 0.3f), MakePbr(Engine::Vector4(0.25f, 0.45f, 0.8f, 1.0f), 0.0f, 0.4f) };
    const float half = (static_cast<float>(kSide) - 1.0f) * 0.5f;
    for (std::size_t z = 0; z < kSide; ++z) {
        for (std::size_t x = 0; x < kSide; ++x) {
            const std::size_t kind = (x + z * 2) % shapes.size();
            // 高さを少しずつ変え、波の形にする（同じ並びでも、上から見て単調にならない）
            const float height = 0.5f + 0.35f * std::sin(static_cast<float>(x) * 0.35f) * std::cos(static_cast<float>(z) * 0.27f);
            const Engine::Vector3 position((static_cast<float>(x) - half) * kSpacing, height * 0.5f, (static_cast<float>(z) - half) * kSpacing);
            CreateMeshObject(std::format("Item{}_{}", x, z), shapes[kind], materials[kind], position, Engine::Vector3(0.7f, height, 0.7f));
        }
    }

    SetCameraPoses({ { Engine::Vector3(-22.0f, 16.0f, -30.0f), Engine::Vector3(2.0f, 0.0f, 4.0f), 45.0f } });
}
