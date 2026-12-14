#include "Game/Scenes/Demo/DemoOcclusionScene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 建物の格子（8 × 8 棟。1 区画 24 m、建物の幅 16 m、通りの幅 8 m）。
    constexpr std::size_t kBlockSide = 8;
    constexpr float kBlockPitch = 24.0f;
    constexpr float kBuildingWidth = 16.0f;
    /// @brief 建物の高さ（8〜26 m）。
    constexpr float kMinBuildingHeight = 8.0f;
    constexpr float kMaxBuildingHeight = 26.0f;
    /// @brief 小さな物の格子（1 組 50 × 50 = 2,500 個。通りの上だけに置く）。
    constexpr std::size_t kSmallSide = 50;
    /// @brief 小さな物の大きさ（0.6〜1.4 倍）。
    constexpr float kMinSmallScale = 0.6f;
    constexpr float kMaxSmallScale = 1.4f;

    const Engine::Vector3 kSunDirection(0.35f, -0.8f, 0.45f);

    /// @brief 決まった種の乱れ（0〜1。同じ番号なら、いつも同じ値）。
    float Hash01(std::uint32_t value) {
        value ^= value >> 16;
        value *= 0x7feb352dU;
        value ^= value >> 15;
        value *= 0x846ca68bU;
        value ^= value >> 16;
        return static_cast<float>(value & 0xFFFFFFU) / static_cast<float>(0x1000000U);
    }

    /// @brief 町の 1 辺の長さ（m）。
    constexpr float kTownExtent = static_cast<float>(kBlockSide) * kBlockPitch;
} // namespace

DemoOcclusionScene::DemoOcclusionScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Occlusion, context, L"遮蔽のカリング", L"1: 遮蔽のカリング（数はこの見出し）、2: 視錐台のカリング、3: 物の数（ふつう ⇄ 2 倍）") {}

PhotoRenderOverrides DemoOcclusionScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_isOcclusionCullingEnabled = m_isOcclusionCullingOn;
    overrides.m_isFrustumCullingEnabled = m_isFrustumCullingOn;
    return overrides;
}

void DemoOcclusionScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isOcclusionCullingOn = !m_isOcclusionCullingOn;
        break;
    case 1:
        m_isFrustumCullingOn = !m_isFrustumCullingOn;
        break;
    case 2:
        m_isManyObjects = !m_isManyObjects;
        ApplyObjectCount();
        break;
    default:
        return;
    }
    UpdateStatus();
}

void DemoOcclusionScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, 1.3f);
    sun.SetShadowDistance(90.0f);
    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.36f, 0.37f, 0.38f, 1.0f), 0.0f, 0.9f), Engine::Vector3::Zero(),
        Engine::Vector3(kTownExtent + 40.0f, 1.0f, kTownExtent + 40.0f));
    // 建物（色は 3 つを回す。Material は分け合う）
    const std::array<std::shared_ptr<Engine::Material>, 3> buildingMaterials = { MakePbr(Engine::Vector4(0.72f, 0.68f, 0.62f, 1.0f), 0.0f, 0.8f),
        MakePbr(Engine::Vector4(0.55f, 0.58f, 0.62f, 1.0f), 0.0f, 0.7f), MakePbr(Engine::Vector4(0.66f, 0.52f, 0.44f, 1.0f), 0.0f, 0.85f) };
    const float half = (static_cast<float>(kBlockSide) - 1.0f) * 0.5f;
    for (std::size_t z = 0; z < kBlockSide; ++z) {
        for (std::size_t x = 0; x < kBlockSide; ++x) {
            const auto seed = static_cast<std::uint32_t>(z * kBlockSide + x);
            const float height = kMinBuildingHeight + Hash01(seed * 3 + 7) * (kMaxBuildingHeight - kMinBuildingHeight);
            const Engine::Vector3 position((static_cast<float>(x) - half) * kBlockPitch, height * 0.5f, (static_cast<float>(z) - half) * kBlockPitch);
            CreateMeshObject(std::format("Building_{}_{}", x, z), meshes.m_cube, buildingMaterials[seed % buildingMaterials.size()], position,
                Engine::Vector3(kBuildingWidth, height, kBuildingWidth));
        }
    }
    BuildSmallObjects(0);
    BuildSmallObjects(1);
    ApplyObjectCount();
    SetCameraPoses({
        { Engine::Vector3(-kBlockPitch * 0.5f, 1.7f, -kTownExtent * 0.5f - 6.0f), Engine::Vector3(-kBlockPitch * 0.5f, 1.5f, 0.0f), 60.0f }, // 通りの高さ（遮蔽が多い）
        { Engine::Vector3(-70.0f, 9.0f, -70.0f), Engine::Vector3(0.0f, 2.0f, 0.0f), 55.0f },                                                 // 低い空（中くらい）
        { Engine::Vector3(0.0f, 150.0f, -60.0f), Engine::Vector3(0.0f, 0.0f, 0.0f), 50.0f },                                                 // 見下ろし（遮蔽が少ない）
    });
    UpdateStatus();
}

void DemoOcclusionScene::BuildSmallObjects(std::size_t setIndex) {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    const std::array<std::shared_ptr<Engine::Material>, 3> materials = { MakePbr(Engine::Vector4(0.85f, 0.42f, 0.28f, 1.0f), 0.0f, 0.45f),
        MakePbr(Engine::Vector4(0.28f, 0.48f, 0.82f, 1.0f), 0.0f, 0.4f), MakePbr(Engine::Vector4(0.86f, 0.8f, 0.36f, 1.0f), 0.0f, 0.5f) };
    const std::array<std::shared_ptr<Engine::Mesh>, 3> shapes = { meshes.m_sphere, meshes.m_torus, meshes.m_cube };
    const float pitch = kTownExtent / static_cast<float>(kSmallSide);
    const float offset = setIndex == 0 ? 0.25f : 0.75f;
    for (std::size_t z = 0; z < kSmallSide; ++z) {
        for (std::size_t x = 0; x < kSmallSide; ++x) {
            const auto seed = static_cast<std::uint32_t>((setIndex * kSmallSide + z) * kSmallSide + x);
            const float posX = (static_cast<float>(x) + offset) * pitch - kTownExtent * 0.5f;
            const float posZ = (static_cast<float>(z) + offset) * pitch - kTownExtent * 0.5f;
            // 建物の中（区画の中の建物の幅）は飛ばし、通りの上だけに置く
            const float localX = std::fmod(posX + kTownExtent * 0.5f, kBlockPitch) - kBlockPitch * 0.5f;
            const float localZ = std::fmod(posZ + kTownExtent * 0.5f, kBlockPitch) - kBlockPitch * 0.5f;
            if (std::fabs(localX) < kBuildingWidth * 0.5f + 0.8f && std::fabs(localZ) < kBuildingWidth * 0.5f + 0.8f) {
                continue;
            }
            const float scale = kMinSmallScale + Hash01(seed * 4 + 1) * (kMaxSmallScale - kMinSmallScale);
            const float yaw = Hash01(seed * 4 + 2) * Engine::Math::kPi * 2.0f;
            const std::size_t shape = seed % shapes.size();
            Engine::GameObject& object = CreateMeshObject(std::format("Small{}_{}_{}", setIndex, x, z), shapes[shape], materials[(seed / 3) % materials.size()],
                Engine::Vector3(posX, 0.5f * scale, posZ), Engine::Vector3(scale, scale, scale), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), yaw));
            if (setIndex == 1) {
                m_extraObjects.push_back(object.GetHandle());
            }
        }
    }
}

void DemoOcclusionScene::ApplyObjectCount() {
    for (const Engine::GameObjectHandle handle : m_extraObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(m_isManyObjects);
        }
    }
}

void DemoOcclusionScene::UpdateStatus() {
    ShowStatus(std::format(L"遮蔽のカリング {}、視錐台のカリング {}、物の数 {}", OnOff(m_isOcclusionCullingOn), OnOff(m_isFrustumCullingOn), m_isManyObjects ? L"2 倍" : L"ふつう"));
}
