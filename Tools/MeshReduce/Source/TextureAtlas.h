#pragma once

// テクスチャの枚のまとめの段の関数と、その結果の型を置く（CPP-HDR-005 から外す訳: 段ごとのヘッダにし、段の関数と結果の型を一緒に見られるようにするため）。

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "GlbDocument.h"
#include "GlbFlatten.h"
#include "MeshReduceSettings.h"

namespace MeshReduce {
    class TextureShrinker;

    /// @brief テクスチャの枚のまとめの 1 つの組の報告。
    struct PageMergeReport final {
        std::size_t m_pageCount = 0;      ///< まとめた枚（材質）の数
        std::uint32_t m_columns = 0;      ///< 並べた格子の列
        std::uint32_t m_rows = 0;         ///< 並べた格子の行
        std::uint32_t m_atlasWidth = 0;   ///< まとめた絵（基本色）の幅
        std::uint32_t m_atlasHeight = 0;  ///< まとめた絵（基本色）の高さ
    };

    /// @brief テクスチャの枚のまとめの結果。
    struct PageMergeResult final {
        std::vector<PageMergeReport> m_groups; ///< まとめた組
        std::vector<int> m_atlasImages;        ///< 足したまとめの絵の番号（images の番号。もう縮めない）
        std::vector<std::string> m_notes;      ///< まとめなかった訳など（日本語）
    };

    /// @brief テクスチャだけが違う材質（ほかの値は同じ）のサブメッシュを 1 つにまとめ、テクスチャの枚を 1 枚の絵に格子で並べる。
    /// @param mesh      焼き込みと溶接の後の形（まとめた組のサブメッシュは 1 つになり、頂点の UV は自分の枚の四角に写る。材質の表の、組の最初の材質が
    ///                  まとめた材質になる。ほかの材質はどのサブメッシュも使わなくなる）
    /// @param images    画像の表（まとめた絵を後ろに足す）
    /// @param samplers  サンプラーの表（枠をずらした枚を、繰り返しで読むかを見る）
    /// @param settings  画像の長い辺の上限（1 枚ごとに当てる。並べる前に縮める）と JPEG の質
    /// @param shrinker  画像の解きと書き（Initialize 済み）
    /// @param outResult まとめた組と、足した絵の番号と、まとめなかった訳
    /// @return 画像を解けない・書けないときは false（Error を出す）。まとめる組が無くても true
    /// @note  写真のモデルは、テクスチャが複数枚に分かれ、どの三角形がどの枚を使うかが体じゅうに散っている。枚の境はサブメッシュの境になり、
    ///        簡略化が頂点を動かせない。1 枚にまとめると、枚の境は UV の継ぎ目に替わり、継ぎ目に沿って縮められる（描く回数も 1 回になる）。
    ///        枚ごとに UV が 1 つの整数の枠（[i, i+1] × [j, j+1]）に収まれば、枠の分を引いて 0〜1 に戻してから写す（写真のモデルには、枚ごとに
    ///        UV の枠を 1 つずつずらし、繰り返し（REPEAT）で読む並べ方がある）。
    ///        まとめない物: 2 つ未満の組、UV が整数の枠をまたぐ枚（繰り返すテクスチャ）のある組、0 でない枠を繰り返しでないサンプラーで読む枚のある組、
    ///        テクスチャの無い材質。
    ///        格子は、枚の数 N に対して列 ceil(√N)、行 ceil(N / 列)。1 つの枠の大きさは、その欄（基本色、法線など）のいちばん大きい枚に合わせ、
    ///        小さい枚は枠に合わせて引き伸ばす。枠の間に詰め物は置かない（写真のテクスチャは、枚の縁が島の外の色で埋まっている）。
    [[nodiscard]] bool TryMergeTexturePages(FlatMesh& mesh, std::vector<GlbImage>& images, std::span<const GlbSampler> samplers, const ReduceSettings& settings,
                                            const TextureShrinker& shrinker, PageMergeResult& outResult);
} // namespace MeshReduce
