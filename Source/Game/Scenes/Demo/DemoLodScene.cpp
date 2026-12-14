#include "Game/Scenes/Demo/DemoLodScene.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <span>

#include "Engine/Graphics/Material.h"
#include "Engine/Render/MaterialDebugView.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/LodGroup.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 格子の 1 辺の数と間隔（55 × 55 = 3,025 個、約 140 m 四方）。
    constexpr std::size_t kSide = 55;
    constexpr float kSpacing = 2.5f;
    /// @brief 格子からずらす量の最大（間隔に対する割合）。
    constexpr float kJitter = 0.3f;

    /// @brief 段の境（直径 ÷ 画面の高さ）。大きさ約 1.2 m の物で、段 0 は約 10 m まで、段 1 は約 30 m まで、その先は段 2（最後の境 0 なので消さない）。
    constexpr std::array<float, 3> kLodScreenHeights = { 0.12f, 0.04f, 0.0f };

    /// @brief キー 3 の LOD の品質の偏り。
    constexpr std::array<float, 3> kLodBiases = { 1.0f, 0.5f, 2.0f };

    /// @brief トーラスを立てる角度（寝かせたままだと、地面の高さから細い線に見える）。
    constexpr float kTorusTiltDegrees = 60.0f;

    const Engine::Vector3 kSunDirection(0.4f, -0.75f, 0.5f);

    /// @brief 決まった種の乱れ（0〜1。同じ番号なら、いつも同じ値）。
    float Hash01(std::uint32_t value) {
        value ^= value >> 16;
        value *= 0x7feb352dU;
        value ^= value >> 15;
        value *= 0x846ca68bU;
        value ^= value >> 16;
        return static_cast<float>(value & 0xFFFFFFU) / static_cast<float>(0x1000000U);
    }
} // namespace

DemoLodScene::DemoLodScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Lod, context, L"7 カリングと LOD",
          L"1: LOD の段の色分け、2: 視錐台のカリング（描く数と切った数はこの見出し）、3: LOD の品質の偏り（1 → 0.5 → 2）、4: 物の数（3,025 ⇄ 6,050）") {}

PhotoRenderOverrides DemoLodScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_materialDebugView = m_isLodColorOn ? Engine::GetDebugColorKeyView(Engine::kLodDebugColorKeySlot) : Engine::MaterialDebugView::None;
    overrides.m_isFrustumCullingEnabled = m_isFrustumCullingOn;
    overrides.m_lodBias = kLodBiases[m_lodBiasIndex];
    return overrides;
}

void DemoLodScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isLodColorOn = !m_isLodColorOn;
        break;
    case 1:
        m_isFrustumCullingOn = !m_isFrustumCullingOn;
        break;
    case 2:
        m_lodBiasIndex = (m_lodBiasIndex + 1) % kLodBiases.size();
        break;
    case 3:
        m_isManyObjects = !m_isManyObjects;
        ApplyObjectCount();
        break;
    default:
        return;
    }
    UpdateStatus();
}

void DemoLodScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, 1.3f);
    sun.SetShadowDistance(80.0f);
    const float extent = static_cast<float>(kSide) * kSpacing;
    CreateMeshObject("Ground", meshes.m_plane, MakePbr(Engine::Vector4(0.42f, 0.46f, 0.4f, 1.0f), 0.0f, 0.9f), Engine::Vector3::Zero(),
        Engine::Vector3(extent + 20.0f, 1.0f, extent + 20.0f));

    BuildSet(0);
    BuildSet(1);
    ApplyObjectCount();

    SetCameraPoses({
        { Engine::Vector3(0.0f, 1.6f, -72.0f), Engine::Vector3(0.0f, 1.0f, 0.0f), 50.0f },   // 地面の高さ（手前は細かく、奥ほど粗い段）
        { Engine::Vector3(0.0f, 55.0f, -95.0f), Engine::Vector3(0.0f, 0.0f, -10.0f), 50.0f }, // 見下ろし
        { Engine::Vector3(-110.0f, 14.0f, -110.0f), Engine::Vector3(0.0f, 0.0f, 0.0f), 40.0f }, // 遠く
    });
}

void DemoLodScene::BuildSet(std::size_t setIndex) {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    // 色は形ごとに 2 つ（Material は分け合う）
    const std::array<std::shared_ptr<Engine::Material>, 2> sphereMaterials = { MakePbr(Engine::Vector4(0.85f, 0.42f, 0.28f, 1.0f), 0.0f, 0.45f),
        MakePbr(Engine::Vector4(0.9f, 0.86f, 0.78f, 1.0f), 0.0f, 0.35f) };
    const std::array<std::shared_ptr<Engine::Material>, 2> torusMaterials = { MakePbr(Engine::Vector4(0.28f, 0.48f, 0.82f, 1.0f), 0.0f, 0.4f),
        MakePbr(Engine::Vector4(0.82f, 0.82f, 0.86f, 1.0f), 1.0f, 0.3f) };
    const float half = (static_cast<float>(kSide) - 1.0f) * 0.5f;
    // 後半の組は、格子を半分ずらす（最初の組の間に入る）
    const float offset = setIndex == 0 ? 0.0f : 0.5f;
    for (std::size_t z = 0; z < kSide; ++z) {
        for (std::size_t x = 0; x < kSide; ++x) {
            const auto seed = static_cast<std::uint32_t>((setIndex * kSide + z) * kSide + x);
            const float jitterX = (Hash01(seed * 4 + 0) * 2.0f - 1.0f) * kJitter;
            const float jitterZ = (Hash01(seed * 4 + 1) * 2.0f - 1.0f) * kJitter;
            const float yaw = Hash01(seed * 4 + 2) * Engine::Math::kPi * 2.0f;
            const float scale = 0.9f + Hash01(seed * 4 + 3) * 0.6f;
            const float posX = (static_cast<float>(x) - half + offset + jitterX) * kSpacing;
            const float posZ = (static_cast<float>(z) - half + offset + jitterZ) * kSpacing;
            const bool isTorus = ((x + z + setIndex) % 2) == 1;
            const std::size_t colorIndex = (seed / 2) % 2;

            Engine::GameObject* object = nullptr;
            if (isTorus) {
                const Engine::Quaternion rotation =
                    Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), yaw) * Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kTorusTiltDegrees));
                object = &CreateMeshObject(std::format("Torus{}_{}_{}", setIndex, x, z), meshes.m_lodToruses[0], torusMaterials[colorIndex],
                    Engine::Vector3(posX, 0.7f * scale, posZ), Engine::Vector3(scale, scale, scale), rotation);
                object->AddComponent<Engine::LodGroup>().SetLevels(std::span<const std::shared_ptr<Engine::Mesh>>(meshes.m_lodToruses));
            }
            else {
                object = &CreateMeshObject(std::format("Sphere{}_{}_{}", setIndex, x, z), meshes.m_lodSpheres[0], sphereMaterials[colorIndex],
                    Engine::Vector3(posX, 0.5f * scale, posZ), Engine::Vector3(scale, scale, scale), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), yaw));
                object->AddComponent<Engine::LodGroup>().SetLevels(std::span<const std::shared_ptr<Engine::Mesh>>(meshes.m_lodSpheres));
            }
            object->GetComponent<Engine::LodGroup>().SetLevelScreenHeights(kLodScreenHeights);
            if (setIndex == 1) {
                m_extraObjects.push_back(object->GetHandle());
            }
        }
    }
}

void DemoLodScene::ApplyObjectCount() {
    for (const Engine::GameObjectHandle handle : m_extraObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(m_isManyObjects);
        }
    }
}

void DemoLodScene::UpdateStatus() {
    ShowStatus(std::format(L"LOD の色分け {}、視錐台のカリング {}、LOD の偏り {}、物の数 {}", OnOff(m_isLodColorOn), OnOff(m_isFrustumCullingOn), kLodBiases[m_lodBiasIndex],
        m_isManyObjects ? L"6,050" : L"3,025"));
}
