#include "TextureDilate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <utility>

#include "Engine/Graphics/Resources/ImageData.h"
#include "Engine/Utility/Logger.h"
#include "TextureShrinker.h"

namespace MeshReduce {
    namespace {
        /// @brief 材質のテクスチャの欄の数（基本色、金属と粗さ、法線、遮蔽、発光）。
        constexpr std::size_t kSlotCount = 5;

        /// @brief 色の絵の欄か（基本色と発光）。
        constexpr std::array<bool, kSlotCount> kSlotIsColor{ true, false, false, false, true };

        [[nodiscard]] std::array<const GlbTextureRef*, kSlotCount> GetSlots(const GlbMaterial& material) {
            return { &material.m_baseColorTexture, &material.m_metallicRoughnessTexture, &material.m_normalTexture, &material.m_occlusionTexture,
                     &material.m_emissiveTexture };
        }

        /// @brief 1 つの画像の使い道と、その画像を使うサブメッシュ。
        struct ImageUse final {
            bool m_isColor = false;
            bool m_isAlphaNeeded = false;
            std::vector<std::size_t> m_subMeshes;
        };

        /// @brief 島の印を付けてよい座標の大きさの上限（画素。これを超える UV の三角形は、絵の全部を島とする。long long への写しであふれないように）。
        constexpr double kMaxRasterCoordinate = 1.0e12;

        /// @brief glTF のサンプラーの読み方の値（wrapS・wrapT）。
        constexpr int kGlClampToEdge = 33071;
        constexpr int kGlMirroredRepeat = 33648;

        /// @brief 絵の外の UV の読み方（glTF のサンプラーの wrapS・wrapT。書いていなければ繰り返し）。
        enum class Addressing : std::uint8_t {
            Repeat,         ///< 繰り返し（REPEAT。glTF の既定）
            ClampToEdge,    ///< 端の画素で止める（CLAMP_TO_EDGE）
            MirroredRepeat, ///< 折り返しの繰り返し（MIRRORED_REPEAT）
        };

        /// @brief glTF の wrapS・wrapT の値を、読み方にする（知らない値は繰り返し）。
        [[nodiscard]] Addressing ToAddressing(int mode) {
            switch (mode) {
            case kGlClampToEdge:
                return Addressing::ClampToEdge;
            case kGlMirroredRepeat:
                return Addressing::MirroredRepeat;
            default:
                return Addressing::Repeat;
            }
        }

        /// @brief 画素の番号を、読み方に合わせて絵の中の番号にする（絵の外の番号も、その UV が読む画素へ写す）。
        [[nodiscard]] std::size_t AddressPixel(long long value, std::uint32_t size, Addressing addressing) {
            const auto count = static_cast<long long>(size);
            switch (addressing) {
            case Addressing::ClampToEdge:
                return static_cast<std::size_t>(std::clamp(value, 0LL, count - 1));
            case Addressing::MirroredRepeat: {
                const long long period = count * 2;
                long long remainder = value % period;
                remainder = remainder < 0 ? remainder + period : remainder;
                return static_cast<std::size_t>(remainder < count ? remainder : period - 1 - remainder);
            }
            case Addressing::Repeat:
            default: {
                const long long remainder = value % count;
                return static_cast<std::size_t>(remainder < 0 ? remainder + count : remainder);
            }
            }
        }

        /// @brief 三角形を、テクスチャの画素の上に塗る（画素の四角に少しでもかかれば島。辺を半画素ずつ外へずらして画素の中心で見る）。
        /// @param addressU 横の読み方（材質のサンプラーの wrapS）
        /// @param addressV 縦の読み方（wrapT）
        /// @note  絵の外の画素は、サンプラーの読み方で、その UV が読む画素へ写して塗る（繰り返しなら折り返し、端で止めるなら端の画素。枚ごとに UV の枠を
        ///        ずらした並べ方、0 をわずかに下回る UV、整数をまたいで繰り返しで読む三角形も、読む画素を島にする）。繰り返しの向きで、絵の幅か高さの
        ///        2 倍より広がる三角形（何枠にも並べて繰り返すテクスチャ）と、有限でない UV は、回す画素を抑えるため、絵の全部を島とする。端で止める向きは、
        ///        絵の 1 画素外までを回す（その外は端の画素と同じ）。
        void RasterizeIsland(const std::array<float, 2>& uv0, const std::array<float, 2>& uv1, const std::array<float, 2>& uv2, std::uint32_t width, std::uint32_t height,
                             Addressing addressU, Addressing addressV, std::vector<std::uint8_t>& mask) {
            const std::array<std::array<double, 2>, 3> points{ { { static_cast<double>(uv0[0]) * width, static_cast<double>(uv0[1]) * height },
                                                                 { static_cast<double>(uv1[0]) * width, static_cast<double>(uv1[1]) * height },
                                                                 { static_cast<double>(uv2[0]) * width, static_cast<double>(uv2[1]) * height } } };
            const double minPointX = std::min({ points[0][0], points[1][0], points[2][0] });
            const double maxPointX = std::max({ points[0][0], points[1][0], points[2][0] });
            const double minPointY = std::min({ points[0][1], points[1][1], points[2][1] });
            const double maxPointY = std::max({ points[0][1], points[1][1], points[2][1] });
            const bool isBounded = std::abs(minPointX) < kMaxRasterCoordinate && std::abs(maxPointX) < kMaxRasterCoordinate &&
                                   std::abs(minPointY) < kMaxRasterCoordinate && std::abs(maxPointY) < kMaxRasterCoordinate; // NaN も偽
            const bool isWideU = addressU != Addressing::ClampToEdge && maxPointX - minPointX > 2.0 * static_cast<double>(width);
            const bool isWideV = addressV != Addressing::ClampToEdge && maxPointY - minPointY > 2.0 * static_cast<double>(height);
            if (!isBounded || isWideU || isWideV) {
                std::fill(mask.begin(), mask.end(), static_cast<std::uint8_t>(1));
                return;
            }
            const auto markPixel = [&](long long px, long long py) {
                mask[AddressPixel(py, height, addressV) * width + AddressPixel(px, width, addressU)] = 1;
            };
            for (const std::array<double, 2>& point : points) {
                markPixel(static_cast<long long>(std::floor(point[0])), static_cast<long long>(std::floor(point[1]))); // 面積の無い三角形でも、頂点の画素は島
            }
            const double area = (points[1][0] - points[0][0]) * (points[2][1] - points[0][1]) - (points[1][1] - points[0][1]) * (points[2][0] - points[0][0]);
            if (std::abs(area) < 1e-12) {
                return;
            }
            const double sign = area > 0.0 ? 1.0 : -1.0;
            // 回す画素の範囲（端で止める向きは、絵の 1 画素外までに切る。その外の画素は、端の画素と同じ所を読む）
            auto minX = static_cast<long long>(std::floor(minPointX)) - 1;
            auto maxX = static_cast<long long>(std::ceil(maxPointX)) + 1;
            auto minY = static_cast<long long>(std::floor(minPointY)) - 1;
            auto maxY = static_cast<long long>(std::ceil(maxPointY)) + 1;
            if (addressU == Addressing::ClampToEdge) {
                minX = std::max(minX, -1LL);
                maxX = std::min(maxX, static_cast<long long>(width));
            }
            if (addressV == Addressing::ClampToEdge) {
                minY = std::max(minY, -1LL);
                maxY = std::min(maxY, static_cast<long long>(height));
            }
            for (long long y = minY; y <= maxY; ++y) {
                for (long long x = minX; x <= maxX; ++x) {
                    const double cx = static_cast<double>(x) + 0.5;
                    const double cy = static_cast<double>(y) + 0.5;
                    bool isInside = true;
                    for (std::size_t e = 0; e < 3 && isInside; ++e) {
                        const std::array<double, 2>& p0 = points[e];
                        const std::array<double, 2>& p1 = points[(e + 1) % 3];
                        const double ex = p1[0] - p0[0];
                        const double ey = p1[1] - p0[1];
                        const double value = sign * (ex * (cy - p0[1]) - ey * (cx - p0[0]));
                        isInside = value >= -0.5 * (std::abs(ex) + std::abs(ey)); // 半画素の四角の分だけ外へ
                    }
                    if (isInside) {
                        markPixel(x, y);
                    }
                }
            }
        }

        /// @brief アルファを使う材質の絵に、透明の画素（アルファが 255 でない画素）があるか。
        [[nodiscard]] bool HasTransparency(const Engine::ImageData& image) {
            for (std::size_t i = 3; i < image.m_pixels.size(); i += 4) {
                if (image.m_pixels[i] != 255) {
                    return true;
                }
            }
            return false;
        }

        /// @brief 島の外の画素を、隣り合う 8 画素のうち島の画素の平均で、1 回に 1 画素ずつ外へ広げる（アルファも広げる。色はアルファで重み付けする）。
        /// @return 値を替えた画素の数
        [[nodiscard]] std::size_t Dilate(Engine::ImageData& image, std::vector<std::uint8_t>& mask, std::uint32_t passes) {
            const auto width = static_cast<long long>(image.m_width);
            const auto height = static_cast<long long>(image.m_height);
            std::vector<std::pair<std::size_t, std::array<std::uint8_t, 4>>> updates;
            std::size_t filled = 0;
            for (std::uint32_t pass = 0; pass < passes; ++pass) {
                updates.clear();
                for (long long y = 0; y < height; ++y) {
                    for (long long x = 0; x < width; ++x) {
                        const std::size_t index = static_cast<std::size_t>(y * width + x);
                        if (mask[index] != 0) {
                            continue;
                        }
                        std::array<std::uint32_t, 3> sum{};         // 色の和
                        std::array<std::uint32_t, 3> weightedSum{}; // 色 × アルファの和
                        std::uint32_t alphaSum = 0;
                        std::uint32_t count = 0;
                        for (long long dy = -1; dy <= 1; ++dy) {
                            for (long long dx = -1; dx <= 1; ++dx) {
                                const long long nx = x + dx;
                                const long long ny = y + dy;
                                if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= width || ny >= height) {
                                    continue;
                                }
                                const std::size_t neighbor = static_cast<std::size_t>(ny * width + nx);
                                if (mask[neighbor] == 0) {
                                    continue;
                                }
                                const std::uint8_t* pixel = image.m_pixels.data() + neighbor * 4;
                                for (std::size_t c = 0; c < 3; ++c) {
                                    sum[c] += pixel[c];
                                    weightedSum[c] += static_cast<std::uint32_t>(pixel[c]) * pixel[3];
                                }
                                alphaSum += pixel[3];
                                ++count;
                            }
                        }
                        if (count > 0) {
                            // 色は、アルファで重み付けした平均（透明の画素の色を混ぜない）。島の隣が全部透明なら、そのままの平均
                            std::array<std::uint8_t, 4> value{};
                            for (std::size_t c = 0; c < 3; ++c) {
                                value[c] = alphaSum > 0 ? static_cast<std::uint8_t>((weightedSum[c] + alphaSum / 2) / alphaSum)
                                                        : static_cast<std::uint8_t>((sum[c] + count / 2) / count);
                            }
                            value[3] = static_cast<std::uint8_t>((alphaSum + count / 2) / count);
                            updates.emplace_back(index, value);
                        }
                    }
                }
                if (updates.empty()) {
                    break;
                }
                // 1 回の広げの中で塗った画素は、次の回まで元として使わない（形をそろえて広げる）
                for (const auto& [index, value] : updates) {
                    std::memcpy(image.m_pixels.data() + index * 4, value.data(), value.size());
                    mask[index] = 1;
                }
                filled += updates.size();
            }
            return filled;
        }
        /// @brief 材質の、画像 imageIndex を読む欄のサンプラーの読み方（横と縦。サンプラーを書いていなければ、glTF の既定の繰り返し）。
        [[nodiscard]] std::pair<Addressing, Addressing> GetAddressing(const GlbMaterial& material, int imageIndex, std::span<const GlbSampler> samplers) {
            for (const GlbTextureRef* ref : GetSlots(material)) {
                if (ref->m_image != imageIndex) {
                    continue;
                }
                if (ref->m_sampler >= 0 && static_cast<std::size_t>(ref->m_sampler) < samplers.size()) {
                    const GlbSampler& sampler = samplers[static_cast<std::size_t>(ref->m_sampler)];
                    return { ToAddressing(sampler.m_wrapS), ToAddressing(sampler.m_wrapT) };
                }
                break;
            }
            return { Addressing::Repeat, Addressing::Repeat };
        }
    } // namespace

    bool TryDilateTextures(const FlatMesh& mesh, std::vector<GlbImage>& images, std::span<const GlbSampler> samplers, const std::vector<bool>& isAtlasImage,
                           const ReduceSettings& settings, const TextureShrinker& shrinker, std::vector<DilateReport>& outReports) {
        if (settings.m_dilatePixels == 0) {
            return true;
        }
        // 材質が使う画像ごとに、使い道と、その画像を使うサブメッシュを集める
        std::map<int, ImageUse> uses;
        for (std::size_t s = 0; s < mesh.m_subMeshes.size(); ++s) {
            const GlbMaterial& material = mesh.m_materials[mesh.m_subMeshes[s].m_material];
            const std::array<const GlbTextureRef*, kSlotCount> slots = GetSlots(material);
            for (std::size_t k = 0; k < kSlotCount; ++k) {
                if (slots[k]->IsEmpty()) {
                    continue;
                }
                ImageUse& use = uses[slots[k]->m_image];
                use.m_isColor = use.m_isColor || kSlotIsColor[k];
                use.m_isAlphaNeeded = use.m_isAlphaNeeded || (k == 0 && material.m_alphaMode != GlbAlphaMode::Opaque);
                if (std::find(use.m_subMeshes.begin(), use.m_subMeshes.end(), s) == use.m_subMeshes.end()) {
                    use.m_subMeshes.push_back(s);
                }
            }
        }

        for (const auto& [imageIndex, use] : uses) {
            GlbImage& image = images[static_cast<std::size_t>(imageIndex)];
            const std::string name = std::format("images[{}]", imageIndex);
            std::optional<Engine::ImageData> decoded = shrinker.TryDecode(image, name);
            if (!decoded.has_value()) {
                return false;
            }
            DilateReport report;
            report.m_imageIndex = imageIndex;
            report.m_sourceWidth = decoded->m_width;
            report.m_sourceHeight = decoded->m_height;
            // まとめの絵でない画像は、先に書き出す大きさへ縮める（広げる画素を、書き出す絵の画素で数える。縮め方は画像の段と同じ）
            const bool isAtlas = static_cast<std::size_t>(imageIndex) < isAtlasImage.size() && isAtlasImage[static_cast<std::size_t>(imageIndex)];
            if (!isAtlas) {
                const auto [width, height] = TextureShrinker::FitSize(decoded->m_width, decoded->m_height, settings.m_maxTextureSize);
                if (width != decoded->m_width || height != decoded->m_height) {
                    const bool isPremultiplied = use.m_isAlphaNeeded && HasTransparency(*decoded);
                    decoded = TextureShrinker::Resize(*decoded, width, height, use.m_isColor, isPremultiplied);
                }
            }
            report.m_width = decoded->m_width;
            report.m_height = decoded->m_height;
            std::vector<std::uint8_t> mask(static_cast<std::size_t>(decoded->m_width) * decoded->m_height, 0);
            for (const std::size_t s : use.m_subMeshes) {
                const FlatSubMesh& subMesh = mesh.m_subMeshes[s];
                const auto [addressU, addressV] = GetAddressing(mesh.m_materials[subMesh.m_material], imageIndex, samplers);
                for (std::uint32_t t = 0; t + 2 < subMesh.m_indexCount; t += 3) {
                    RasterizeIsland(mesh.m_vertices[mesh.m_indices[subMesh.m_indexStart + t]].m_texCoord, mesh.m_vertices[mesh.m_indices[subMesh.m_indexStart + t + 1]].m_texCoord,
                                    mesh.m_vertices[mesh.m_indices[subMesh.m_indexStart + t + 2]].m_texCoord, decoded->m_width, decoded->m_height, addressU, addressV, mask);
                }
            }
            report.m_islandPixels = static_cast<std::size_t>(std::count(mask.begin(), mask.end(), static_cast<std::uint8_t>(1)));
            report.m_filledPixels = Dilate(*decoded, mask, settings.m_dilatePixels);

            // 書き直す（色の絵は JPEG、アルファを使う材質で透明の画素が残れば PNG。データの絵は今の形式。画像の段と同じ決め方）
            const bool hasTransparency = use.m_isAlphaNeeded && HasTransparency(*decoded);
            const bool isPng = use.m_isColor ? hasTransparency : image.m_mimeType != "image/jpeg";
            std::optional<std::vector<std::uint8_t>> bytes = shrinker.TryEncode(*decoded, isPng, hasTransparency, settings.m_jpegQuality, name);
            if (!bytes.has_value()) {
                return false;
            }
            image.m_bytes = std::move(*bytes);
            image.m_mimeType = isPng ? "image/png" : "image/jpeg";
            image.m_width = decoded->m_width;
            image.m_height = decoded->m_height;
            outReports.push_back(report);
        }
        return true;
    }
} // namespace MeshReduce
