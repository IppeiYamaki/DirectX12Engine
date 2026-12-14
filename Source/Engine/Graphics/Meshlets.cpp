#include "Engine/Graphics/Meshlets.h"

#include <array>
#include <cstddef>

#include "Engine/Utility/Assert.h"

namespace Engine {
    namespace {
        /// @brief 作っている途中のメッシュレット（表に入れる前の、頂点の番号の覚え）。
        struct OpenMeshlet {
            Meshlet m_meshlet;
            std::array<std::uint32_t, kMeshletMaxVertices> m_vertices{}; ///< このメッシュレットの頂点（Mesh の頂点の番号。m_meshlet.m_vertexCount 個）

            /// @brief 頂点の番号の局所の番号（無ければ kMeshletMaxVertices）。頂点は 64 個までなので、順に見る。
            [[nodiscard]] std::uint32_t FindLocalIndex(std::uint32_t vertexIndex) const {
                for (std::uint32_t local = 0; local < m_meshlet.m_vertexCount; ++local) {
                    if (m_vertices[local] == vertexIndex) {
                        return local;
                    }
                }
                return kMeshletMaxVertices;
            }
        };

        /// @brief 三角形をメッシュレットに足したときに増える頂点の数（同じ番号を 2 つ以上持つ三角形は、1 つに数える）。
        [[nodiscard]] std::uint32_t CountNewVertices(const OpenMeshlet& open, const std::array<std::uint32_t, 3>& triangle) {
            std::uint32_t count = 0;
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const std::uint32_t vertexIndex = triangle[corner];
                bool isNew = open.FindLocalIndex(vertexIndex) == kMeshletMaxVertices;
                for (std::size_t previous = 0; isNew && previous < corner; ++previous) {
                    isNew = triangle[previous] != vertexIndex;
                }
                count += isNew ? 1u : 0u;
            }
            return count;
        }

        /// @brief 作っている途中のメッシュレットを表に入れる（頂点の番号の表には、足すたびに書いてある）。
        void Close(OpenMeshlet& open, MeshletData& data) {
            ENGINE_ASSERT(open.m_meshlet.m_vertexCount > 0 && open.m_meshlet.m_triangleCount > 0, "an open meshlet must hold at least one triangle.");
            data.m_meshlets.push_back(open.m_meshlet);
            open = OpenMeshlet{};
        }
    } // namespace

    MeshletData BuildMeshlets(std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes) {
        MeshletData data;
        data.m_subMeshRanges.reserve(subMeshes.size());
        // 三角形 1 つが頂点を 3 つ使い、メッシュレット 1 つが三角形を 126 まで持つので、表の大きさはこの目安（多くても 1.5 倍ほど）
        data.m_triangles.reserve(indices.size() / 3);
        data.m_vertexIndices.reserve(indices.size() / 2);
        for (const SubMesh& subMesh : subMeshes) {
            ENGINE_ASSERT(static_cast<std::size_t>(subMesh.m_startIndex) + subMesh.m_indexCount <= indices.size() && subMesh.m_indexCount % 3 == 0, "the sub-mesh range must be checked by Mesh::Create.");
            MeshletRange range{ static_cast<std::uint32_t>(data.m_meshlets.size()), 0 };
            OpenMeshlet open;
            bool isOpen = false;
            const std::span<const std::uint32_t> subMeshIndices = indices.subspan(subMesh.m_startIndex, subMesh.m_indexCount);
            for (std::size_t first = 0; first + 2 < subMeshIndices.size(); first += 3) {
                const std::array<std::uint32_t, 3> triangle = { subMeshIndices[first], subMeshIndices[first + 1], subMeshIndices[first + 2] };
                // 今のメッシュレットに入らなければ（頂点か三角形が上限を超える）、区切って次を始める
                if (isOpen && (open.m_meshlet.m_vertexCount + CountNewVertices(open, triangle) > kMeshletMaxVertices || open.m_meshlet.m_triangleCount + 1 > kMeshletMaxTriangles)) {
                    Close(open, data);
                    isOpen = false;
                }
                if (!isOpen) {
                    open.m_meshlet.m_vertexOffset = static_cast<std::uint32_t>(data.m_vertexIndices.size());
                    open.m_meshlet.m_triangleOffset = static_cast<std::uint32_t>(data.m_triangles.size());
                    isOpen = true;
                }
                // 初めての頂点は、メッシュレットの頂点の表の終わりに足す（局所の番号は足した順）
                std::array<std::uint32_t, 3> local{};
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    std::uint32_t localIndex = open.FindLocalIndex(triangle[corner]);
                    if (localIndex == kMeshletMaxVertices) {
                        localIndex = open.m_meshlet.m_vertexCount++;
                        open.m_vertices[localIndex] = triangle[corner];
                        data.m_vertexIndices.push_back(triangle[corner]);
                    }
                    local[corner] = localIndex;
                }
                data.m_triangles.push_back(PackMeshletTriangle(local[0], local[1], local[2]));
                ++open.m_meshlet.m_triangleCount;
            }
            if (isOpen) {
                Close(open, data);
            }
            range.m_count = static_cast<std::uint32_t>(data.m_meshlets.size()) - range.m_first;
            data.m_subMeshRanges.push_back(range);
        }
        return data;
    }
} // namespace Engine
