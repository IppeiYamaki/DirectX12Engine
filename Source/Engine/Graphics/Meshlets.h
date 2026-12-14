#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "Engine/Graphics/Mesh.h"

namespace Engine {
    /// @brief メッシュレット 1 つの頂点と三角形の上限（HLSL の MESHLET_MAX_VERTICES と MESHLET_MAX_TRIANGLES（Common.hlsli）と同じ値にする。BuildMeshlets の区切りと、
    ///        OutlineMS の出力の配列の大きさ。128 スレッドのグループが、頂点と三角形を 1 回ずつで書ける数。メッシュシェーダーで広く勧められる目安）。
    inline constexpr std::uint32_t kMeshletMaxVertices = 64;
    inline constexpr std::uint32_t kMeshletMaxTriangles = 126;
    // OutlineMS / OutlineSkinnedMS は numthreads(128) のスレッドが頂点と三角形を 1 回ずつ書く（ループは無い）ので 128 以下。局所の番号を 8 ビットに詰める（PackMeshletTriangle）
    // ので 256 以下も要るが、128 以下に含まれる。Meshlet.hlsli の _Static_assert と対（HLSL の値だけを変えてもビルドで止まる）
    static_assert(kMeshletMaxVertices >= 1 && kMeshletMaxVertices <= 128 && kMeshletMaxTriangles >= 1 && kMeshletMaxTriangles <= 128, "the mesh shaders write each vertex and triangle once with 128 threads.");

    /// @brief メッシュシェーダーが引くバッファの枡の番号で「無い」を表す値（MeshletCB の欄（ShaderConstants.h）と HLSL の MESHLET_NO_BUFFER（Common.hlsli）と同じ値にする）。
    ///        倍率を持たない Mesh の倍率は 1.0、差分の無い物の差分は 0 として読まれる。
    inline constexpr std::uint32_t kMeshletNoBuffer = 0xFFFFFFFFu;

    /// @brief メッシュレット 1 つ（Meshlet.hlsli の Meshlet と同じ 16 バイト。頂点の番号の表と三角形の表の中の、このメッシュレットの範囲）。
    struct Meshlet {
        std::uint32_t m_vertexOffset = 0;   ///< 頂点の番号の表（MeshletData::m_vertexIndices）の中の、このメッシュレットの頭
        std::uint32_t m_vertexCount = 0;    ///< 頂点の数（1〜kMeshletMaxVertices）
        std::uint32_t m_triangleOffset = 0; ///< 三角形の表（MeshletData::m_triangles）の中の、このメッシュレットの頭
        std::uint32_t m_triangleCount = 0;  ///< 三角形の数（1〜kMeshletMaxTriangles）
    };
    static_assert(sizeof(Meshlet) == 16, "Meshlet must match the 16-byte layout that Meshlet.hlsli reads.");

    /// @brief サブメッシュ 1 つ分のメッシュレットの範囲（MeshletData::m_meshlets の番号）。
    struct MeshletRange {
        std::uint32_t m_first = 0; ///< 最初のメッシュレットの番号
        std::uint32_t m_count = 0; ///< メッシュレットの数（三角形の無いサブメッシュは 0）
    };

    /// @brief BuildMeshlets の結果（MeshletResources が 1 本のバッファに写し、OutlineMS が Bindless で読む）。
    struct MeshletData {
        std::vector<Meshlet> m_meshlets;            ///< メッシュレットの表（サブメッシュの順、その中はインデックスの順）
        std::vector<std::uint32_t> m_vertexIndices; ///< メッシュレットの頂点 → Mesh の頂点の番号（メッシュレットごとに、使う頂点を初めて現れた順に 1 回ずつ）
        std::vector<std::uint32_t> m_triangles;     ///< 三角形（メッシュレットの中の局所の番号 3 つを PackMeshletTriangle で詰めた物。インデックスの順のまま）
        std::vector<MeshletRange> m_subMeshRanges;  ///< サブメッシュごとの範囲（表の番号 = サブメッシュの番号）
    };

    /// @brief 三角形の局所の番号 3 つ（それぞれ kMeshletMaxVertices 未満）を 1 つの 32 ビットに詰める（Meshlet.hlsli の UnpackMeshletTriangle と対）。
    [[nodiscard]] constexpr std::uint32_t PackMeshletTriangle(std::uint32_t index0, std::uint32_t index1, std::uint32_t index2) noexcept { return index0 | (index1 << 8) | (index2 << 16); }

    /// @brief インデックスを、サブメッシュごとにメッシュレットに分ける（純粋な関数。GPU には触れない。Mesh::Create が、メッシュシェーダーのある GPU でだけ呼ぶ）。
    /// @param indices   32 ビットのインデックス（3 つで 1 つの三角形）
    /// @param subMeshes サブメッシュの表（最初のインデックスと数。範囲が indices の中で、数が 3 の倍数であることは、呼ぶ側（Mesh::Create）が確かめてある）
    /// @return メッシュレットの表と、頂点の番号の表と、三角形の表と、サブメッシュごとの範囲
    /// @note  分け方: サブメッシュの三角形をインデックスの順に見て、今のメッシュレットに足すと頂点が kMeshletMaxVertices か三角形が kMeshletMaxTriangles を超える所で
    ///        区切る（並べ替えはしない。頂点を同じ番号で 2 回数えない）。三角形の順がインデックスの順のままなので、メッシュシェーダーで描いた絵の混ざり方が、
    ///        頂点シェーダー（DrawIndexedInstanced）の絵と同じになる。空間でまとめる良い分け方（DirectXMesh の ComputeMeshlets）は使わない（自作。見本のために簡単な形にする）。
    ///        同じ番号を 2 つ以上持つ（つぶれた）三角形も、そのまま 1 つの三角形として入れる。頂点の数より大きい番号は確かめない（Mesh のバッファの生の SRV は頂点の数の
    ///        大きさで作るので、範囲の外は 0 を返す。リングから読む頂点モーフの差分だけは、MeshletCB に書いた列の大きさでシェーダーが止める）。
    [[nodiscard]] MeshletData BuildMeshlets(std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes);
} // namespace Engine
