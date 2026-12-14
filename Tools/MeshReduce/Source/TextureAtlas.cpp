#include "TextureAtlas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Resources/ImageData.h"
#include "Engine/Utility/Logger.h"
#include "TextureShrinker.h"

namespace MeshReduce {
    namespace {
        /// @brief 材質のテクスチャの欄の数（基本色、金属と粗さ、法線、遮蔽、発光）。
        constexpr std::size_t kSlotCount = 5;

        /// @brief 欄の名前（まとめた絵の名前に使う）。
        constexpr std::array<std::string_view, kSlotCount> kSlotNames{ "baseColor", "metallicRoughness", "normal", "occlusion", "emissive" };

        /// @brief 色の絵の欄か（基本色と発光）。ほかはデータの絵。
        constexpr std::array<bool, kSlotCount> kSlotIsColor{ true, false, false, false, true };

        /// @brief UV が整数の枠の外にはみ出してよい幅（書き出しの丸め。これを超えたら、繰り返すテクスチャと見てまとめない）。
        constexpr float kUvTolerance = 0.01f;

        /// @brief glTF のサンプラーの繰り返し（REPEAT。既定）。
        constexpr int kWrapRepeat = 10497;

        /// @brief まとめた絵の 1 辺の上限（D3D12 のテクスチャの上限）。
        constexpr std::uint32_t kMaxAtlasSize = 16384;

        /// @brief 空いた枠を埋める色（灰色）。
        constexpr std::uint8_t kEmptyCellGray = 128;

        [[nodiscard]] std::array<GlbTextureRef*, kSlotCount> GetSlots(GlbMaterial& material) {
            return { &material.m_baseColorTexture, &material.m_metallicRoughnessTexture, &material.m_normalTexture, &material.m_occlusionTexture,
                     &material.m_emissiveTexture };
        }

        /// @brief 材質の 5 つのテクスチャの欄（読むだけ）。
        [[nodiscard]] std::array<const GlbTextureRef*, kSlotCount> GetSlots(const GlbMaterial& material) {
            return { &material.m_baseColorTexture, &material.m_metallicRoughnessTexture, &material.m_normalTexture, &material.m_occlusionTexture,
                     &material.m_emissiveTexture };
        }

        /// @brief まとめられるかを比べる鍵（名前を除き、テクスチャは有無だけを見る。サンプラーと UV の組は比べる）。
        [[nodiscard]] GlbMaterial MakeMergeKey(const GlbMaterial& material) {
            GlbMaterial key = material;
            key.m_name.clear();
            for (GlbTextureRef* ref : GetSlots(key)) {
                if (!ref->IsEmpty()) {
                    ref->m_image = 0;
                }
            }
            return key;
        }

        /// @brief テクスチャの欄が 1 つでもあるか。
        [[nodiscard]] bool HasAnyTexture(const GlbMaterial& material) {
            for (const GlbTextureRef* ref : GetSlots(material)) {
                if (!ref->IsEmpty()) {
                    return true;
                }
            }
            return false;
        }

        /// @brief まとめる組（同じ鍵の材質と、それを使うサブメッシュ）。
        struct MergeGroup final {
            GlbMaterial m_key;
            std::vector<std::uint32_t> m_materials; ///< FlatMesh::m_materials の番号（使う順）
        };

        /// @brief RGBA8 の画像の幅と高さが違えば、合わせて縮めるか引き伸ばす（色の絵は線形の値で平均）。
        [[nodiscard]] Engine::ImageData FitToCell(const Engine::ImageData& page, std::uint32_t width, std::uint32_t height, bool isColor, bool isPremultiplied) {
            if (page.m_width == width && page.m_height == height) {
                return page;
            }
            return TextureShrinker::Resize(page, width, height, isColor, isPremultiplied);
        }

        /// @brief 透明の画素（アルファが 255 でない）があるか。
        [[nodiscard]] bool HasTransparency(const Engine::ImageData& image) {
            for (std::size_t i = 3; i < image.m_pixels.size(); i += 4) {
                if (image.m_pixels[i] != 255) {
                    return true;
                }
            }
            return false;
        }

        /// @brief 1 つの組の、1 つの欄のまとめた絵を作って画像の表に足す。
        /// @return 足した絵の番号（できなければ std::nullopt。Error を出す）
        [[nodiscard]] std::optional<int> TryBuildSlotAtlas(const FlatMesh& mesh, const MergeGroup& group, std::size_t slot, std::uint32_t columns, std::uint32_t rows,
                                                           std::vector<GlbImage>& images, const ReduceSettings& settings, const TextureShrinker& shrinker,
                                                           std::uint32_t& outWidth, std::uint32_t& outHeight) {
            const bool isColor = kSlotIsColor[slot];
            const bool isAlphaNeeded = slot == 0 && group.m_key.m_alphaMode != GlbAlphaMode::Opaque;
            // 枚を解き、1 枚ごとの上限（--texture）に収める
            std::vector<Engine::ImageData> pages;
            bool hasTransparency = false;
            bool isEveryPageJpeg = true;
            std::uint32_t cellWidth = 0;
            std::uint32_t cellHeight = 0;
            for (const std::uint32_t materialIndex : group.m_materials) {
                const GlbTextureRef& ref = *GetSlots(mesh.m_materials[materialIndex])[slot];
                const GlbImage& source = images[static_cast<std::size_t>(ref.m_image)];
                isEveryPageJpeg = isEveryPageJpeg && source.m_mimeType == "image/jpeg";
                std::optional<Engine::ImageData> page = shrinker.TryDecode(source, std::format("images[{}]", ref.m_image));
                if (!page.has_value()) {
                    return std::nullopt;
                }
                const bool hasPageTransparency = isAlphaNeeded && HasTransparency(*page);
                hasTransparency = hasTransparency || hasPageTransparency;
                const auto [width, height] = TextureShrinker::FitSize(page->m_width, page->m_height, settings.m_maxTextureSize);
                if (width != page->m_width || height != page->m_height) {
                    page = TextureShrinker::Resize(*page, width, height, isColor, hasPageTransparency);
                }
                cellWidth = std::max(cellWidth, page->m_width);
                cellHeight = std::max(cellHeight, page->m_height);
                pages.push_back(std::move(*page));
            }
            const std::uint64_t atlasWidth = static_cast<std::uint64_t>(cellWidth) * columns;
            const std::uint64_t atlasHeight = static_cast<std::uint64_t>(cellHeight) * rows;
            if (atlasWidth > kMaxAtlasSize || atlasHeight > kMaxAtlasSize) {
                ENGINE_LOG_ERROR(std::format("failed: the {} atlas would be {} x {} (over {}).", kSlotNames[slot], atlasWidth, atlasHeight, kMaxAtlasSize));
                return std::nullopt;
            }
            Engine::ImageData atlas;
            atlas.m_width = static_cast<std::uint32_t>(atlasWidth);
            atlas.m_height = static_cast<std::uint32_t>(atlasHeight);
            atlas.m_pixels.assign(static_cast<std::size_t>(atlasWidth * atlasHeight * 4), kEmptyCellGray);
            for (std::size_t i = 3; i < atlas.m_pixels.size(); i += 4) {
                atlas.m_pixels[i] = 255;
            }
            for (std::size_t k = 0; k < pages.size(); ++k) {
                const Engine::ImageData page = FitToCell(pages[k], cellWidth, cellHeight, isColor, hasTransparency);
                const std::size_t cellX = (k % columns) * cellWidth;
                const std::size_t cellY = (k / columns) * cellHeight;
                for (std::uint32_t y = 0; y < cellHeight; ++y) {
                    const std::uint8_t* source = page.m_pixels.data() + static_cast<std::size_t>(y) * cellWidth * 4;
                    std::uint8_t* target = atlas.m_pixels.data() + ((cellY + y) * atlasWidth + cellX) * 4;
                    std::memcpy(target, source, static_cast<std::size_t>(cellWidth) * 4);
                }
            }
            // 色の絵は JPEG（アルファを残すなら PNG）。データの絵は、元が全部 JPEG なら JPEG、ほかは PNG。
            // にじませ（--dilate）をするときは、色の絵は後でもう一度書き直すので、ここでは質の落ちない PNG で持つ（JPEG を 2 度書き直さない）。
            // データの絵は、にじませでも今の形式のまま書き直すので、ここで最後の形式にする（元が全部 JPEG なら、JPEG を 2 度書き直す）
            const bool isPng = isColor ? (settings.m_dilatePixels > 0 || hasTransparency) : !isEveryPageJpeg;
            std::optional<std::vector<std::uint8_t>> bytes = shrinker.TryEncode(atlas, isPng, hasTransparency, settings.m_jpegQuality, std::format("{} atlas", kSlotNames[slot]));
            if (!bytes.has_value()) {
                return std::nullopt;
            }
            GlbImage image;
            image.m_name = std::format("{}_atlas", kSlotNames[slot]);
            image.m_mimeType = isPng ? "image/png" : "image/jpeg";
            image.m_bytes = std::move(*bytes);
            image.m_width = atlas.m_width;
            image.m_height = atlas.m_height;
            images.push_back(std::move(image));
            outWidth = atlas.m_width;
            outHeight = atlas.m_height;
            return static_cast<int>(images.size() - 1);
        }
    } // namespace

    bool TryMergeTexturePages(FlatMesh& mesh, std::vector<GlbImage>& images, std::span<const GlbSampler> samplers, const ReduceSettings& settings,
                              const TextureShrinker& shrinker, PageMergeResult& outResult) {
        // 使われている材質を、使う順に、まとめられる組に分ける
        std::vector<MergeGroup> groups;
        std::vector<int> groupOfMaterial(mesh.m_materials.size(), -1);
        for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
            const std::uint32_t materialIndex = subMesh.m_material;
            if (groupOfMaterial[materialIndex] >= 0 || !HasAnyTexture(mesh.m_materials[materialIndex])) {
                continue;
            }
            const GlbMaterial key = MakeMergeKey(mesh.m_materials[materialIndex]);
            auto it = std::find_if(groups.begin(), groups.end(), [&key](const MergeGroup& group) { return group.m_key == key; });
            if (it == groups.end()) {
                groups.push_back(MergeGroup{ key, {} });
                it = groups.end() - 1;
            }
            it->m_materials.push_back(materialIndex);
            groupOfMaterial[materialIndex] = static_cast<int>(it - groups.begin());
        }

        std::vector<bool> isMerged(groups.size(), false);
        for (std::size_t g = 0; g < groups.size(); ++g) {
            const MergeGroup& group = groups[g];
            if (group.m_materials.size() < 2) {
                continue;
            }
            // 枚ごとに、UV が 1 つの整数の枠（[i, i+1] × [j, j+1]）に収まるかを見る。写真のモデルには、枚ごとに UV の枠を 1 つずつずらす並べ方
            // （2 枚目は u が 1〜2）があり、繰り返し（REPEAT）で同じ絵を読む。その枠の分を引けば 0〜1 に戻る。
            // 枠をまたぐ（繰り返すテクスチャ）か、0 でない枠を、繰り返しでないサンプラー（鏡の繰り返し、端で止める）で読む枚は、まとめない
            std::vector<std::array<float, 2>> cellOffsets(group.m_materials.size(), { 0.0f, 0.0f });
            bool isUvInCell = true;
            for (std::size_t k = 0; k < group.m_materials.size() && isUvInCell; ++k) {
                std::array<float, 2> minimum{ std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity() };
                std::array<float, 2> maximum{ -std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() };
                for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
                    if (subMesh.m_material != group.m_materials[k]) {
                        continue;
                    }
                    for (std::uint32_t i = 0; i < subMesh.m_indexCount; ++i) {
                        const std::array<float, 2>& uv = mesh.m_vertices[mesh.m_indices[subMesh.m_indexStart + i]].m_texCoord;
                        for (std::size_t c = 0; c < 2; ++c) {
                            minimum[c] = std::min(minimum[c], uv[c]);
                            maximum[c] = std::max(maximum[c], uv[c]);
                        }
                    }
                }
                for (std::size_t c = 0; c < 2; ++c) {
                    float cell = std::floor(minimum[c] + kUvTolerance);
                    if (maximum[c] <= cell) {
                        cell -= 1.0f; // UV が全部その整数以下（枠の右端か下端の細い帯だけを使う枚）なら、1 つ前の枠（丸めで次の枠にしない）
                    }
                    isUvInCell = isUvInCell && minimum[c] >= cell - kUvTolerance && maximum[c] <= cell + 1.0f + kUvTolerance;
                    cellOffsets[k][c] = cell;
                }
                if (isUvInCell && (cellOffsets[k][0] != 0.0f || cellOffsets[k][1] != 0.0f)) {
                    for (const GlbTextureRef* ref : GetSlots(std::as_const(mesh.m_materials[group.m_materials[k]]))) {
                        if (ref->IsEmpty() || ref->m_sampler < 0) {
                            continue; // サンプラーの無い参照は glTF の既定（REPEAT）
                        }
                        const GlbSampler& sampler = samplers[static_cast<std::size_t>(ref->m_sampler)];
                        isUvInCell = isUvInCell && sampler.m_wrapS == kWrapRepeat && sampler.m_wrapT == kWrapRepeat;
                    }
                }
            }
            if (!isUvInCell) {
                outResult.m_notes.push_back(std::format("テクスチャの枚 {} 枚はまとめなかった（UV が 1 つの整数の枠に収まらない枚がある。繰り返すテクスチャか、枠をずらした枚を繰り返しでないサンプラーで読む）",
                                                        group.m_materials.size()));
                continue;
            }

            const auto pageCount = static_cast<std::uint32_t>(group.m_materials.size());
            const auto columns = static_cast<std::uint32_t>(std::ceil(std::sqrt(static_cast<double>(pageCount))));
            const std::uint32_t rows = (pageCount + columns - 1) / columns;
            // まとめた絵が 1 辺の上限を超える組は、まとめずに続ける（枚の大きさは、画像の頭から読んだ大きさを --texture に収めて見積もる。
            // 大きさの読めない形式の画像は、作るときに確かめる）
            std::uint64_t estimatedWidth = 0;
            std::uint64_t estimatedHeight = 0;
            for (std::size_t slot = 0; slot < kSlotCount; ++slot) {
                std::uint32_t cellWidth = 0;
                std::uint32_t cellHeight = 0;
                for (const std::uint32_t materialIndex : group.m_materials) {
                    const GlbTextureRef& ref = *GetSlots(std::as_const(mesh.m_materials[materialIndex]))[slot];
                    if (ref.IsEmpty()) {
                        continue;
                    }
                    const GlbImage& source = images[static_cast<std::size_t>(ref.m_image)];
                    const auto [width, height] = TextureShrinker::FitSize(source.m_width, source.m_height, settings.m_maxTextureSize);
                    cellWidth = std::max(cellWidth, width);
                    cellHeight = std::max(cellHeight, height);
                }
                estimatedWidth = std::max(estimatedWidth, static_cast<std::uint64_t>(cellWidth) * columns);
                estimatedHeight = std::max(estimatedHeight, static_cast<std::uint64_t>(cellHeight) * rows);
            }
            if (estimatedWidth > kMaxAtlasSize || estimatedHeight > kMaxAtlasSize) {
                outResult.m_notes.push_back(std::format("テクスチャの枚 {} 枚はまとめなかった（まとめた絵が {} × {} になり、1 辺の上限 {} を超える。--texture を小さくすればまとまる）",
                                                        group.m_materials.size(), estimatedWidth, estimatedHeight, kMaxAtlasSize));
                continue;
            }
            GlbMaterial merged = mesh.m_materials[group.m_materials[0]];
            PageMergeReport report;
            report.m_pageCount = pageCount;
            report.m_columns = columns;
            report.m_rows = rows;
            const std::array<GlbTextureRef*, kSlotCount> mergedSlots = GetSlots(merged);
            for (std::size_t slot = 0; slot < kSlotCount; ++slot) {
                if (mergedSlots[slot]->IsEmpty()) {
                    continue;
                }
                std::uint32_t width = 0;
                std::uint32_t height = 0;
                const std::optional<int> atlas = TryBuildSlotAtlas(mesh, group, slot, columns, rows, images, settings, shrinker, width, height);
                if (!atlas.has_value()) {
                    return false;
                }
                mergedSlots[slot]->m_image = *atlas;
                mergedSlots[slot]->m_texCoord = 0;
                outResult.m_atlasImages.push_back(*atlas);
                if (report.m_atlasWidth == 0) {
                    report.m_atlasWidth = width;
                    report.m_atlasHeight = height;
                }
            }
            mesh.m_materials[group.m_materials[0]] = merged;

            // 頂点の UV を、自分の枚の枠に写す（頂点はサブメッシュごとに分かれているので、1 つの頂点は 1 つの枚にだけ属する）
            std::vector<bool> isRemapped(mesh.m_vertices.size(), false);
            for (std::size_t k = 0; k < group.m_materials.size(); ++k) {
                const float column = static_cast<float>(k % columns);
                const float row = static_cast<float>(k / columns);
                for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
                    if (subMesh.m_material != group.m_materials[k]) {
                        continue;
                    }
                    for (std::uint32_t i = 0; i < subMesh.m_indexCount; ++i) {
                        const std::uint32_t vertex = mesh.m_indices[subMesh.m_indexStart + i];
                        if (isRemapped[vertex]) {
                            continue;
                        }
                        isRemapped[vertex] = true;
                        // 枠の分を引いて 0〜1 に戻してから、まとめた絵の中の自分の枠に写す
                        std::array<float, 2>& uv = mesh.m_vertices[vertex].m_texCoord;
                        uv[0] = (column + std::clamp(uv[0] - cellOffsets[k][0], 0.0f, 1.0f)) / static_cast<float>(columns);
                        uv[1] = (row + std::clamp(uv[1] - cellOffsets[k][1], 0.0f, 1.0f)) / static_cast<float>(rows);
                    }
                }
            }
            isMerged[g] = true;
            outResult.m_groups.push_back(report);
        }

        // サブメッシュを並べ直す（まとめた組は、組の最初のサブメッシュの所に 1 つ）
        std::vector<FlatSubMesh> subMeshes;
        std::vector<std::uint32_t> indices;
        indices.reserve(mesh.m_indices.size());
        std::vector<bool> isGroupWritten(groups.size(), false);
        for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
            const int g = groupOfMaterial[subMesh.m_material];
            if (g >= 0 && isMerged[static_cast<std::size_t>(g)]) {
                if (isGroupWritten[static_cast<std::size_t>(g)]) {
                    continue;
                }
                isGroupWritten[static_cast<std::size_t>(g)] = true;
                FlatSubMesh merged;
                merged.m_indexStart = static_cast<std::uint32_t>(indices.size());
                merged.m_material = groups[static_cast<std::size_t>(g)].m_materials[0];
                for (const FlatSubMesh& member : mesh.m_subMeshes) {
                    if (groupOfMaterial[member.m_material] == g) {
                        indices.insert(indices.end(), mesh.m_indices.begin() + member.m_indexStart, mesh.m_indices.begin() + member.m_indexStart + member.m_indexCount);
                    }
                }
                merged.m_indexCount = static_cast<std::uint32_t>(indices.size()) - merged.m_indexStart;
                subMeshes.push_back(merged);
                continue;
            }
            FlatSubMesh copy = subMesh;
            copy.m_indexStart = static_cast<std::uint32_t>(indices.size());
            indices.insert(indices.end(), mesh.m_indices.begin() + subMesh.m_indexStart, mesh.m_indices.begin() + subMesh.m_indexStart + subMesh.m_indexCount);
            subMeshes.push_back(copy);
        }
        mesh.m_subMeshes = std::move(subMeshes);
        mesh.m_indices = std::move(indices);
        return true;
    }
} // namespace MeshReduce
