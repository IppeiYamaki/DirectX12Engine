#include "GlbFlatten.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <limits>
#include <string_view>
#include <unordered_map>

#include "Engine/Utility/Logger.h"

namespace MeshReduce {
    namespace {
        /// @brief 4 × 4 の行列（列優先。m[列 * 4 + 行]。glTF の matrix と同じ並び）。
        using Matrix4 = std::array<double, 16>;

        constexpr Matrix4 kIdentity{ 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0 };

        /// @brief 節の木の深さの上限（輪や壊れた木で止まらないように）。
        constexpr std::size_t kMaxNodeDepth = 1024;

        /// @brief 部分の頂点を詰めるときの、使わない頂点の印。
        constexpr std::uint32_t kUnusedVertex = std::numeric_limits<std::uint32_t>::max();

        /// @brief 部分の三角形が使う頂点の番号を、初めて使う順に並べる（複数の部分が 1 つの accessor を共有していても、自分の三角形が指す頂点だけ）。
        /// @param outLocalOf 元の頂点の番号 → 並べた番号（使わない頂点は kUnusedVertex）
        [[nodiscard]] std::vector<std::uint32_t> CollectUsedVertices(const GlbPrimitive& primitive, std::vector<std::uint32_t>& outLocalOf) {
            outLocalOf.assign(primitive.m_positions.size(), kUnusedVertex);
            std::vector<std::uint32_t> used;
            for (const std::uint32_t index : primitive.m_indices) {
                if (outLocalOf[index] == kUnusedVertex) {
                    outLocalOf[index] = static_cast<std::uint32_t>(used.size());
                    used.push_back(index);
                }
            }
            return used;
        }

        /// @brief a × b。
        [[nodiscard]] Matrix4 Multiply(const Matrix4& a, const Matrix4& b) {
            Matrix4 result{};
            for (int column = 0; column < 4; ++column) {
                for (int row = 0; row < 4; ++row) {
                    double sum = 0.0;
                    for (int k = 0; k < 4; ++k) {
                        sum += a[k * 4 + row] * b[column * 4 + k];
                    }
                    result[column * 4 + row] = sum;
                }
            }
            return result;
        }

        /// @brief 軸の向きの単位ベクトル。
        [[nodiscard]] std::array<double, 3> ToVector(AxisDirection direction) {
            switch (direction) {
            case AxisDirection::PositiveX: return { 1.0, 0.0, 0.0 };
            case AxisDirection::NegativeX: return { -1.0, 0.0, 0.0 };
            case AxisDirection::PositiveY: return { 0.0, 1.0, 0.0 };
            case AxisDirection::NegativeY: return { 0.0, -1.0, 0.0 };
            case AxisDirection::PositiveZ: return { 0.0, 0.0, 1.0 };
            case AxisDirection::NegativeZ: return { 0.0, 0.0, -1.0 };
            }
            return { 0.0, 1.0, 0.0 };
        }

        /// @brief 入力の上の向きを +Y に、前の向きを +Z に向け直す回転（行が 右・上・前 の行列。右は 上 × 前 で、行列式は 1）。
        [[nodiscard]] Matrix4 MakeOrientation(AxisDirection up, AxisDirection forward) {
            const std::array<double, 3> u = ToVector(up);
            const std::array<double, 3> f = ToVector(forward);
            const std::array<double, 3> r{ u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0] };
            Matrix4 result = kIdentity;
            for (int column = 0; column < 3; ++column) {
                result[column * 4 + 0] = r[static_cast<std::size_t>(column)];
                result[column * 4 + 1] = u[static_cast<std::size_t>(column)];
                result[column * 4 + 2] = f[static_cast<std::size_t>(column)];
            }
            return result;
        }

        /// @brief 法線を回す 3 × 3（変換の 3 × 3 の逆の転置。行優先 n[行 * 3 + 列]）と、3 × 3 の行列式。
        struct NormalMatrix final {
            std::array<double, 9> m_values{};
            double m_determinant = 0.0;
        };

        /// @brief 変換の 3 × 3 の余因子から、法線を回す行列を作る（逆の転置 = 余因子 ÷ 行列式）。
        [[nodiscard]] NormalMatrix MakeNormalMatrix(const Matrix4& m) {
            // a[行][列] = m[列 * 4 + 行]
            const auto a = [&m](int row, int column) { return m[column * 4 + row]; };
            NormalMatrix result;
            std::array<double, 9>& c = result.m_values;
            c[0] = a(1, 1) * a(2, 2) - a(1, 2) * a(2, 1);
            c[1] = -(a(1, 0) * a(2, 2) - a(1, 2) * a(2, 0));
            c[2] = a(1, 0) * a(2, 1) - a(1, 1) * a(2, 0);
            c[3] = -(a(0, 1) * a(2, 2) - a(0, 2) * a(2, 1));
            c[4] = a(0, 0) * a(2, 2) - a(0, 2) * a(2, 0);
            c[5] = -(a(0, 0) * a(2, 1) - a(0, 1) * a(2, 0));
            c[6] = a(0, 1) * a(1, 2) - a(0, 2) * a(1, 1);
            c[7] = -(a(0, 0) * a(1, 2) - a(0, 2) * a(1, 0));
            c[8] = a(0, 0) * a(1, 1) - a(0, 1) * a(1, 0);
            result.m_determinant = a(0, 0) * c[0] + a(0, 1) * c[1] + a(0, 2) * c[2];
            if (result.m_determinant != 0.0) {
                for (double& value : c) {
                    value /= result.m_determinant;
                }
            }
            return result;
        }

        /// @brief 長さ 1 に直す（長さが 0 なら上向き）。
        [[nodiscard]] std::array<float, 3> Normalize(double x, double y, double z) {
            const double length = std::sqrt(x * x + y * y + z * z);
            if (!(length > 1e-30)) {
                return { 0.0f, 1.0f, 0.0f };
            }
            return { static_cast<float>(x / length), static_cast<float>(y / length), static_cast<float>(z / length) };
        }

        /// @brief 1 つの材質の、まとめた後の番号を決めるための鍵（名前を除いた値と、そろえた画像の番号）。
        [[nodiscard]] GlbMaterial MakeMaterialKey(const GlbMaterial& material) {
            GlbMaterial key = material;
            key.m_name.clear();
            return key;
        }

        /// @brief 溶接の鍵（位置・法線・UV のビット。-0 は +0 にそろえる）。
        struct VertexKey final {
            std::array<std::uint32_t, 8> m_bits{};

            [[nodiscard]] bool operator==(const VertexKey& other) const = default;
        };

        /// @brief 溶接の鍵のハッシュ（FNV-1a を 32 ビットの語ごとに）。
        struct VertexKeyHash final {
            [[nodiscard]] std::size_t operator()(const VertexKey& key) const {
                std::uint64_t hash = 1469598103934665603ULL;
                for (const std::uint32_t bits : key.m_bits) {
                    hash ^= bits;
                    hash *= 1099511628211ULL;
                }
                return static_cast<std::size_t>(hash ^ (hash >> 32));
            }
        };

        /// @brief float のビット（-0 は +0 にする）。
        [[nodiscard]] std::uint32_t ToBits(float value) {
            if (value == 0.0f) {
                value = 0.0f;
            }
            return std::bit_cast<std::uint32_t>(value);
        }

        [[nodiscard]] VertexKey MakeVertexKey(const FlatVertex& vertex) {
            return VertexKey{ { ToBits(vertex.m_position[0]), ToBits(vertex.m_position[1]), ToBits(vertex.m_position[2]), ToBits(vertex.m_normal[0]),
                                ToBits(vertex.m_normal[1]), ToBits(vertex.m_normal[2]), ToBits(vertex.m_texCoord[0]), ToBits(vertex.m_texCoord[1]) } };
        }

        /// @brief まとめる前の 1 つの材質の組（同じ材質の部分の頂点と三角形）。
        struct MaterialGroup final {
            std::vector<FlatVertex> m_vertices;
            std::vector<std::uint32_t> m_indices; ///< 組の中の頂点の番号
        };

        /// @brief 節を辿る途中の状態。
        struct FlattenContext final {
            const GlbModel* m_model = nullptr;
            Matrix4 m_orientation = kIdentity;
            std::vector<int> m_imageCanonical;                     ///< 画像の番号 → 同じバイトの画像の最初の番号
            std::vector<GlbMaterial> m_materialKeys;               ///< まとめた材質の鍵（使う順）
            std::vector<GlbMaterial> m_materials;                  ///< まとめた材質（最初に使った物の名前を残す）
            std::vector<MaterialGroup> m_groups;                   ///< まとめた材質ごとの組
            std::vector<bool> m_isVisited;                         ///< 節を辿ったか（2 回辿る木は壊れている）
            std::vector<bool> m_isInputMaterialUsed;               ///< 元の材質を使ったか（最後の要素は既定の材質）
            const std::vector<std::string>* m_dropNames = nullptr;  ///< 捨てる材質の名前（--drop-material）
            std::vector<bool> m_isDropNameMatched;                 ///< 捨てる名前が、どれかの部分に当たったか
            std::array<double, 3> m_droppedMin{ std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity() };
            std::array<double, 3> m_droppedMax{ -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() };
            FlattenStats* m_stats = nullptr;
        };

        /// @brief 部分の材質の名前が、捨てる名前のどれかと同じか（当たった名前に印を付ける。既定の材質は名前が無いので当たらない）。
        [[nodiscard]] bool IsDroppedMaterial(FlattenContext& context, int materialIndex) {
            if (materialIndex < 0) {
                return false;
            }
            const std::string& name = context.m_model->m_materials[static_cast<std::size_t>(materialIndex)].m_name;
            bool isDropped = false;
            for (std::size_t i = 0; i < context.m_dropNames->size(); ++i) {
                if ((*context.m_dropNames)[i] == name) {
                    context.m_isDropNameMatched[i] = true;
                    isDropped = true;
                }
            }
            return isDropped;
        }

        /// @brief 元の材質の番号（-1 は既定）を、まとめた材質の番号にする（初めての値なら足す）。
        [[nodiscard]] std::optional<std::uint32_t> TryResolveMaterial(FlattenContext& context, int materialIndex) {
            const GlbModel& model = *context.m_model;
            GlbMaterial material = materialIndex >= 0 ? model.m_materials[static_cast<std::size_t>(materialIndex)] : GlbMaterial{};
            const std::size_t usedSlot = materialIndex >= 0 ? static_cast<std::size_t>(materialIndex) : model.m_materials.size();
            if (!context.m_isInputMaterialUsed[usedSlot]) {
                context.m_isInputMaterialUsed[usedSlot] = true;
                ++context.m_stats->m_inputMaterialCount;
            }
            for (GlbTextureRef* ref : { &material.m_baseColorTexture, &material.m_metallicRoughnessTexture, &material.m_normalTexture, &material.m_occlusionTexture,
                                        &material.m_emissiveTexture }) {
                if (ref->IsEmpty()) {
                    continue;
                }
                if (ref->m_texCoord != 0) {
                    ENGINE_LOG_ERROR(std::format("failed: material {} uses TEXCOORD_{}; only TEXCOORD_0 is supported.", materialIndex, ref->m_texCoord));
                    return std::nullopt;
                }
                ref->m_image = context.m_imageCanonical[static_cast<std::size_t>(ref->m_image)];
            }
            const GlbMaterial key = MakeMaterialKey(material);
            for (std::size_t i = 0; i < context.m_materialKeys.size(); ++i) {
                if (context.m_materialKeys[i] == key) {
                    return static_cast<std::uint32_t>(i);
                }
            }
            context.m_materialKeys.push_back(key);
            context.m_materials.push_back(std::move(material));
            context.m_groups.emplace_back();
            return static_cast<std::uint32_t>(context.m_materials.size() - 1);
        }

        /// @brief 1 つの部分を焼いて、材質の組に足す。
        [[nodiscard]] bool TryAppendPrimitive(FlattenContext& context, const GlbPrimitive& primitive, const Matrix4& transform, std::string_view what) {
            std::vector<std::uint32_t> localOf;
            const std::vector<std::uint32_t> used = CollectUsedVertices(primitive, localOf);
            if (IsDroppedMaterial(context, primitive.m_material)) {
                ++context.m_stats->m_droppedPrimitiveCount;
                context.m_stats->m_droppedTriangleCount += primitive.m_indices.size() / 3;
                // 捨てた部分の箱（見本の立方体の大きさを報告し、--reference-size の倍率を決めるため。三角形が使う頂点だけ）
                for (const std::uint32_t source : used) {
                    const std::array<float, 3>& p = primitive.m_positions[source];
                    for (int row = 0; row < 3; ++row) {
                        const double value = transform[0 * 4 + row] * p[0] + transform[1 * 4 + row] * p[1] + transform[2 * 4 + row] * p[2] + transform[3 * 4 + row];
                        context.m_droppedMin[static_cast<std::size_t>(row)] = std::min(context.m_droppedMin[static_cast<std::size_t>(row)], value);
                        context.m_droppedMax[static_cast<std::size_t>(row)] = std::max(context.m_droppedMax[static_cast<std::size_t>(row)], value);
                    }
                }
                return true;
            }
            if (primitive.m_hasSkinWeights || primitive.m_hasMorphTargets) {
                ENGINE_LOG_ERROR(std::format("failed: {} has skin weights or morph targets; only static shapes are reduced.", what));
                return false;
            }
            const std::optional<std::uint32_t> material = TryResolveMaterial(context, primitive.m_material);
            if (!material.has_value()) {
                return false;
            }
            const NormalMatrix normalMatrix = MakeNormalMatrix(transform);
            if (!(std::abs(normalMatrix.m_determinant) > 1e-30)) {
                ENGINE_LOG_WARN(std::format("{} is flattened to zero size by its node transforms; skipped.", what));
                return true;
            }
            FlattenStats& stats = *context.m_stats;
            ++stats.m_drawnPrimitiveCount;
            // 道具が書き出さない欄（報告の注意に出す）
            stats.m_vertexColorPrimitiveCount += primitive.m_hasVertexColors ? 1 : 0;
            stats.m_otherTexCoordPrimitiveCount += primitive.m_hasOtherTexCoords ? 1 : 0;
            stats.m_tangentPrimitiveCount += primitive.m_hasTangents ? 1 : 0;
            const bool isMirrored = normalMatrix.m_determinant < 0.0;
            if (isMirrored) {
                ++stats.m_mirroredPrimitiveCount;
            }

            // 三角形が使う頂点だけを、使う順に写す（accessor を共有するほかの部分の頂点を、箱と数に入れない）
            MaterialGroup& group = context.m_groups[*material];
            const std::size_t base = group.m_vertices.size();
            const std::size_t vertexCount = used.size();
            if (base + vertexCount > std::numeric_limits<std::uint32_t>::max()) {
                ENGINE_LOG_ERROR(std::format("failed: {} makes too many vertices for 32-bit indices.", what));
                return false;
            }
            group.m_vertices.resize(base + vertexCount);
            const Matrix4& m = transform;
            for (std::size_t i = 0; i < vertexCount; ++i) {
                FlatVertex& vertex = group.m_vertices[base + i];
                const std::uint32_t source = used[i];
                const std::array<float, 3>& p = primitive.m_positions[source];
                for (int row = 0; row < 3; ++row) {
                    const double value = m[0 * 4 + row] * p[0] + m[1 * 4 + row] * p[1] + m[2 * 4 + row] * p[2] + m[3 * 4 + row];
                    vertex.m_position[static_cast<std::size_t>(row)] = static_cast<float>(value);
                }
                if (!primitive.m_normals.empty()) {
                    const std::array<float, 3>& n = primitive.m_normals[source];
                    const std::array<double, 9>& c = normalMatrix.m_values;
                    vertex.m_normal = Normalize(c[0] * n[0] + c[1] * n[1] + c[2] * n[2], c[3] * n[0] + c[4] * n[1] + c[5] * n[2], c[6] * n[0] + c[7] * n[1] + c[8] * n[2]);
                }
                if (!primitive.m_texCoords.empty()) {
                    vertex.m_texCoord = primitive.m_texCoords[source];
                }
            }
            if (primitive.m_texCoords.empty()) {
                ++stats.m_missingTexCoordPrimitiveCount;
            }

            const std::size_t indexBase = group.m_indices.size();
            group.m_indices.reserve(indexBase + primitive.m_indices.size());
            for (std::size_t t = 0; t + 2 < primitive.m_indices.size(); t += 3) {
                const auto i0 = static_cast<std::uint32_t>(base + localOf[primitive.m_indices[t]]);
                const auto i1 = static_cast<std::uint32_t>(base + localOf[primitive.m_indices[t + 1]]);
                const auto i2 = static_cast<std::uint32_t>(base + localOf[primitive.m_indices[t + 2]]);
                // 裏返しの変換では、三角形の向き（表）を保つために 2 つ目と 3 つ目を入れ替える
                group.m_indices.push_back(i0);
                group.m_indices.push_back(isMirrored ? i2 : i1);
                group.m_indices.push_back(isMirrored ? i1 : i2);
            }
            stats.m_inputTriangleCount += primitive.m_indices.size() / 3;
            stats.m_inputVertexCount += vertexCount;

            // 法線の無い部分は、焼いた後の面の法線を、面積で重み付けして頂点に足して作る（部分の中だけ）
            if (primitive.m_normals.empty()) {
                ++stats.m_generatedNormalPrimitiveCount;
                std::vector<std::array<double, 3>> sums(vertexCount, { 0.0, 0.0, 0.0 });
                for (std::size_t t = indexBase; t + 2 < group.m_indices.size(); t += 3) {
                    const std::array<float, 3>& a = group.m_vertices[group.m_indices[t]].m_position;
                    const std::array<float, 3>& b = group.m_vertices[group.m_indices[t + 1]].m_position;
                    const std::array<float, 3>& d = group.m_vertices[group.m_indices[t + 2]].m_position;
                    const double e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
                    const double e2x = d[0] - a[0], e2y = d[1] - a[1], e2z = d[2] - a[2];
                    const std::array<double, 3> face{ e1y * e2z - e1z * e2y, e1z * e2x - e1x * e2z, e1x * e2y - e1y * e2x };
                    for (std::size_t k = 0; k < 3; ++k) {
                        std::array<double, 3>& sum = sums[group.m_indices[t + k] - base];
                        sum[0] += face[0];
                        sum[1] += face[1];
                        sum[2] += face[2];
                    }
                }
                for (std::size_t i = 0; i < vertexCount; ++i) {
                    group.m_vertices[base + i].m_normal = Normalize(sums[i][0], sums[i][1], sums[i][2]);
                }
            }
            return true;
        }

        /// @brief 節とその子を辿って焼く。
        [[nodiscard]] bool TryVisitNode(FlattenContext& context, int nodeIndex, const Matrix4& parent, std::size_t depth) {
            const GlbModel& model = *context.m_model;
            if (depth > kMaxNodeDepth || context.m_isVisited[static_cast<std::size_t>(nodeIndex)]) {
                ENGINE_LOG_ERROR(std::format("failed: node {} is reached twice or too deep; the node graph is not a tree.", nodeIndex));
                return false;
            }
            context.m_isVisited[static_cast<std::size_t>(nodeIndex)] = true;
            const GlbNode& node = model.m_nodes[static_cast<std::size_t>(nodeIndex)];
            if (node.m_hasSkin) {
                ENGINE_LOG_ERROR(std::format("failed: node {} has a skin; only static shapes are reduced.", nodeIndex));
                return false;
            }
            const Matrix4 world = Multiply(parent, node.m_localMatrix);
            if (node.m_mesh >= 0) {
                const GlbMesh& mesh = model.m_meshes[static_cast<std::size_t>(node.m_mesh)];
                for (std::size_t p = 0; p < mesh.m_primitives.size(); ++p) {
                    if (!TryAppendPrimitive(context, mesh.m_primitives[p], world, std::format("meshes[{}].primitives[{}]", node.m_mesh, p))) {
                        return false;
                    }
                }
            }
            for (const int child : node.m_children) {
                if (!TryVisitNode(context, child, world, depth + 1)) {
                    return false;
                }
            }
            return true;
        }
    } // namespace

    std::optional<FlatMesh> TryFlattenModel(const GlbModel& model, const ReduceSettings& settings, FlattenStats& outStats) {
        outStats = FlattenStats{};
        if (model.m_animationCount > 0) {
            ENGINE_LOG_ERROR(std::format("failed: the model has {} animations; only static shapes are reduced.", model.m_animationCount));
            return std::nullopt;
        }
        FlattenContext context;
        context.m_model = &model;
        context.m_stats = &outStats;
        context.m_orientation = MakeOrientation(settings.m_up, settings.m_forward);
        context.m_isVisited.assign(model.m_nodes.size(), false);
        context.m_isInputMaterialUsed.assign(model.m_materials.size() + 1, false);
        context.m_dropNames = &settings.m_droppedMaterialNames;
        context.m_isDropNameMatched.assign(settings.m_droppedMaterialNames.size(), false);
        // 同じバイトの画像を 1 つにそろえる（写真のモデルの書き出しは、同じ画像を部分ごとに入れていることがある）
        context.m_imageCanonical.resize(model.m_images.size());
        for (std::size_t i = 0; i < model.m_images.size(); ++i) {
            context.m_imageCanonical[i] = static_cast<int>(i);
            for (std::size_t j = 0; j < i; ++j) {
                if (model.m_images[j].m_bytes == model.m_images[i].m_bytes) {
                    context.m_imageCanonical[i] = context.m_imageCanonical[j];
                    break;
                }
            }
        }
        for (const int root : model.m_sceneRoots) {
            if (!TryVisitNode(context, root, context.m_orientation, 0)) {
                return std::nullopt;
            }
        }
        for (std::size_t i = 0; i < settings.m_droppedMaterialNames.size(); ++i) {
            if (!context.m_isDropNameMatched[i]) {
                outStats.m_unmatchedDropNames.push_back(settings.m_droppedMaterialNames[i]);
                ENGINE_LOG_WARN(std::format("--drop-material {} matched no part.", settings.m_droppedMaterialNames[i]));
            }
        }
        if (outStats.m_drawnPrimitiveCount == 0) {
            ENGINE_LOG_ERROR("failed: the scene draws no triangles.");
            return std::nullopt;
        }

        // 箱の大きさと、長さ合わせ
        std::array<double, 3> minimum{ std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity() };
        std::array<double, 3> maximum{ -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() };
        for (const MaterialGroup& group : context.m_groups) {
            for (const FlatVertex& vertex : group.m_vertices) {
                for (std::size_t k = 0; k < 3; ++k) {
                    minimum[k] = std::min(minimum[k], static_cast<double>(vertex.m_position[k]));
                    maximum[k] = std::max(maximum[k], static_cast<double>(vertex.m_position[k]));
                }
            }
        }
        for (std::size_t k = 0; k < 3; ++k) {
            outStats.m_sizeBeforeScale[k] = maximum[k] - minimum[k];
            outStats.m_droppedSize[k] = outStats.m_droppedPrimitiveCount > 0 ? context.m_droppedMax[k] - context.m_droppedMin[k] : 0.0;
        }
        if (settings.m_length.has_value() || settings.m_referenceSize.has_value()) {
            if (settings.m_length.has_value()) {
                const double longest = std::max({ outStats.m_sizeBeforeScale[0], outStats.m_sizeBeforeScale[1], outStats.m_sizeBeforeScale[2] });
                if (!(longest > 0.0)) {
                    ENGINE_LOG_ERROR("failed: the model has no size, so --length cannot scale it.");
                    return std::nullopt;
                }
                outStats.m_scale = *settings.m_length / longest;
            } else {
                // 捨てた部分（見本の立方体）の長い辺を、見本の本当の大きさにする
                const double reference = std::max({ outStats.m_droppedSize[0], outStats.m_droppedSize[1], outStats.m_droppedSize[2] });
                if (outStats.m_droppedPrimitiveCount == 0 || !(reference > 0.0)) {
                    ENGINE_LOG_ERROR("failed: --reference-size needs a dropped part (--drop-material) with a size.");
                    return std::nullopt;
                }
                outStats.m_scale = *settings.m_referenceSize / reference;
            }
            const auto scale = static_cast<float>(outStats.m_scale);
            for (MaterialGroup& group : context.m_groups) {
                for (FlatVertex& vertex : group.m_vertices) {
                    for (float& value : vertex.m_position) {
                        value *= scale;
                    }
                }
            }
            for (std::size_t k = 0; k < 3; ++k) {
                minimum[k] *= outStats.m_scale;
                maximum[k] *= outStats.m_scale;
                outStats.m_droppedSize[k] *= outStats.m_scale;
            }
        }

        // 材質の組ごとに溶接して、1 つの形に並べる
        FlatMesh result;
        result.m_materials = std::move(context.m_materials);
        result.m_boundsMin = minimum;
        result.m_boundsMax = maximum;
        for (std::size_t g = 0; g < context.m_groups.size(); ++g) {
            MaterialGroup& group = context.m_groups[g];
            if (group.m_indices.empty()) {
                continue;
            }
            std::unordered_map<VertexKey, std::uint32_t, VertexKeyHash> lookup;
            lookup.reserve(group.m_vertices.size());
            std::vector<std::uint32_t> remap(group.m_vertices.size());
            const auto base = static_cast<std::uint32_t>(result.m_vertices.size());
            for (std::size_t i = 0; i < group.m_vertices.size(); ++i) {
                const auto [it, isInserted] = lookup.try_emplace(MakeVertexKey(group.m_vertices[i]), static_cast<std::uint32_t>(result.m_vertices.size() - base));
                if (isInserted) {
                    result.m_vertices.push_back(group.m_vertices[i]);
                }
                remap[i] = base + it->second;
            }
            FlatSubMesh subMesh;
            subMesh.m_indexStart = static_cast<std::uint32_t>(result.m_indices.size());
            subMesh.m_material = static_cast<std::uint32_t>(g);
            for (std::size_t t = 0; t + 2 < group.m_indices.size(); t += 3) {
                const std::uint32_t i0 = remap[group.m_indices[t]];
                const std::uint32_t i1 = remap[group.m_indices[t + 1]];
                const std::uint32_t i2 = remap[group.m_indices[t + 2]];
                if (i0 == i1 || i1 == i2 || i0 == i2) {
                    continue; // 溶接で点か線になった三角形
                }
                result.m_indices.push_back(i0);
                result.m_indices.push_back(i1);
                result.m_indices.push_back(i2);
            }
            subMesh.m_indexCount = static_cast<std::uint32_t>(result.m_indices.size()) - subMesh.m_indexStart;
            if (subMesh.m_indexCount > 0) {
                result.m_subMeshes.push_back(subMesh);
            }
            group = MaterialGroup{}; // 大きな形の写しを早めに手放す
        }
        outStats.m_weldedVertexCount = result.m_vertices.size();
        outStats.m_triangleCount = result.m_indices.size() / 3;
        if (result.m_indices.empty()) {
            ENGINE_LOG_ERROR("failed: no triangles remain after welding.");
            return std::nullopt;
        }
        return result;
    }
} // namespace MeshReduce
