#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Engine/Graphics/Resources/ImageData.h"
#include "GlbDocument.h"
#include "GlbFlatten.h"

namespace MeshReduce {
    class TextureShrinker;

    /// @brief 元の形と軽くした形を、同じ 2 つの向きから描いて並べた見比べの絵を作る（--preview）。
    /// @param before     元の形（簡略化の前。テクスチャの枚をまとめた後）
    /// @param after      軽くした形（簡略化の後）
    /// @param images     画像の表（材質の基本色のテクスチャが指す）
    /// @param shrinker   画像の解き（Initialize 済み）
    /// @param tileWidth  1 つの枠の幅（画素）
    /// @param tileHeight 1 つの枠の高さ（画素）
    /// @return 絵（RGBA8。左の列が元、右の列が軽くした形、上の段が正面（+Z から）、下の段が斜め上から）。画像を解けなければ std::nullopt（Error を出す）
    /// @note  確かめの絵で、エンジンの描き方とは違う。平行投影で、元の形の箱に合わせて 2 つの形を同じ大きさに描く。基本色（係数 × テクスチャ）に、
    ///        見る向きの左上からの光 1 つの拡散の陰影を掛ける。裏を向いた面は法線を返して両面として描く。MASK の材質は、アルファが alphaCutoff より
    ///        小さい画素を描かない。BLEND の材質は、不透明の物を描いた後に、奥行きを書かずにアルファで上から重ねる（重なりの順は並べない）。2 倍の大きさで描いて縮め、縁を滑らかにする。
    [[nodiscard]] std::optional<Engine::ImageData> TryRenderComparison(const FlatMesh& before, const FlatMesh& after, std::span<const GlbImage> images,
                                                                       const TextureShrinker& shrinker, std::uint32_t tileWidth, std::uint32_t tileHeight);
} // namespace MeshReduce
