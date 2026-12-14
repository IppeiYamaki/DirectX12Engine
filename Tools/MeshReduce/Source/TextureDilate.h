#pragma once

// テクスチャの島の色のにじませの段の関数と、その報告の型を置く（CPP-HDR-005 から外す訳: 段ごとのヘッダにし、段の関数と結果の型を一緒に見られるようにするため）。

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "GlbDocument.h"
#include "GlbFlatten.h"
#include "MeshReduceSettings.h"

namespace MeshReduce {
    class TextureShrinker;

    /// @brief 1 つの画像のにじませの報告。
    struct DilateReport final {
        int m_imageIndex = 0;            ///< 画像の番号（images の番号）
        std::uint32_t m_sourceWidth = 0; ///< にじませる前の幅（書き出す大きさに縮めたなら、縮める前）
        std::uint32_t m_sourceHeight = 0;
        std::uint32_t m_width = 0;       ///< にじませた絵の幅（書き出す大きさ）
        std::uint32_t m_height = 0;
        std::size_t m_islandPixels = 0;  ///< 島（形の三角形が UV の上で覆う画素）の数
        std::size_t m_filledPixels = 0;  ///< にじませで色を替えた隙間の画素の数
    };

    /// @brief 形の三角形を UV の上に塗ってテクスチャの島を決め、島の外（隙間）の画素を、隣の島の色で外へ広げる（テクスチャの縁の詰め物）。
    /// @param mesh         形（枚のまとめの後、簡略化の前。この UV が島を決める）
    /// @param images       画像の表（材質が使う画像を書き直す）
    /// @param samplers     サンプラーの表（絵の外の UV が読む画素を、材質のサンプラーの読み方（繰り返し、端で止める、折り返し）で決める）
    /// @param isAtlasImage 画像ごとに、枚のまとめの絵か（まとめの絵はもう縮めない。ビットに詰めた vector<bool> なので span で受けられない）
    /// @param settings     広げる画素の数（--dilate。0 なら何もしない）、長い辺の上限（--texture）、JPEG の質
    /// @param shrinker     画像の解きと書き（Initialize 済み）
    /// @param outReports   画像ごとの報告
    /// @return 画像を解けない・書けないときは false（Error を出す）
    /// @note  簡略化が継ぎ目の頂点を島の外へ少し動かすと、その三角形は島の外の画素（写真のモデルでは黒い隙間か隣の島）を読み、点や筋になる。
    ///        島の色を外へ数画素広げておくと、少しはみ出しても島の色を読む（MIP の縮みでも、隙間の色が島へにじみにくい）。
    ///        広げる画素は、書き出す絵の画素で数える。まとめの絵でない画像は、長い辺が上限を超えれば、先に書き出す大きさへ縮めてから広げる
    ///        （後の画像の段は、上限の中の絵を書き直さずに使う）。
    ///        島は、画素の四角に三角形が少しでもかかれば島とする（細い三角形を取りこぼさない）。絵の外の UV（0 をわずかに下回る UV や、枠をずらした並べ方）は、
    ///        サンプラーの読み方でその UV が読む画素を島とする（繰り返しで絵の幅か高さの 2 倍より広がる三角形は、絵の全部を島とする）。広げる値は、隣り合う 8 画素のうち島の画素の平均
    ///        （アルファも広げる。色はアルファで重み付けして平均する。アルファを使う材質で、はみ出した三角形が透明の穴にならないように）。
    ///        書き直しの形式は、色の絵（基本色と発光）は JPEG（アルファを使う材質で透明の画素が残れば PNG）、データの絵は今の形式（JPEG なら JPEG、
    ///        ほかは PNG）。
    [[nodiscard]] bool TryDilateTextures(const FlatMesh& mesh, std::vector<GlbImage>& images, std::span<const GlbSampler> samplers, const std::vector<bool>& isAtlasImage,
                                         const ReduceSettings& settings, const TextureShrinker& shrinker, std::vector<DilateReport>& outReports);
} // namespace MeshReduce
