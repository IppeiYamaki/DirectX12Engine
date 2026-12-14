#include "Game/Photo/PhotoKit.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MeshPrimitives.h"

namespace {
    /// @brief 球とトーラスと円柱の周りの分け方（近くから撮るので、既定より細かくする）。
    constexpr std::uint32_t kPhotoMeshSegments = 64;
    /// @brief トーラスの輪の中心の半径と、輪の太さの半径。
    constexpr float kTorusMajorRadius = 0.5f;
    constexpr float kTorusMinorRadius = 0.2f;
    /// @brief LOD の段の分け方（段 0 から粗い順。粗い段は角が見え、色分けなしでも段の違いが分かる）。
    constexpr std::array<std::uint32_t, 3> kLodSegments = { 48, 16, 6 };
} // namespace

std::optional<PhotoMeshes> TryCreatePhotoMeshes(Engine::GraphicsDevice& device) {
    PhotoMeshes meshes;
    meshes.m_cube = Engine::CreateCubeMesh(device);
    meshes.m_sphere = Engine::CreateSphereMesh(device, 0.5f, kPhotoMeshSegments);
    meshes.m_cylinder = Engine::CreateCylinderMesh(device, 0.5f, 1.0f, kPhotoMeshSegments);
    meshes.m_torus = Engine::CreateTorusMesh(device, kTorusMajorRadius, kTorusMinorRadius, kPhotoMeshSegments);
    meshes.m_plane = Engine::CreatePlaneMesh(device);
    for (const std::shared_ptr<Engine::Mesh>* mesh : { &meshes.m_cube, &meshes.m_sphere, &meshes.m_cylinder, &meshes.m_torus, &meshes.m_plane }) {
        if (*mesh == nullptr) {
            return std::nullopt;
        }
    }
    for (std::size_t level = 0; level < kLodSegments.size(); ++level) {
        meshes.m_lodSpheres[level] = Engine::CreateSphereMesh(device, 0.5f, kLodSegments[level]);
        meshes.m_lodToruses[level] = Engine::CreateTorusMesh(device, kTorusMajorRadius, kTorusMinorRadius, kLodSegments[level]);
        if (meshes.m_lodSpheres[level] == nullptr || meshes.m_lodToruses[level] == nullptr) {
            return std::nullopt;
        }
    }
    return meshes;
}
