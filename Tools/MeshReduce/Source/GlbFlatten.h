#pragma once

// 焼き込みと溶接の段の関数と、その結果の型（形の FlatMesh と数の FlattenStats）を置く（CPP-HDR-005 から外す訳: 段ごとのヘッダにし、段の関数と
// 結果の型を一緒に見られるようにするため。ほかの段のヘッダも同じ形）。

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "GlbDocument.h"
#include "MeshReduceSettings.h"

namespace MeshReduce {
    /// @brief 焼き込んだ後の 1 つの頂点（位置・法線・UV。Engine の VertexPositionNormalTexture と同じ並びの値）。
    struct FlatVertex final {
        std::array<float, 3> m_position{};
        std::array<float, 3> m_normal{};
        std::array<float, 2> m_texCoord{};

        [[nodiscard]] bool operator==(const FlatVertex& other) const = default;
    };

    /// @brief 焼き込んだ後の 1 つのサブメッシュ（同じ材質の部分をまとめた物。FlatMesh::m_indices の範囲）。
    struct FlatSubMesh final {
        std::uint32_t m_indexStart = 0;
        std::uint32_t m_indexCount = 0;
        std::uint32_t m_material = 0; ///< FlatMesh::m_materials の番号
    };

    /// @brief 焼き込み・向き直し・大きさ合わせ・溶接の後の形（1 つの座標の頂点と、材質ごとのサブメッシュ）。
    /// @note  頂点はサブメッシュごとに分けて並べる（2 つのサブメッシュが同じ頂点を使わない）。サブメッシュの中のインデックスは、
    ///        全体の頂点の番号（FlatMesh::m_vertices の番号）。
    struct FlatMesh final {
        std::vector<FlatVertex> m_vertices;
        std::vector<std::uint32_t> m_indices;
        std::vector<FlatSubMesh> m_subMeshes;
        std::vector<GlbMaterial> m_materials;       ///< 使う材質（値の同じ材質を 1 つにまとめ、画像の番号を同じバイトの画像の最初の番号にそろえた物。使う順）
        std::array<double, 3> m_boundsMin{};        ///< 箱の小さい角（m）
        std::array<double, 3> m_boundsMax{};        ///< 箱の大きい角（m）
    };

    /// @brief 焼き込みの数（報告用）。
    struct FlattenStats final {
        std::size_t m_drawnPrimitiveCount = 0;           ///< 描くシーンで描かれる部分の数（節が同じメッシュを 2 回使えば 2 回数える）
        std::size_t m_inputVertexCount = 0;              ///< 焼き込んだ頂点の数（溶接の前）
        std::size_t m_weldedVertexCount = 0;             ///< 溶接の後の頂点の数
        std::size_t m_inputTriangleCount = 0;            ///< 焼き込んだ三角形の数
        std::size_t m_triangleCount = 0;                 ///< インデックスの重なった三角形を捨てた後の三角形の数
        std::size_t m_mirroredPrimitiveCount = 0;        ///< 裏返しの変換（行列式が負）で、三角形の向きを直した部分の数
        std::size_t m_generatedNormalPrimitiveCount = 0; ///< 法線が無く、面から作った部分の数
        std::size_t m_missingTexCoordPrimitiveCount = 0; ///< UV が無く、0 にした部分の数
        std::size_t m_vertexColorPrimitiveCount = 0;     ///< 頂点の色（COLOR_0）を持ち、その色を捨てた部分の数（描く部分だけ。捨てた部分は数えない）
        std::size_t m_otherTexCoordPrimitiveCount = 0;   ///< 材質が使わない UV の組（TEXCOORD_1 から先）を持ち、それを捨てた部分の数（同上）
        std::size_t m_tangentPrimitiveCount = 0;         ///< 接線（TANGENT）を持ち、それを捨てた部分の数（同上）
        std::size_t m_inputMaterialCount = 0;            ///< 使っていた材質の数（既定の材質を含む。まとめる前。捨てた部分の材質は数えない）
        std::size_t m_droppedPrimitiveCount = 0;         ///< --drop-material で捨てた部分の数
        std::size_t m_droppedTriangleCount = 0;          ///< --drop-material で捨てた三角形の数
        std::vector<std::string> m_unmatchedDropNames;   ///< --drop-material の名前のうち、どの部分の材質にも当たらなかった物（書き間違いの見つけ用）
        std::array<double, 3> m_droppedSize{};           ///< 捨てた部分の箱の大きさ（向き直しの後、長さ合わせの後。m。見本の立方体の大きさから実寸を出す手がかり）
        std::array<double, 3> m_sizeBeforeScale{};       ///< 長さを合わせる前の箱の大きさ（向き直しの後。m）
        double m_scale = 1.0;                            ///< --length か --reference-size で掛けた拡大（合わせなければ 1）
    };

    /// @brief 描くシーンの節を辿って節の変換を頂点に焼き、向き直し（--up と --forward）と大きさ合わせ（--length）をし、
    ///        同じ材質の部分を 1 つのサブメッシュにまとめ、サブメッシュの中で同じ値の頂点を 1 つにする（溶接）。
    ///        材質の名前が --drop-material の名前と同じ部分は捨てる（写真のモデルに付いている色と大きさの見本の立方体など。箱の大きさにも入れない）。
    ///        --reference-size は、捨てた部分の箱の長い辺がその長さになるように、全体を同じ倍率で拡大する（見本の本当の大きさから実寸にする）。
    /// @param model      読んだモデル（スキン、モーフ、アニメーションの無い物。あれば Error で断る）
    /// @param settings   向きと長さの設定
    /// @param outStats   数（報告用）
    /// @return できなければ std::nullopt（Error のログに理由を出す。節の輪、TEXCOORD_1 を使う材質、頂点が多すぎるなど）
    /// @note  法線は、変換の 3 × 3 の逆の転置で回して長さ 1 に直す。法線の無い部分は、面の法線を面積で重み付けして足して作る。
    ///        UV の無い部分は 0 にする。溶接は、位置・法線・UV のビットが全部同じ頂点だけをまとめる（-0 と +0 は同じに見る）。
    [[nodiscard]] std::optional<FlatMesh> TryFlattenModel(const GlbModel& model, const ReduceSettings& settings, FlattenStats& outStats);
} // namespace MeshReduce
