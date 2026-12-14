#include "PreviewRender.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <span>

#include "Engine/Utility/Logger.h"
#include "TextureShrinker.h"

namespace MeshReduce {
    namespace {
        /// @brief 1 画素を何倍の画素で描いてから縮めるか（縁を滑らかにする）。
        constexpr std::uint32_t kSupersample = 2;

        /// @brief 枠の周りの余白（枠の大きさに対する割合）。
        constexpr double kMargin = 0.06;

        /// @brief 背景の色と、枠の境の線の色。
        constexpr std::array<std::uint8_t, 3> kBackground{ 214, 214, 210 };
        constexpr std::array<std::uint8_t, 3> kSeparator{ 150, 150, 146 };

        using Vector = std::array<double, 3>;

        [[nodiscard]] double Dot(const Vector& a, const Vector& b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }

        [[nodiscard]] Vector Cross(const Vector& a, const Vector& b) {
            return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
        }

        [[nodiscard]] Vector Normalize(const Vector& v) {
            const double length = std::sqrt(Dot(v, v));
            return length > 0.0 ? Vector{ v[0] / length, v[1] / length, v[2] / length } : Vector{ 0.0, 0.0, 1.0 };
        }

        /// @brief 平行投影の向き（画面の右・上と、見る向き（カメラから奥へ））。
        struct ViewBasis final {
            Vector m_right{};
            Vector m_up{};
            Vector m_forward{};
        };

        /// @brief Y 軸まわりの回り（yaw）と見下ろす角（pitch）から、見る向きを作る（0 と 0 は、+Z の側から -Z を向いて見る正面）。
        [[nodiscard]] ViewBasis MakeView(double yawDegrees, double pitchDegrees) {
            constexpr double degree = 3.14159265358979323846 / 180.0;
            const double yaw = yawDegrees * degree;
            const double pitch = pitchDegrees * degree;
            const Vector toCamera{ std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
            ViewBasis view;
            view.m_forward = { -toCamera[0], -toCamera[1], -toCamera[2] };
            view.m_right = Normalize(Cross(view.m_forward, Vector{ 0.0, 1.0, 0.0 }));
            view.m_up = Normalize(Cross(view.m_right, view.m_forward));
            return view;
        }

        /// @brief 描くときの 1 つの材質（基本色の係数とテクスチャ、アルファの切り）。
        struct PreviewMaterial final {
            std::array<double, 4> m_factor{ 1.0, 1.0, 1.0, 1.0 };
            const Engine::ImageData* m_texture = nullptr;
            bool m_isAlphaTested = false; ///< MASK（alphaCutoff より小さい画素を描かない）
            bool m_isBlended = false;     ///< BLEND（不透明の物の後に、アルファで上から重ねる）
            double m_alphaCutoff = 0.5;
        };

        /// @brief テクスチャを、繰り返しで双線形に読む（0〜1 の RGBA）。
        [[nodiscard]] std::array<double, 4> SampleTexture(const Engine::ImageData& texture, double u, double v) {
            const double x = (u - std::floor(u)) * texture.m_width - 0.5;
            const double y = (v - std::floor(v)) * texture.m_height - 0.5;
            const double x0 = std::floor(x);
            const double y0 = std::floor(y);
            const double fx = x - x0;
            const double fy = y - y0;
            const auto wrap = [](double value, std::uint32_t size) {
                const auto n = static_cast<long long>(size);
                long long i = static_cast<long long>(value) % n;
                return static_cast<std::size_t>(i < 0 ? i + n : i);
            };
            std::array<double, 4> result{};
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    const double weight = (dx == 0 ? 1.0 - fx : fx) * (dy == 0 ? 1.0 - fy : fy);
                    const std::size_t column = wrap(x0 + dx, texture.m_width);
                    const std::size_t row = wrap(y0 + dy, texture.m_height);
                    const std::uint8_t* texel = texture.m_pixels.data() + (row * texture.m_width + column) * 4;
                    for (std::size_t c = 0; c < 4; ++c) {
                        result[c] += weight * (static_cast<double>(texel[c]) / 255.0);
                    }
                }
            }
            return result;
        }

        /// @brief 2 次元の写し（見る向きの右と上に写してから、枠の画素に合わせる拡大と中心）。
        struct ScreenFit final {
            double m_scale = 1.0;
            double m_centerX = 0.0;
            double m_centerY = 0.0;
        };

        /// @brief 形を、見る向きと枠に合わせて描く（奥行きの表は呼ぶ側が持つ）。
        /// @param isBlendPass BLEND の材質だけを描くか（false は、ほかの材質だけ。BLEND は奥行きで隠されるが、奥行きは書かずにアルファで重ねる）
        void RasterizeMesh(const FlatMesh& mesh, std::span<const PreviewMaterial> materials, const ViewBasis& view, const ScreenFit& fit, std::uint32_t width,
                           std::uint32_t height, bool isBlendPass, std::vector<double>& depth, std::vector<std::array<double, 3>>& color) {
            const Vector light = Normalize(Vector{ -view.m_forward[0] * 0.6 + view.m_up[0] * 0.5 - view.m_right[0] * 0.35,
                                                   -view.m_forward[1] * 0.6 + view.m_up[1] * 0.5 - view.m_right[1] * 0.35,
                                                   -view.m_forward[2] * 0.6 + view.m_up[2] * 0.5 - view.m_right[2] * 0.35 });
            const double halfWidth = width * 0.5;
            const double halfHeight = height * 0.5;
            // 頂点を画面に写す（x は右、y は下、奥行きは見る向き）
            std::vector<std::array<double, 3>> screen(mesh.m_vertices.size());
            for (std::size_t i = 0; i < mesh.m_vertices.size(); ++i) {
                const Vector p{ mesh.m_vertices[i].m_position[0], mesh.m_vertices[i].m_position[1], mesh.m_vertices[i].m_position[2] };
                screen[i] = { halfWidth + (Dot(p, view.m_right) - fit.m_centerX) * fit.m_scale, halfHeight - (Dot(p, view.m_up) - fit.m_centerY) * fit.m_scale, Dot(p, view.m_forward) };
            }
            for (const FlatSubMesh& subMesh : mesh.m_subMeshes) {
                const PreviewMaterial& material = materials[subMesh.m_material];
                if (material.m_isBlended != isBlendPass) {
                    continue;
                }
                for (std::uint32_t t = 0; t + 2 < subMesh.m_indexCount; t += 3) {
                    const std::uint32_t i0 = mesh.m_indices[subMesh.m_indexStart + t];
                    const std::uint32_t i1 = mesh.m_indices[subMesh.m_indexStart + t + 1];
                    const std::uint32_t i2 = mesh.m_indices[subMesh.m_indexStart + t + 2];
                    const std::array<double, 3>& a = screen[i0];
                    const std::array<double, 3>& b = screen[i1];
                    const std::array<double, 3>& c = screen[i2];
                    const double area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
                    if (std::abs(area) < 1e-12) {
                        continue;
                    }
                    const auto minX = static_cast<long long>(std::max(0.0, std::floor(std::min({ a[0], b[0], c[0] }))));
                    const auto maxX = static_cast<long long>(std::min(static_cast<double>(width) - 1.0, std::ceil(std::max({ a[0], b[0], c[0] }))));
                    const auto minY = static_cast<long long>(std::max(0.0, std::floor(std::min({ a[1], b[1], c[1] }))));
                    const auto maxY = static_cast<long long>(std::min(static_cast<double>(height) - 1.0, std::ceil(std::max({ a[1], b[1], c[1] }))));
                    for (long long y = minY; y <= maxY; ++y) {
                        for (long long x = minX; x <= maxX; ++x) {
                            const double px = static_cast<double>(x) + 0.5;
                            const double py = static_cast<double>(y) + 0.5;
                            const double w0 = ((b[0] - px) * (c[1] - py) - (b[1] - py) * (c[0] - px)) / area;
                            const double w1 = ((c[0] - px) * (a[1] - py) - (c[1] - py) * (a[0] - px)) / area;
                            const double w2 = 1.0 - w0 - w1;
                            if (w0 < 0.0 || w1 < 0.0 || w2 < 0.0) {
                                continue;
                            }
                            const double z = w0 * a[2] + w1 * b[2] + w2 * c[2];
                            const std::size_t pixel = static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x);
                            if (z >= depth[pixel]) {
                                continue;
                            }
                            const FlatVertex& v0 = mesh.m_vertices[i0];
                            const FlatVertex& v1 = mesh.m_vertices[i1];
                            const FlatVertex& v2 = mesh.m_vertices[i2];
                            std::array<double, 4> albedo = material.m_factor;
                            if (material.m_texture != nullptr) {
                                const double u = w0 * v0.m_texCoord[0] + w1 * v1.m_texCoord[0] + w2 * v2.m_texCoord[0];
                                const double v = w0 * v0.m_texCoord[1] + w1 * v1.m_texCoord[1] + w2 * v2.m_texCoord[1];
                                const std::array<double, 4> texel = SampleTexture(*material.m_texture, u, v);
                                for (std::size_t k = 0; k < 4; ++k) {
                                    albedo[k] *= texel[k];
                                }
                            }
                            if (material.m_isAlphaTested && albedo[3] < material.m_alphaCutoff) {
                                continue;
                            }
                            Vector normal = Normalize(Vector{ w0 * v0.m_normal[0] + w1 * v1.m_normal[0] + w2 * v2.m_normal[0],
                                                              w0 * v0.m_normal[1] + w1 * v1.m_normal[1] + w2 * v2.m_normal[1],
                                                              w0 * v0.m_normal[2] + w1 * v1.m_normal[2] + w2 * v2.m_normal[2] });
                            if (Dot(normal, view.m_forward) > 0.0) {
                                normal = { -normal[0], -normal[1], -normal[2] }; // 裏を向いた面は、両面として法線を返す
                            }
                            const double shade = 0.35 + 0.65 * std::max(0.0, Dot(normal, light));
                            if (isBlendPass) {
                                const double alpha = std::clamp(albedo[3], 0.0, 1.0);
                                for (std::size_t k = 0; k < 3; ++k) {
                                    color[pixel][k] = color[pixel][k] * (1.0 - alpha) + albedo[k] * shade * alpha;
                                }
                                continue;
                            }
                            depth[pixel] = z;
                            color[pixel] = { albedo[0] * shade, albedo[1] * shade, albedo[2] * shade };
                        }
                    }
                }
            }
        }

        /// @brief 1 つの向きの、元の形の箱に合わせた写し（2 つの形で同じ物を使う）。
        [[nodiscard]] ScreenFit MakeFit(const FlatMesh& mesh, const ViewBasis& view, std::uint32_t width, std::uint32_t height) {
            double minX = std::numeric_limits<double>::infinity();
            double maxX = -std::numeric_limits<double>::infinity();
            double minY = std::numeric_limits<double>::infinity();
            double maxY = -std::numeric_limits<double>::infinity();
            for (const std::uint32_t index : mesh.m_indices) {
                const FlatVertex& vertex = mesh.m_vertices[index];
                const Vector p{ vertex.m_position[0], vertex.m_position[1], vertex.m_position[2] };
                const double x = Dot(p, view.m_right);
                const double y = Dot(p, view.m_up);
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
            ScreenFit fit;
            const double spanX = std::max(maxX - minX, 1e-9);
            const double spanY = std::max(maxY - minY, 1e-9);
            fit.m_scale = std::min(width * (1.0 - 2.0 * kMargin) / spanX, height * (1.0 - 2.0 * kMargin) / spanY);
            fit.m_centerX = (minX + maxX) * 0.5;
            fit.m_centerY = (minY + maxY) * 0.5;
            return fit;
        }

        /// @brief 1 つの形を、1 つの向きで 1 つの枠に描く（大きく描いて縮める）。
        void RenderTile(const FlatMesh& mesh, std::span<const PreviewMaterial> materials, const ViewBasis& view, const ScreenFit& fit, std::uint32_t tileWidth,
                        std::uint32_t tileHeight, Engine::ImageData& target, std::uint32_t originX, std::uint32_t originY) {
            const std::uint32_t width = tileWidth * kSupersample;
            const std::uint32_t height = tileHeight * kSupersample;
            ScreenFit scaled = fit;
            scaled.m_scale *= kSupersample;
            std::vector<double> depth(static_cast<std::size_t>(width) * height, std::numeric_limits<double>::infinity());
            std::vector<std::array<double, 3>> color(static_cast<std::size_t>(width) * height,
                                                     { kBackground[0] / 255.0, kBackground[1] / 255.0, kBackground[2] / 255.0 });
            RasterizeMesh(mesh, materials, view, scaled, width, height, false, depth, color);
            RasterizeMesh(mesh, materials, view, scaled, width, height, true, depth, color);
            for (std::uint32_t y = 0; y < tileHeight; ++y) {
                for (std::uint32_t x = 0; x < tileWidth; ++x) {
                    std::array<double, 3> sum{};
                    for (std::uint32_t sy = 0; sy < kSupersample; ++sy) {
                        for (std::uint32_t sx = 0; sx < kSupersample; ++sx) {
                            const std::array<double, 3>& value = color[static_cast<std::size_t>(y * kSupersample + sy) * width + (x * kSupersample + sx)];
                            for (std::size_t k = 0; k < 3; ++k) {
                                sum[k] += value[k];
                            }
                        }
                    }
                    std::uint8_t* pixel = target.m_pixels.data() + (static_cast<std::size_t>(originY + y) * target.m_width + (originX + x)) * 4;
                    for (std::size_t k = 0; k < 3; ++k) {
                        const double average = sum[k] / (kSupersample * kSupersample);
                        pixel[k] = static_cast<std::uint8_t>(std::lround(std::clamp(average, 0.0, 1.0) * 255.0));
                    }
                    pixel[3] = 255;
                }
            }
        }
    } // namespace

    std::optional<Engine::ImageData> TryRenderComparison(const FlatMesh& before, const FlatMesh& after, std::span<const GlbImage> images, const TextureShrinker& shrinker,
                                                         std::uint32_t tileWidth, std::uint32_t tileHeight) {
        // 材質の基本色のテクスチャを解く（同じ画像は 1 回）。2 つの形は同じ材質の表を使う
        std::map<int, Engine::ImageData> textures;
        const auto prepare = [&](const FlatMesh& mesh) -> std::optional<std::vector<PreviewMaterial>> {
            std::vector<PreviewMaterial> materials(mesh.m_materials.size());
            for (std::size_t i = 0; i < mesh.m_materials.size(); ++i) {
                const GlbMaterial& source = mesh.m_materials[i];
                PreviewMaterial& material = materials[i];
                for (std::size_t k = 0; k < 4; ++k) {
                    material.m_factor[k] = source.m_baseColorFactor[k];
                }
                material.m_isAlphaTested = source.m_alphaMode == GlbAlphaMode::Mask;
                material.m_isBlended = source.m_alphaMode == GlbAlphaMode::Blend;
                material.m_alphaCutoff = source.m_alphaCutoff;
                const int image = source.m_baseColorTexture.m_image;
                if (image < 0) {
                    continue;
                }
                auto it = textures.find(image);
                if (it == textures.end()) {
                    std::optional<Engine::ImageData> decoded = shrinker.TryDecode(images[static_cast<std::size_t>(image)], std::format("images[{}]", image));
                    if (!decoded.has_value()) {
                        return std::nullopt;
                    }
                    it = textures.emplace(image, std::move(*decoded)).first;
                }
                material.m_texture = &it->second;
            }
            return materials;
        };
        const std::optional<std::vector<PreviewMaterial>> beforeMaterials = prepare(before);
        const std::optional<std::vector<PreviewMaterial>> afterMaterials = prepare(after);
        if (!beforeMaterials.has_value() || !afterMaterials.has_value()) {
            return std::nullopt;
        }

        // 2 つの向き（正面と、斜め上）× 2 つの形（左が元、右が軽くした形）
        const std::array<ViewBasis, 2> views{ MakeView(0.0, 0.0), MakeView(35.0, 30.0) };
        Engine::ImageData image;
        image.m_width = tileWidth * 2;
        image.m_height = tileHeight * static_cast<std::uint32_t>(views.size());
        image.m_pixels.assign(static_cast<std::size_t>(image.m_width) * image.m_height * 4, 255);
        for (std::size_t row = 0; row < views.size(); ++row) {
            const ScreenFit fit = MakeFit(before, views[row], tileWidth, tileHeight);
            const auto originY = static_cast<std::uint32_t>(row) * tileHeight;
            RenderTile(before, *beforeMaterials, views[row], fit, tileWidth, tileHeight, image, 0, originY);
            RenderTile(after, *afterMaterials, views[row], fit, tileWidth, tileHeight, image, tileWidth, originY);
        }
        // 枠の境の線（縦 1 本、横は段の数 - 1 本）
        for (std::uint32_t y = 0; y < image.m_height; ++y) {
            std::uint8_t* pixel = image.m_pixels.data() + (static_cast<std::size_t>(y) * image.m_width + tileWidth) * 4;
            std::copy(kSeparator.begin(), kSeparator.end(), pixel);
        }
        for (std::size_t row = 1; row < views.size(); ++row) {
            for (std::uint32_t x = 0; x < image.m_width; ++x) {
                std::uint8_t* pixel = image.m_pixels.data() + (static_cast<std::size_t>(row * tileHeight) * image.m_width + x) * 4;
                std::copy(kSeparator.begin(), kSeparator.end(), pixel);
            }
        }
        return image;
    }
} // namespace MeshReduce
