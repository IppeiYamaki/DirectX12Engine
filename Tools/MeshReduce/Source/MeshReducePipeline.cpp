#include "MeshReducePipeline.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <vector>

#include "Engine/Graphics/MeshOptimizer.h"
#include "Engine/Graphics/MeshSimplifier.h"
#include "Engine/Utility/FileWrite.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"
#include "GlbDocument.h"
#include "GlbFlatten.h"
#include "PreviewRender.h"
#include "TextureAtlas.h"
#include "TextureDilate.h"
#include "TextureShrinker.h"

namespace MeshReduce {
    namespace {
        using Clock = std::chrono::steady_clock;

        /// @brief 出力の asset.generator。
        constexpr std::string_view kGenerator = "MeshReduce (DirectX12_Framework Tools)";

        /// @brief 使っていない頂点の印（詰めるときの番号の写し）。
        constexpr std::uint32_t kUnusedVertex = std::numeric_limits<std::uint32_t>::max();

        /// @brief start からの秒。
        [[nodiscard]] double SecondsSince(Clock::time_point start) {
            return std::chrono::duration<double>(Clock::now() - start).count();
        }

        /// @brief 出力の節とメッシュの名前（--name か出力のファイル名に、LOD の名前の約束の _LOD0 を付ける。元の名前の終わりの _LOD<数> は外す）。
        [[nodiscard]] std::string MakeOutputName(const ReduceSettings& settings) {
            std::string name = settings.m_name.empty() ? Engine::PathToUtf8(settings.m_outputPath.stem()) : settings.m_name;
            const std::size_t position = name.rfind("_LOD");
            if (position != std::string::npos && position + 4 < name.size() &&
                std::all_of(name.begin() + static_cast<std::ptrdiff_t>(position + 4), name.end(), [](char c) { return c >= '0' && c <= '9'; })) {
                name.erase(position);
            }
            if (name.empty()) {
                name = "Model";
            }
            return name + std::string(kLodSuffix);
        }

        /// @brief 三角形を目標まで減らす（Engine の簡略化 SimplifyMeshIndices を呼ぶ。継ぎ目の上の頂点も、UV のずれを重さに入れて動かす）。
        /// @return 続けられるなら true（入力を簡略化が断ったら Error を出して false）
        /// @note  簡略化は元の頂点を書き換えず、インデックスとサブメッシュの範囲を返す。縮めた先に頂点を足すことがあり、足した頂点は「元の頂点の数 + 番号」で
        ///        指される。その頂点を形の頂点の表の後ろに足すので、インデックスはそのまま使える（使わなくなった頂点は、後の詰めで落ちる）。
        [[nodiscard]] bool TrySimplify(FlatMesh& mesh, std::uint32_t targetTriangleCount, const ReduceSettings& settings, float maxUvExtrapolation, ReduceResult& result) {
            std::vector<Engine::VertexPositionNormalTexture> vertices;
            vertices.reserve(mesh.m_vertices.size());
            for (const FlatVertex& vertex : mesh.m_vertices) {
                vertices.push_back(Engine::VertexPositionNormalTexture{ Engine::Vector3(vertex.m_position[0], vertex.m_position[1], vertex.m_position[2]),
                                                                        Engine::Vector3(vertex.m_normal[0], vertex.m_normal[1], vertex.m_normal[2]),
                                                                        Engine::Vector2(vertex.m_texCoord[0], vertex.m_texCoord[1]) });
            }
            std::vector<Engine::SubMesh> subMeshes;
            subMeshes.reserve(mesh.m_subMeshes.size());
            for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
                subMeshes.push_back(Engine::SubMesh{ {}, subMesh.m_indexStart, subMesh.m_indexCount });
            }
            Engine::MeshSimplifyOptions options;
            options.m_targetTriangleCount = targetTriangleCount;
            options.m_maxError = settings.m_maxError;
            options.m_canMoveSeams = true;
            options.m_uvErrorWeight = settings.m_uvErrorWeight;
            options.m_maxUvExtrapolation = maxUvExtrapolation;
            options.m_shouldClampUvToIsland = settings.m_isUvClampedToIsland;
            const std::optional<Engine::MeshSimplifyResult> simplified = Engine::SimplifyMeshIndices(vertices, mesh.m_indices, subMeshes, options);
            if (!simplified.has_value() || simplified->m_subMeshes.size() != mesh.m_subMeshes.size()) {
                ENGINE_LOG_ERROR("failed: the mesh simplifier rejected the flattened mesh.");
                return false;
            }
            // 縮めで足した頂点を、形の頂点の表の後ろに足す（インデックスの番号と同じ並び）
            for (const Engine::VertexPositionNormalTexture& added : simplified->m_addedVertices) {
                FlatVertex vertex;
                vertex.m_position = { added.m_position.x, added.m_position.y, added.m_position.z };
                vertex.m_normal = { added.m_normal.x, added.m_normal.y, added.m_normal.z };
                vertex.m_texCoord = { added.m_texCoord.x, added.m_texCoord.y };
                mesh.m_vertices.push_back(vertex);
            }
            mesh.m_indices = simplified->m_indices;
            for (std::size_t i = 0; i < mesh.m_subMeshes.size(); ++i) {
                mesh.m_subMeshes[i].m_indexStart = simplified->m_subMeshes[i].m_startIndex;
                mesh.m_subMeshes[i].m_indexCount = simplified->m_subMeshes[i].m_indexCount;
            }
            result.m_isSimplified = true;
            result.m_simplifyError = simplified->m_error;
            result.m_addedVertexCount = simplified->m_addedVertices.size();
            const std::size_t remaining = mesh.m_indices.size() / 3;
            if (remaining > targetTriangleCount) {
                result.m_notes.push_back(std::format("目標 {} まで減らしきれず {} で止まった（誤差の上限か、簡略化が動かさない所のため。縁、サブメッシュの境、はっきりした角、"
                                                     "縮めると三角形が裏返るかつぶれる所（UV の上も）など{}）",
                                                     FormatCount(targetTriangleCount), FormatCount(remaining),
                                                     settings.m_isUvClampedToIsland ? "" : "。--no-uv-clamp なので、UV を島の外へ出す縮めもしない"));
            }
            return true;
        }

        /// @brief 材質の 5 つのテクスチャの参照。
        [[nodiscard]] std::array<GlbTextureRef*, 5> GetTextureRefs(GlbMaterial& material) {
            return { &material.m_baseColorTexture, &material.m_metallicRoughnessTexture, &material.m_normalTexture, &material.m_occlusionTexture, &material.m_emissiveTexture };
        }

        /// @brief 材質の 5 つのテクスチャの参照（読むだけ）。
        [[nodiscard]] std::array<const GlbTextureRef*, 5> GetTextureRefs(const GlbMaterial& material) {
            return { &material.m_baseColorTexture, &material.m_metallicRoughnessTexture, &material.m_normalTexture, &material.m_occlusionTexture, &material.m_emissiveTexture };
        }

        /// @brief 形の全部のサブメッシュの材質が使うテクスチャの、書き出す絵のいちばん長い辺（画素。どの材質にもテクスチャが無ければ 0）。
        /// @note  まとめの絵でない画像は、長い辺の上限（--texture）に収めた大きさで見る（画像の段で縮める大きさ）。
        ///        isAtlasImage は、ビットに詰めた vector<bool> なので span で受けられない（std::span<const bool> にならない）。
        [[nodiscard]] std::uint32_t GetLongestOutputTextureSide(const FlatMesh& mesh, std::span<const GlbImage> images, const std::vector<bool>& isAtlasImage,
                                                                std::uint32_t maxTextureSize) {
            std::uint32_t longest = 0;
            for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
                for (const GlbTextureRef* ref : GetTextureRefs(mesh.m_materials[subMesh.m_material])) {
                    if (ref->m_image < 0 || static_cast<std::size_t>(ref->m_image) >= images.size()) {
                        continue;
                    }
                    const auto index = static_cast<std::size_t>(ref->m_image);
                    const GlbImage& image = images[index];
                    const bool isAtlas = index < isAtlasImage.size() && isAtlasImage[index];
                    const auto [width, height] = isAtlas ? std::pair<std::uint32_t, std::uint32_t>{ image.m_width, image.m_height }
                                                         : TextureShrinker::FitSize(image.m_width, image.m_height, maxTextureSize);
                    if (image.m_width > 0 && image.m_height > 0) {
                        longest = std::max({ longest, width, height });
                    }
                }
            }
            return longest;
        }
    } // namespace

    std::optional<ReduceResult> TryReduceModel(const ReduceSettings& settings, const TextureShrinker& shrinker) {
        const Clock::time_point totalStart = Clock::now();
        ReduceResult result;
        result.m_inputText = Engine::PathToUtf8(settings.m_inputPath);
        result.m_outputText = Engine::PathToUtf8(settings.m_outputPath);
        result.m_name = MakeOutputName(settings);

        // 読む
        Clock::time_point start = Clock::now();
        std::optional<GlbModel> model = TryReadGlb(settings.m_inputPath);
        if (!model.has_value()) {
            return std::nullopt;
        }
        result.m_input = CountModel(*model);
        result.m_inputBytes = model->m_fileBytes;
        result.m_secondsRead = SecondsSince(start);

        // 焼き込みと溶接
        start = Clock::now();
        std::optional<FlatMesh> mesh = TryFlattenModel(*model, settings, result.m_flatten);
        if (!mesh.has_value()) {
            return std::nullopt;
        }
        result.m_secondsFlatten = SecondsSince(start);
        // 書き出さない欄と拡張を、注意に出す（--info と同じことを、軽くする実行でも知らせる）
        const FlattenStats& flatten = result.m_flatten;
        if (flatten.m_vertexColorPrimitiveCount > 0) {
            result.m_notes.push_back(std::format("頂点の色（COLOR_0）を持つ部分 {} の色を捨てた（色をテクスチャに焼いていなければ、色が無くなる）", flatten.m_vertexColorPrimitiveCount));
        }
        if (flatten.m_otherTexCoordPrimitiveCount > 0) {
            result.m_notes.push_back(std::format("材質が使わない UV の組（TEXCOORD_1 から先）を持つ部分 {} の、その UV を捨てた", flatten.m_otherTexCoordPrimitiveCount));
        }
        if (flatten.m_tangentPrimitiveCount > 0) {
            result.m_notes.push_back(std::format("接線（TANGENT）を持つ部分 {} の接線を捨てた", flatten.m_tangentPrimitiveCount));
        }
        if (flatten.m_missingTexCoordPrimitiveCount > 0) {
            result.m_notes.push_back(std::format("UV の無い部分 {} の UV を 0 にした", flatten.m_missingTexCoordPrimitiveCount));
        }
        if (!model->m_ignoredExtensions.empty()) {
            std::string names;
            for (const std::string& name : model->m_ignoredExtensions) {
                names += (names.empty() ? "" : "、") + name;
            }
            result.m_notes.push_back(std::format("読まずに捨てた材質の拡張: {}", names));
        }

        // テクスチャの枚のまとめ（テクスチャだけが違う材質の部分を 1 つにし、枚を 1 枚の絵に並べる。--no-merge-pages で切る）。
        // 簡略化より前に行う（枚の境が、動かせないサブメッシュの境でなく、縮められる UV の継ぎ目になる）
        std::vector<bool> isAtlasImage(model->m_images.size(), false);
        if (settings.m_isPageMergeEnabled) {
            start = Clock::now();
            PageMergeResult merge;
            if (!TryMergeTexturePages(*mesh, model->m_images, model->m_samplers, settings, shrinker, merge)) {
                return std::nullopt;
            }
            result.m_pageMerges = merge.m_groups;
            result.m_notes.insert(result.m_notes.end(), merge.m_notes.begin(), merge.m_notes.end());
            isAtlasImage.assign(model->m_images.size(), false);
            for (const int atlas : merge.m_atlasImages) {
                isAtlasImage[static_cast<std::size_t>(atlas)] = true;
            }
            result.m_secondsPages = SecondsSince(start);
        }

        // テクスチャの島の色を隙間へにじませる（--dilate。簡略化が継ぎ目の頂点を島の外へ少し動かしても、島の色を読むように）。
        // 島は、減らす前の形の UV で決める。まとめの絵でない画像は、ここで書き出す大きさへ縮める
        if (settings.m_dilatePixels > 0) {
            start = Clock::now();
            if (!TryDilateTextures(*mesh, model->m_images, model->m_samplers, isAtlasImage, settings, shrinker, result.m_dilates)) {
                return std::nullopt;
            }
            result.m_secondsDilate = SecondsSince(start);
        }

        // 見比べの絵のために、減らす前の形を残す（--preview のときだけ）
        std::optional<FlatMesh> beforeMesh;
        if (!settings.m_previewPath.empty()) {
            beforeMesh = *mesh;
        }

        // 三角形を減らす（目標が今の数より少ないときだけ）
        start = Clock::now();
        const std::size_t triangleCount = mesh->m_indices.size() / 3;
        if (settings.m_targetTriangleCount.has_value()) {
            result.m_targetTriangleCount = *settings.m_targetTriangleCount;
        } else if (settings.m_targetRatio.has_value()) {
            result.m_targetTriangleCount = static_cast<std::uint32_t>(std::max<double>(1.0, std::round(static_cast<double>(triangleCount) * *settings.m_targetRatio)));
        }
        if (result.m_targetTriangleCount.has_value() && *result.m_targetTriangleCount < triangleCount) {
            // 足す頂点の UV を島の外へ出してよい幅（--uv-extrapolation の画素。既定 0）を、書き出す絵のいちばん長い辺で割って UV の単位にする
            // （縦と横で画素の数が違う絵も、長い辺で割れば、どちらの向きでもその画素の数を超えない）。テクスチャが無ければ UV を読まないので、限り無く出してよい
            result.m_uvExtrapolationPixels = settings.m_uvExtrapolationPixels;
            result.m_isUvClamped = settings.m_isUvClampedToIsland;
            result.m_uvExtrapolationTextureSize = GetLongestOutputTextureSide(*mesh, model->m_images, isAtlasImage, settings.m_maxTextureSize);
            result.m_maxUvExtrapolation = result.m_uvExtrapolationTextureSize > 0
                                              ? static_cast<float>(result.m_uvExtrapolationPixels) / static_cast<float>(result.m_uvExtrapolationTextureSize)
                                              : std::numeric_limits<float>::infinity();
            if (!TrySimplify(*mesh, *result.m_targetTriangleCount, settings, result.m_maxUvExtrapolation, result)) {
                return std::nullopt;
            }
        }
        result.m_secondsSimplify = SecondsSince(start);

        // 見比べの絵（左が元、右が軽くした形。上の段が正面、下の段が斜め上）
        if (beforeMesh.has_value()) {
            start = Clock::now();
            constexpr std::uint32_t previewTileWidth = 800;
            constexpr std::uint32_t previewTileHeight = 450;
            const std::string previewText = Engine::PathToUtf8(settings.m_previewPath);
            const std::optional<Engine::ImageData> preview = TryRenderComparison(*beforeMesh, *mesh, model->m_images, shrinker, previewTileWidth, previewTileHeight);
            if (!preview.has_value()) {
                ENGINE_LOG_ERROR(std::format("failed: the preview {} cannot be drawn (a texture cannot be decoded).", previewText));
                return std::nullopt;
            }
            const std::optional<std::vector<std::uint8_t>> previewBytes = shrinker.TryEncode(*preview, true, false, settings.m_jpegQuality, previewText);
            if (!previewBytes.has_value()) {
                return std::nullopt; // Error は TryEncode が出す
            }
            Engine::FileWriteError previewError;
            if (!Engine::TryWriteFileAtomically(settings.m_previewPath, std::as_bytes(std::span<const std::uint8_t>(*previewBytes)), {}, &previewError)) {
                ENGINE_LOG_ERROR(std::format("failed: write the preview {} ({}).", previewText, Engine::DescribeFileWriteError(previewError)));
                return std::nullopt;
            }
            result.m_previewText = previewText;
            result.m_secondsPreview = SecondsSince(start);
            beforeMesh.reset(); // 大きな形の写しを早めに手放す
        }

        // 部分（サブメッシュ）ごとに、使う頂点だけを詰める。使う材質を、使う順に並べる
        start = Clock::now();
        GlbOutput output;
        output.m_name = result.m_name;
        output.m_generator = std::string(kGenerator);
        std::vector<int> materialMap(mesh->m_materials.size(), -1);
        std::vector<std::uint32_t> vertexMap(mesh->m_vertices.size(), kUnusedVertex);
        for (const FlatSubMesh& subMesh : mesh->m_subMeshes) {
            if (subMesh.m_indexCount == 0) {
                continue;
            }
            GlbOutputPrimitive primitive;
            if (materialMap[subMesh.m_material] < 0) {
                materialMap[subMesh.m_material] = static_cast<int>(output.m_materials.size());
                output.m_materials.push_back(mesh->m_materials[subMesh.m_material]);
            }
            primitive.m_material = static_cast<std::uint32_t>(materialMap[subMesh.m_material]);
            // 三角形を頂点キャッシュに合う順に並べる（Engine の読み込みと同じ並べ方。外れが増えるなら元の順のまま。この後、頂点を初めて使う順に詰めるので、
            // 頂点の順も読み込みのときと同じ形になる。オフラインのメッシュの最適化。Backlog 19）
            const std::uint32_t meshVertexCount = static_cast<std::uint32_t>(mesh->m_vertices.size());
            const std::span<const std::uint32_t> sourceIndices = std::span<const std::uint32_t>(mesh->m_indices).subspan(subMesh.m_indexStart, subMesh.m_indexCount);
            const Engine::VertexCacheStats cacheBefore = Engine::ComputeVertexCacheStats(sourceIndices, meshVertexCount);
            std::vector<std::uint32_t> ordered = Engine::OptimizeVertexCacheOrder(sourceIndices, meshVertexCount);
            if (!ordered.empty() && Engine::ComputeVertexCacheStats(ordered, meshVertexCount).m_missCount > cacheBefore.m_missCount) {
                ordered.clear();
            }
            const std::span<const std::uint32_t> primitiveIndices = ordered.empty() ? sourceIndices : std::span<const std::uint32_t>(ordered);
            result.m_cacheMissesBefore += cacheBefore.m_missCount;
            std::vector<std::uint32_t> touched;
            primitive.m_indices.reserve(subMesh.m_indexCount);
            for (std::uint32_t i = 0; i < subMesh.m_indexCount; ++i) {
                const std::uint32_t vertexIndex = primitiveIndices[i];
                if (vertexMap[vertexIndex] == kUnusedVertex) {
                    vertexMap[vertexIndex] = static_cast<std::uint32_t>(primitive.m_positions.size());
                    touched.push_back(vertexIndex);
                    const FlatVertex& vertex = mesh->m_vertices[vertexIndex];
                    primitive.m_positions.push_back(vertex.m_position);
                    primitive.m_normals.push_back(vertex.m_normal);
                    primitive.m_texCoords.push_back(vertex.m_texCoord);
                }
                primitive.m_indices.push_back(vertexMap[vertexIndex]);
            }
            for (const std::uint32_t vertexIndex : touched) {
                vertexMap[vertexIndex] = kUnusedVertex;
            }
            result.m_cacheMissesAfter += Engine::ComputeVertexCacheStats(primitive.m_indices, static_cast<std::uint32_t>(primitive.m_positions.size())).m_missCount;
            result.m_outputVertexCount += primitive.m_positions.size();
            result.m_outputTriangleCount += primitive.m_indices.size() / 3;
            output.m_primitives.push_back(std::move(primitive));
        }
        result.m_outputPrimitiveCount = output.m_primitives.size();
        result.m_outputMaterialCount = output.m_materials.size();
        if (output.m_primitives.empty()) {
            // 書く三角形が無い（全部の三角形の面積が 0 の入力など）。glTF の部分は 1 つ以上が決まりなので、書かない
            ENGINE_LOG_ERROR(std::format("failed: no triangles are left to write ({}).", result.m_inputText));
            return std::nullopt;
        }

        // 書き出す形の箱
        result.m_boundsMin = { std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity() };
        result.m_boundsMax = { -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() };
        for (const GlbOutputPrimitive& primitive : output.m_primitives) {
            for (const std::array<float, 3>& position : primitive.m_positions) {
                for (std::size_t k = 0; k < 3; ++k) {
                    result.m_boundsMin[k] = std::min(result.m_boundsMin[k], static_cast<double>(position[k]));
                    result.m_boundsMax[k] = std::max(result.m_boundsMax[k], static_cast<double>(position[k]));
                }
            }
        }

        // 画像: 使い道を集め、使う順に縮めて、番号を写す
        std::vector<ImageUsage> usages(model->m_images.size());
        std::vector<int> imageOrder;
        std::vector<bool> isImageUsed(model->m_images.size(), false);
        std::vector<int> samplerMap(model->m_samplers.size(), -1);
        for (GlbMaterial& material : output.m_materials) {
            const std::array<GlbTextureRef*, 5> refs = GetTextureRefs(material);
            for (std::size_t r = 0; r < refs.size(); ++r) {
                const GlbTextureRef& ref = *refs[r];
                if (ref.IsEmpty()) {
                    continue;
                }
                const auto image = static_cast<std::size_t>(ref.m_image);
                if (!isImageUsed[image]) {
                    isImageUsed[image] = true;
                    imageOrder.push_back(ref.m_image);
                }
                const bool isColor = r == 0 || r == 4; // 基本色と発光
                if (isColor) {
                    usages[image].m_isColor = true;
                } else {
                    usages[image].m_isData = true;
                }
                if (r == 0 && material.m_alphaMode != GlbAlphaMode::Opaque) {
                    usages[image].m_isAlphaNeeded = true;
                }
            }
        }
        std::vector<int> imageMap(model->m_images.size(), -1);
        for (const int sourceIndex : imageOrder) {
            const GlbImage& source = model->m_images[static_cast<std::size_t>(sourceIndex)];
            const std::string imageName = std::format("{}#images/{}", result.m_inputText, sourceIndex);
            // まとめた絵は、1 枚ごとに上限へ収めてから並べてあるので、もう縮めない
            const bool isAtlas = static_cast<std::size_t>(sourceIndex) < isAtlasImage.size() && isAtlasImage[static_cast<std::size_t>(sourceIndex)];
            std::optional<ShrunkImage> shrunk = shrinker.TryShrink(source, usages[static_cast<std::size_t>(sourceIndex)], isAtlas ? 0 : settings.m_maxTextureSize,
                                                                   settings.m_jpegQuality, imageName);
            if (!shrunk.has_value()) {
                return std::nullopt;
            }
            ImageReport report;
            report.m_sourceIndex = sourceIndex;
            report.m_name = source.m_name;
            report.m_sourceMimeType = source.m_mimeType;
            report.m_sourceWidth = shrunk->m_sourceWidth;
            report.m_sourceHeight = shrunk->m_sourceHeight;
            report.m_sourceBytes = source.m_bytes.size();
            report.m_mimeType = shrunk->m_mimeType;
            report.m_width = shrunk->m_width;
            report.m_height = shrunk->m_height;
            report.m_bytes = shrunk->m_bytes.size();
            report.m_isReencoded = shrunk->m_isReencoded;
            report.m_isColor = usages[static_cast<std::size_t>(sourceIndex)].m_isColor;
            result.m_images.push_back(std::move(report));

            GlbImage image;
            image.m_name = source.m_name;
            image.m_mimeType = shrunk->m_mimeType;
            image.m_bytes = std::move(shrunk->m_bytes);
            image.m_width = shrunk->m_width;
            image.m_height = shrunk->m_height;
            imageMap[static_cast<std::size_t>(sourceIndex)] = static_cast<int>(output.m_images.size());
            output.m_images.push_back(std::move(image));
        }

        // 材質: テクスチャの番号を写し、光を当てない印を PBR に直す
        for (GlbMaterial& material : output.m_materials) {
            for (GlbTextureRef* ref : GetTextureRefs(material)) {
                if (ref->IsEmpty()) {
                    continue;
                }
                ref->m_image = imageMap[static_cast<std::size_t>(ref->m_image)];
                if (ref->m_sampler >= 0) {
                    const auto sampler = static_cast<std::size_t>(ref->m_sampler);
                    if (samplerMap[sampler] < 0) {
                        samplerMap[sampler] = static_cast<int>(output.m_samplers.size());
                        output.m_samplers.push_back(model->m_samplers[sampler]);
                    }
                    ref->m_sampler = samplerMap[sampler];
                }
            }
            if (material.m_isUnlit && !settings.m_isUnlitKept) {
                material.m_isUnlit = false;
                material.m_metallicFactor = 0.0f;
                material.m_roughnessFactor = settings.m_roughness;
                ++result.m_convertedUnlitCount;
            }
        }
        result.m_secondsTextures = SecondsSince(start);

        // 書き出す
        start = Clock::now();
        const std::optional<std::vector<std::uint8_t>> bytes = TryMakeGlbBytes(output);
        if (!bytes.has_value()) {
            return std::nullopt; // Error は TryMakeGlbBytes が出す
        }
        Engine::FileWriteError writeError;
        if (!Engine::TryWriteFileAtomically(settings.m_outputPath, std::as_bytes(std::span<const std::uint8_t>(*bytes)), {}, &writeError)) {
            ENGINE_LOG_ERROR(std::format("failed: write {} ({}).", result.m_outputText, Engine::DescribeFileWriteError(writeError)));
            return std::nullopt;
        }
        result.m_outputBytes = bytes->size();
        result.m_secondsWrite = SecondsSince(start);
        result.m_secondsTotal = SecondsSince(totalStart);
        return result;
    }
} // namespace MeshReduce
