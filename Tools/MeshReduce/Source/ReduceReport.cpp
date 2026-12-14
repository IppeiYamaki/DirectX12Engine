#include "ReduceReport.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace MeshReduce {
    namespace {
        /// @brief アルファの使い方の名前（glTF の字）。
        [[nodiscard]] std::string_view ToString(GlbAlphaMode mode) {
            switch (mode) {
            case GlbAlphaMode::Opaque: return "OPAQUE";
            case GlbAlphaMode::Mask:   return "MASK";
            case GlbAlphaMode::Blend:  return "BLEND";
            }
            return "?";
        }

        /// @brief 材質の 1 つのテクスチャの説明（"基本色 画像 0" など。無ければ空）。
        void AppendTexture(std::string& text, std::string_view label, const GlbTextureRef& ref) {
            if (ref.IsEmpty()) {
                return;
            }
            text += std::format("、{} 画像 {}", label, ref.m_image);
            if (ref.m_texCoord != 0) {
                text += std::format("（TEXCOORD_{}）", ref.m_texCoord);
            }
        }
    } // namespace

    ModelCounts CountModel(const GlbModel& model) {
        ModelCounts counts;
        counts.m_meshCount = model.m_meshes.size();
        counts.m_materialCount = model.m_materials.size();
        counts.m_imageCount = model.m_images.size();
        for (const GlbMesh& mesh : model.m_meshes) {
            counts.m_primitiveCount += mesh.m_primitives.size();
            for (const GlbPrimitive& primitive : mesh.m_primitives) {
                counts.m_vertexCount += primitive.m_positions.size();
                counts.m_triangleCount += primitive.m_indices.size() / 3;
            }
        }
        for (const GlbImage& image : model.m_images) {
            counts.m_imageBytes += image.m_bytes.size();
        }
        return counts;
    }

    std::string FormatCount(std::size_t value) {
        std::string digits = std::to_string(value);
        std::string result;
        result.reserve(digits.size() + digits.size() / 3);
        for (std::size_t i = 0; i < digits.size(); ++i) {
            if (i > 0 && (digits.size() - i) % 3 == 0) {
                result += ',';
            }
            result += digits[i];
        }
        return result;
    }

    std::string FormatMegabytes(std::uintmax_t bytes) {
        return std::format("{:.1f} MB", static_cast<double>(bytes) / 1'000'000.0);
    }

    std::string FormatModelInfo(std::string_view pathText, const GlbModel& model) {
        const ModelCounts counts = CountModel(model);
        std::string text = std::format("{}（{}", pathText, FormatMegabytes(model.m_fileBytes));
        if (!model.m_generator.empty()) {
            text += std::format("、作った道具: {}", model.m_generator);
        }
        text += "）\n";
        text += std::format("  メッシュ {}、部分 {}、頂点 {}、三角形 {}、材質 {}、画像 {}（{}）、節 {}\n", counts.m_meshCount, counts.m_primitiveCount,
                            FormatCount(counts.m_vertexCount), FormatCount(counts.m_triangleCount), counts.m_materialCount, counts.m_imageCount,
                            FormatMegabytes(counts.m_imageBytes), model.m_nodes.size());

        text += "  部分:\n";
        for (std::size_t m = 0; m < model.m_meshes.size(); ++m) {
            const GlbMesh& mesh = model.m_meshes[m];
            for (std::size_t p = 0; p < mesh.m_primitives.size(); ++p) {
                const GlbPrimitive& primitive = mesh.m_primitives[p];
                text += std::format("    メッシュ {}「{}」の {}: 頂点 {}、三角形 {}、法線 {}、UV {}、材質 ", m, mesh.m_name, p, FormatCount(primitive.m_positions.size()),
                                    FormatCount(primitive.m_indices.size() / 3), primitive.m_normals.empty() ? "無し" : "あり",
                                    primitive.m_texCoords.empty() ? "無し" : "あり");
                if (primitive.m_material >= 0) {
                    text += std::format("{}", primitive.m_material);
                } else {
                    text += "既定";
                }
                std::string extras;
                if (primitive.m_hasOtherTexCoords) {
                    extras += "、2 つ目からの UV";
                }
                if (primitive.m_hasVertexColors) {
                    extras += "、頂点の色";
                }
                if (primitive.m_hasTangents) {
                    extras += "、接線";
                }
                if (primitive.m_hasSkinWeights) {
                    extras += "、骨の重み";
                }
                if (primitive.m_hasMorphTargets) {
                    extras += "、モーフ";
                }
                if (!extras.empty()) {
                    text += std::format("（ほかの欄{}）", extras);
                }
                text += '\n';
            }
        }

        text += "  材質:\n";
        for (std::size_t i = 0; i < model.m_materials.size(); ++i) {
            const GlbMaterial& material = model.m_materials[i];
            text += std::format("    {}「{}」: {}", i, material.m_name, ToString(material.m_alphaMode));
            if (material.m_alphaMode == GlbAlphaMode::Mask) {
                text += std::format("（{}）", material.m_alphaCutoff);
            }
            text += material.m_isDoubleSided ? "、両面" : "、片面";
            if (material.m_isUnlit) {
                text += "、光を当てない";
            } else {
                text += std::format("、金属 {}、粗さ {}", material.m_metallicFactor, material.m_roughnessFactor);
            }
            AppendTexture(text, "基本色", material.m_baseColorTexture);
            AppendTexture(text, "金属と粗さ", material.m_metallicRoughnessTexture);
            AppendTexture(text, "法線", material.m_normalTexture);
            AppendTexture(text, "遮蔽", material.m_occlusionTexture);
            AppendTexture(text, "発光", material.m_emissiveTexture);
            text += '\n';
        }

        text += "  画像:\n";
        for (std::size_t i = 0; i < model.m_images.size(); ++i) {
            const GlbImage& image = model.m_images[i];
            text += std::format("    {}: {}", i, image.m_mimeType.empty() ? "形式が分からない" : image.m_mimeType);
            if (image.m_width > 0) {
                text += std::format("、{} × {}", image.m_width, image.m_height);
            }
            text += std::format("、{}", FormatMegabytes(image.m_bytes.size()));
            if (!image.m_name.empty()) {
                text += std::format("「{}」", image.m_name);
            }
            text += '\n';
        }

        if (!model.m_extensionsUsed.empty()) {
            text += "  拡張:";
            for (const std::string& extension : model.m_extensionsUsed) {
                text += ' ';
                text += extension;
            }
            text += '\n';
        }
        if (!model.m_ignoredExtensions.empty()) {
            text += "  読まずに捨てる材質の拡張:";
            for (const std::string& extension : model.m_ignoredExtensions) {
                text += ' ';
                text += extension;
            }
            text += '\n';
        }
        bool hasSkin = false;
        for (const GlbNode& node : model.m_nodes) {
            hasSkin = hasSkin || node.m_hasSkin;
        }
        if (hasSkin || model.m_animationCount > 0) {
            text += std::format("  動く物: スキン {}、アニメーション {}（軽くする所は、動かない形だけを扱うので断る）\n", hasSkin ? "あり" : "無し", model.m_animationCount);
        }
        return text;
    }

    std::string FormatFlattenInfo(const FlattenStats& stats, const FlatMesh& mesh, const ReduceSettings& settings) {
        std::string text = std::format("  焼き込みと溶接（入力の上 {}、前 {} を、+Y と +Z に向け直した）:\n", ToString(settings.m_up), ToString(settings.m_forward));
        text += std::format("    描く部分 {}", stats.m_drawnPrimitiveCount);
        if (stats.m_droppedPrimitiveCount > 0) {
            text += std::format("（捨てた部分 {}、三角形 {}、箱 {:.4f} × {:.4f} × {:.4f} m）", stats.m_droppedPrimitiveCount, FormatCount(stats.m_droppedTriangleCount),
                                stats.m_droppedSize[0], stats.m_droppedSize[1], stats.m_droppedSize[2]);
        }
        text += std::format("、裏返しを直した部分 {}、法線を作った部分 {}、UV の無い部分 {}\n", stats.m_mirroredPrimitiveCount, stats.m_generatedNormalPrimitiveCount,
                            stats.m_missingTexCoordPrimitiveCount);
        for (const std::string& name : stats.m_unmatchedDropNames) {
            text += std::format("    注意: --drop-material「{}」はどの部分にも当たらなかった\n", name);
        }
        const double weldRatio = stats.m_inputVertexCount > 0 ? 100.0 * static_cast<double>(stats.m_weldedVertexCount) / static_cast<double>(stats.m_inputVertexCount) : 0.0;
        text += std::format("    頂点 {} → 溶接して {}（{:.1f} %）、三角形 {} → {}（溶接で点か線になって捨てた {}）\n", FormatCount(stats.m_inputVertexCount),
                            FormatCount(stats.m_weldedVertexCount), weldRatio, FormatCount(stats.m_inputTriangleCount), FormatCount(stats.m_triangleCount),
                            FormatCount(stats.m_inputTriangleCount - stats.m_triangleCount));
        text += std::format("    材質 {} → {}（名前だけが違う同じ値の材質をまとめた）\n", stats.m_inputMaterialCount, mesh.m_materials.size());
        text += std::format("    箱の大きさ {:.4f} × {:.4f} × {:.4f} m", mesh.m_boundsMax[0] - mesh.m_boundsMin[0], mesh.m_boundsMax[1] - mesh.m_boundsMin[1],
                            mesh.m_boundsMax[2] - mesh.m_boundsMin[2]);
        if (settings.m_length.has_value()) {
            const double longest = std::max({ stats.m_sizeBeforeScale[0], stats.m_sizeBeforeScale[1], stats.m_sizeBeforeScale[2] });
            text += std::format("（長さ合わせ: いちばん長い向き {:.4f} m を {:.4f} m に。× {:.6g}）", longest, *settings.m_length, stats.m_scale);
        } else if (settings.m_referenceSize.has_value()) {
            text += std::format("（見本の大きさ合わせ: 捨てた部分の長い辺を {:.4f} m に。× {:.6g}）", *settings.m_referenceSize, stats.m_scale);
        }
        text += '\n';

        // サブメッシュごとの数と箱
        text += "    サブメッシュ（材質ごと）:\n";
        std::vector<bool> isCounted(mesh.m_vertices.size(), false);
        for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
            std::array<double, 3> minimum{ std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity() };
            std::array<double, 3> maximum{ -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() };
            std::size_t vertexCount = 0;
            for (std::uint32_t i = 0; i < subMesh.m_indexCount; ++i) {
                const std::uint32_t index = mesh.m_indices[subMesh.m_indexStart + i];
                if (!isCounted[index]) {
                    isCounted[index] = true;
                    ++vertexCount;
                }
                const FlatVertex& vertex = mesh.m_vertices[index];
                for (std::size_t k = 0; k < 3; ++k) {
                    minimum[k] = std::min(minimum[k], static_cast<double>(vertex.m_position[k]));
                    maximum[k] = std::max(maximum[k], static_cast<double>(vertex.m_position[k]));
                }
            }
            const GlbMaterial& material = mesh.m_materials[subMesh.m_material];
            text += std::format("      {}「{}」: 三角形 {}、頂点 {}、箱 {:.4f} × {:.4f} × {:.4f} m\n", subMesh.m_material, material.m_name, FormatCount(subMesh.m_indexCount / 3),
                                FormatCount(vertexCount), maximum[0] - minimum[0], maximum[1] - minimum[1], maximum[2] - minimum[2]);
        }
        return text;
    }

    std::string FormatReduceResult(const ReduceResult& result) {
        std::string text = std::format("{}\n  → {}（{}）\n", result.m_inputText, result.m_outputText, result.m_name);
        const FlattenStats& flatten = result.m_flatten;
        text += std::format("  三角形 {} → 溶接の後 {}", FormatCount(result.m_input.m_triangleCount), FormatCount(flatten.m_triangleCount));
        if (result.m_targetTriangleCount.has_value()) {
            text += std::format(" → 書き出し {}（目標 {}", FormatCount(result.m_outputTriangleCount), FormatCount(*result.m_targetTriangleCount));
            if (result.m_isSimplified) {
                text += std::format("、誤差 {:.6f}（箱の対角線に対する割合）、縮めた先に足した頂点 {}", result.m_simplifyError, FormatCount(result.m_addedVertexCount));
                if (result.m_uvExtrapolationTextureSize > 0) {
                    text += std::format("、UV を島の外へ {} 画素まで（長い辺 {} の絵で UV {:.5f}。{}）", result.m_uvExtrapolationPixels, result.m_uvExtrapolationTextureSize,
                                        result.m_maxUvExtrapolation, result.m_isUvClamped ? "超える分は島の側へ寄せる" : "超える縮めはしない");
                }
            }
            text += "）";
        } else {
            text += std::format(" → 書き出し {}（目標なし）", FormatCount(result.m_outputTriangleCount));
        }
        text += '\n';
        text += std::format("  頂点 {} → 溶接の後 {} → 書き出し {}、部分 {}、材質 {}", FormatCount(result.m_input.m_vertexCount), FormatCount(flatten.m_weldedVertexCount),
                            FormatCount(result.m_outputVertexCount), result.m_outputPrimitiveCount, result.m_outputMaterialCount);
        if (result.m_convertedUnlitCount > 0) {
            text += std::format("（光を当てない印を外して PBR にした {}）", result.m_convertedUnlitCount);
        }
        text += '\n';
        if (result.m_outputTriangleCount > 0) {
            const double triangles = static_cast<double>(result.m_outputTriangleCount);
            text += std::format("  頂点キャッシュの外れ（三角形あたり。16 の模型）{:.3f} → {:.3f}（三角形を並べ替えた）\n", static_cast<double>(result.m_cacheMissesBefore) / triangles,
                                static_cast<double>(result.m_cacheMissesAfter) / triangles);
        }
        if (flatten.m_droppedPrimitiveCount > 0) {
            text += std::format("  捨てた部分 {}（三角形 {}、箱 {:.4f} × {:.4f} × {:.4f} m）\n", flatten.m_droppedPrimitiveCount, FormatCount(flatten.m_droppedTriangleCount),
                                flatten.m_droppedSize[0], flatten.m_droppedSize[1], flatten.m_droppedSize[2]);
        }
        text += std::format("  箱の大きさ {:.4f} × {:.4f} × {:.4f} m", result.m_boundsMax[0] - result.m_boundsMin[0], result.m_boundsMax[1] - result.m_boundsMin[1],
                            result.m_boundsMax[2] - result.m_boundsMin[2]);
        if (flatten.m_scale != 1.0) {
            text += std::format("（大きさ合わせ × {:.6g}）", flatten.m_scale);
        }
        text += '\n';
        for (const PageMergeReport& merge : result.m_pageMerges) {
            text += std::format("  テクスチャの枚: {} 枚を 1 枚（{} × {}、格子 {} × {}）にまとめ、部分を 1 つにした\n", merge.m_pageCount, merge.m_atlasWidth, merge.m_atlasHeight,
                                merge.m_columns, merge.m_rows);
        }
        for (const DilateReport& dilate : result.m_dilates) {
            const std::string size = (dilate.m_sourceWidth == dilate.m_width && dilate.m_sourceHeight == dilate.m_height)
                                         ? std::format("{} × {}", dilate.m_width, dilate.m_height)
                                         : std::format("{} × {} を {} × {} に縮めて", dilate.m_sourceWidth, dilate.m_sourceHeight, dilate.m_width, dilate.m_height);
            text += std::format("  にじませ: 画像 {}（{}）の島の外へ広げた画素 {}（島の画素 {}）\n", dilate.m_imageIndex, size, FormatCount(dilate.m_filledPixels),
                                FormatCount(dilate.m_islandPixels));
        }
        for (const ImageReport& image : result.m_images) {
            text += std::format("  画像 {}: {} {} × {}、{}", image.m_sourceIndex, image.m_sourceMimeType, image.m_sourceWidth, image.m_sourceHeight, FormatMegabytes(image.m_sourceBytes));
            if (image.m_isReencoded) {
                text += std::format(" → {} {} × {}、{}\n", image.m_mimeType, image.m_width, image.m_height, FormatMegabytes(image.m_bytes));
            } else {
                text += " → そのまま\n";
            }
        }
        text += std::format("  ファイル {} → {}\n", FormatMegabytes(result.m_inputBytes), FormatMegabytes(result.m_outputBytes));
        if (!result.m_previewText.empty()) {
            text += std::format("  見比べの絵: {}（左が元、右が軽くした形。上の段が正面、下の段が斜め上。{:.2f} 秒）\n", result.m_previewText, result.m_secondsPreview);
        }
        text += std::format("  時間: 読み {:.2f} 秒、焼き込みと溶接 {:.2f} 秒、枚のまとめ {:.2f} 秒、にじませ {:.2f} 秒、減らす {:.2f} 秒、詰めと画像 {:.2f} 秒、書き出し {:.2f} 秒、"
                            "合わせて {:.2f} 秒\n",
                            result.m_secondsRead, result.m_secondsFlatten, result.m_secondsPages, result.m_secondsDilate, result.m_secondsSimplify, result.m_secondsTextures,
                            result.m_secondsWrite, result.m_secondsTotal);
        for (const std::string& name : flatten.m_unmatchedDropNames) {
            text += std::format("  注意: --drop-material「{}」はどの部分にも当たらなかった\n", name);
        }
        for (const std::string& note : result.m_notes) {
            text += std::format("  注意: {}\n", note);
        }
        return text;
    }

    Engine::JsonValue MakeReduceResultJson(const ReduceResult& result) {
        const auto size3 = [](const std::array<double, 3>& minimum, const std::array<double, 3>& maximum) {
            Engine::JsonValue array = Engine::JsonValue::MakeArray();
            for (std::size_t k = 0; k < 3; ++k) {
                array.Add(maximum[k] - minimum[k]);
            }
            return array;
        };
        Engine::JsonValue json = Engine::JsonValue::MakeObject();
        json.Set("input", result.m_inputText);
        json.Set("output", result.m_outputText);
        json.Set("name", result.m_name);
        Engine::JsonValue input = Engine::JsonValue::MakeObject();
        input.Set("bytes", result.m_inputBytes);
        input.Set("meshes", result.m_input.m_meshCount);
        input.Set("primitives", result.m_input.m_primitiveCount);
        input.Set("vertices", result.m_input.m_vertexCount);
        input.Set("triangles", result.m_input.m_triangleCount);
        input.Set("materials", result.m_input.m_materialCount);
        input.Set("images", result.m_input.m_imageCount);
        json.Set("inputCounts", std::move(input));
        const FlattenStats& flatten = result.m_flatten;
        Engine::JsonValue flattened = Engine::JsonValue::MakeObject();
        flattened.Set("drawnPrimitives", flatten.m_drawnPrimitiveCount);
        flattened.Set("droppedPrimitives", flatten.m_droppedPrimitiveCount);
        flattened.Set("droppedTriangles", flatten.m_droppedTriangleCount);
        flattened.Set("mirroredPrimitives", flatten.m_mirroredPrimitiveCount);
        flattened.Set("generatedNormalPrimitives", flatten.m_generatedNormalPrimitiveCount);
        flattened.Set("verticesBeforeWeld", flatten.m_inputVertexCount);
        flattened.Set("verticesAfterWeld", flatten.m_weldedVertexCount);
        flattened.Set("trianglesAfterWeld", flatten.m_triangleCount);
        flattened.Set("scale", flatten.m_scale);
        json.Set("flatten", std::move(flattened));
        if (result.m_targetTriangleCount.has_value()) {
            json.Set("targetTriangles", *result.m_targetTriangleCount);
        }
        json.Set("simplified", result.m_isSimplified);
        json.Set("simplifyError", static_cast<double>(result.m_simplifyError));
        json.Set("addedVertices", result.m_addedVertexCount);
        if (result.m_isSimplified) {
            // UV を島の外へ出してよい幅（テクスチャが無く限り無く出すときは、絵の大きさを 0、UV を null にする。JSON は無限大を書けない）
            Engine::JsonValue extrapolation = Engine::JsonValue::MakeObject();
            extrapolation.Set("pixels", result.m_uvExtrapolationPixels);
            extrapolation.Set("textureSize", result.m_uvExtrapolationTextureSize);
            if (std::isfinite(result.m_maxUvExtrapolation)) {
                extrapolation.Set("uv", static_cast<double>(result.m_maxUvExtrapolation));
            } else {
                extrapolation.Set("uv", nullptr);
            }
            extrapolation.Set("clamp", result.m_isUvClamped);
            json.Set("uvExtrapolation", std::move(extrapolation));
        }
        Engine::JsonValue output = Engine::JsonValue::MakeObject();
        output.Set("bytes", result.m_outputBytes);
        output.Set("primitives", result.m_outputPrimitiveCount);
        output.Set("vertices", result.m_outputVertexCount);
        output.Set("triangles", result.m_outputTriangleCount);
        output.Set("materials", result.m_outputMaterialCount);
        output.Set("cacheMissesBefore", result.m_cacheMissesBefore);
        output.Set("cacheMissesAfter", result.m_cacheMissesAfter);
        output.Set("convertedUnlitMaterials", result.m_convertedUnlitCount);
        output.Set("size", size3(result.m_boundsMin, result.m_boundsMax));
        json.Set("outputCounts", std::move(output));
        Engine::JsonValue images = Engine::JsonValue::MakeArray();
        for (const ImageReport& image : result.m_images) {
            Engine::JsonValue item = Engine::JsonValue::MakeObject();
            item.Set("sourceIndex", image.m_sourceIndex);
            item.Set("sourceMimeType", image.m_sourceMimeType);
            item.Set("sourceWidth", image.m_sourceWidth);
            item.Set("sourceHeight", image.m_sourceHeight);
            item.Set("sourceBytes", image.m_sourceBytes);
            item.Set("mimeType", image.m_mimeType);
            item.Set("width", image.m_width);
            item.Set("height", image.m_height);
            item.Set("bytes", image.m_bytes);
            item.Set("reencoded", image.m_isReencoded);
            images.Add(std::move(item));
        }
        json.Set("images", std::move(images));
        Engine::JsonValue pageMerges = Engine::JsonValue::MakeArray();
        for (const PageMergeReport& merge : result.m_pageMerges) {
            Engine::JsonValue item = Engine::JsonValue::MakeObject();
            item.Set("pages", merge.m_pageCount);
            item.Set("columns", merge.m_columns);
            item.Set("rows", merge.m_rows);
            item.Set("width", merge.m_atlasWidth);
            item.Set("height", merge.m_atlasHeight);
            pageMerges.Add(std::move(item));
        }
        json.Set("pageMerges", std::move(pageMerges));
        Engine::JsonValue dilates = Engine::JsonValue::MakeArray();
        for (const DilateReport& dilate : result.m_dilates) {
            Engine::JsonValue item = Engine::JsonValue::MakeObject();
            item.Set("image", dilate.m_imageIndex);
            item.Set("sourceWidth", dilate.m_sourceWidth);
            item.Set("sourceHeight", dilate.m_sourceHeight);
            item.Set("width", dilate.m_width);
            item.Set("height", dilate.m_height);
            item.Set("islandPixels", dilate.m_islandPixels);
            item.Set("filledPixels", dilate.m_filledPixels);
            dilates.Add(std::move(item));
        }
        json.Set("dilates", std::move(dilates));
        Engine::JsonValue seconds = Engine::JsonValue::MakeObject();
        seconds.Set("read", result.m_secondsRead);
        seconds.Set("flatten", result.m_secondsFlatten);
        seconds.Set("pages", result.m_secondsPages);
        seconds.Set("dilate", result.m_secondsDilate);
        seconds.Set("simplify", result.m_secondsSimplify);
        seconds.Set("textures", result.m_secondsTextures);
        seconds.Set("write", result.m_secondsWrite);
        seconds.Set("total", result.m_secondsTotal);
        json.Set("seconds", std::move(seconds));
        Engine::JsonValue notes = Engine::JsonValue::MakeArray();
        for (const std::string& note : result.m_notes) {
            notes.Add(note);
        }
        json.Set("notes", std::move(notes));
        if (!result.m_previewText.empty()) {
            json.Set("preview", result.m_previewText);
        }
        return json;
    }
} // namespace MeshReduce
