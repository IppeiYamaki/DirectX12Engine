#include "Game/Photo/PhotoSurfaceTextures.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

#include "Engine/Graphics/Texture.h"

namespace {
    /// @brief 絵の 1 辺の画素数。
    constexpr std::uint32_t kTextureSize = 2048;
    /// @brief 遮蔽を作るときの、まわりの平均の半径（画素）。
    constexpr std::int32_t kOcclusionRadius = 6;

    /// @brief 1 画素の材料。
    struct SurfaceSample final {
        float m_height = 0.0f;
        std::array<float, 3> m_color{}; ///< sRGB の 0〜1
        float m_roughness = 1.0f;
    };

    [[nodiscard]] float Saturate(float value) { return std::clamp(value, 0.0f, 1.0f); }

    [[nodiscard]] float Smoothstep(float edge0, float edge1, float x) {
        const float t = Saturate((x - edge0) / (edge1 - edge0));
        return t * t * (3.0f - 2.0f * t);
    }

    [[nodiscard]] float Mix(float a, float b, float t) { return a + (b - a) * t; }

    [[nodiscard]] std::array<float, 3> MixColor(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
        return { Mix(a[0], b[0], t), Mix(a[1], b[1], t), Mix(a[2], b[2], t) };
    }

    /// @brief 格子点の値（0〜1）。
    [[nodiscard]] float Hash(std::int32_t x, std::int32_t y, std::uint32_t seed) {
        std::uint32_t h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u ^ seed * 83492791u;
        h ^= h >> 13;
        h *= 1274126177u;
        h ^= h >> 16;
        return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
    }

    [[nodiscard]] std::int32_t Wrap(std::int32_t value, std::int32_t period) {
        const std::int32_t rest = value % period;
        return rest < 0 ? rest + period : rest;
    }

    /// @brief 周期 (periodX, periodY) で繰り返す値のノイズ（u と v は 0〜1 で 1 周）。
    [[nodiscard]] float ValueNoise(float u, float v, std::int32_t periodX, std::int32_t periodY, std::uint32_t seed) {
        const float x = u * static_cast<float>(periodX);
        const float y = v * static_cast<float>(periodY);
        const auto ix = static_cast<std::int32_t>(std::floor(x));
        const auto iy = static_cast<std::int32_t>(std::floor(y));
        const float fx = x - static_cast<float>(ix);
        const float fy = y - static_cast<float>(iy);
        const float sx = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
        const float sy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
        const std::int32_t x0 = Wrap(ix, periodX);
        const std::int32_t x1 = Wrap(ix + 1, periodX);
        const std::int32_t y0 = Wrap(iy, periodY);
        const std::int32_t y1 = Wrap(iy + 1, periodY);
        return Mix(Mix(Hash(x0, y0, seed), Hash(x1, y0, seed), sx), Mix(Hash(x0, y1, seed), Hash(x1, y1, seed), sx), sy);
    }

    /// @brief 周期のあるノイズを重ねる（0〜1）。
    [[nodiscard]] float Fbm(float u, float v, std::int32_t periodX, std::int32_t periodY, int octaves, std::uint32_t seed) {
        float sum = 0.0f;
        float amplitude = 0.5f;
        float total = 0.0f;
        for (int octave = 0; octave < octaves; ++octave) {
            sum += ValueNoise(u, v, periodX << octave, periodY << octave, seed + static_cast<std::uint32_t>(octave)) * amplitude;
            total += amplitude;
            amplitude *= 0.5f;
        }
        return sum / total;
    }

    /// @brief 周期のあるセルノイズの答え。
    struct CellResult final {
        float m_first = 8.0f;  ///< いちばん近い点までの距離（セルの単位）
        float m_second = 8.0f; ///< 2 番目に近い点までの距離
        float m_random = 0.0f; ///< いちばん近い点のセルの値（0〜1）
        float m_random2 = 0.0f; ///< 同じセルの、別の値（0〜1）
    };

    [[nodiscard]] CellResult CellNoise(float u, float v, std::int32_t periodX, std::int32_t periodY, std::uint32_t seed) {
        const float x = u * static_cast<float>(periodX);
        const float y = v * static_cast<float>(periodY);
        const auto ix = static_cast<std::int32_t>(std::floor(x));
        const auto iy = static_cast<std::int32_t>(std::floor(y));
        CellResult result;
        for (std::int32_t dy = -1; dy <= 1; ++dy) {
            for (std::int32_t dx = -1; dx <= 1; ++dx) {
                const std::int32_t cellX = Wrap(ix + dx, periodX);
                const std::int32_t cellY = Wrap(iy + dy, periodY);
                const float px = static_cast<float>(ix + dx) + Hash(cellX, cellY, seed) - x;
                const float py = static_cast<float>(iy + dy) + Hash(cellX, cellY, seed + 1u) - y;
                const float distance = std::sqrt(px * px + py * py);
                if (distance < result.m_first) {
                    result.m_second = result.m_first;
                    result.m_first = distance;
                    result.m_random = Hash(cellX, cellY, seed + 2u);
                    result.m_random2 = Hash(cellX, cellY, seed + 3u);
                }
                else if (distance < result.m_second) {
                    result.m_second = distance;
                }
            }
        }
        return result;
    }

    /// @brief 行を、スレッドに分けて処理する。
    void ForEachRow(std::uint32_t rowCount, const std::function<void(std::uint32_t)>& body) {
        const std::uint32_t threadCount = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
        std::vector<std::thread> threads;
        threads.reserve(threadCount);
        for (std::uint32_t index = 0; index < threadCount; ++index) {
            threads.emplace_back([=, &body] {
                const std::uint32_t first = rowCount * index / threadCount;
                const std::uint32_t last = rowCount * (index + 1) / threadCount;
                for (std::uint32_t row = first; row < last; ++row) {
                    body(row);
                }
            });
        }
        for (std::thread& thread : threads) {
            thread.join();
        }
    }

    /// @brief 土の 1 画素。
    [[nodiscard]] SurfaceSample SampleDirt(float u, float v) {
        const float broad = Fbm(u, v, 3, 3, 5, 11);
        const float grit = Fbm(u, v, 96, 96, 3, 17);
        const CellResult clods = CellNoise(u, v, 13, 13, 41);
        const CellResult crumbs = CellNoise(u, v, 52, 52, 47);
        const CellResult pebbles = CellNoise(u, v, 34, 34, 31);
        const float clod = (1.0f - Smoothstep(0.05f, 0.75f, clods.m_first)) * (0.55f + 0.45f * clods.m_random);
        const float crumb = (1.0f - Smoothstep(0.05f, 0.7f, crumbs.m_first)) * crumbs.m_random;
        // ひび: ノイズの真ん中の細い線を、乾いた所にだけ出す
        const float crackLine = 1.0f - Smoothstep(0.0f, 0.016f, std::abs(Fbm(u, v, 7, 7, 4, 23) - 0.5f));
        const float crack = crackLine * Smoothstep(0.48f, 0.62f, Fbm(u, v, 4, 4, 3, 29));
        // 小石: セルの一部にだけ、丸い山を置く
        float dome = 0.0f;
        if (pebbles.m_random > 0.87f) {
            const float radius = 0.1f + 0.2f * pebbles.m_random2;
            const float ratio = pebbles.m_first / radius;
            dome = ratio < 1.0f ? std::sqrt(1.0f - ratio * ratio) : 0.0f;
        }

        SurfaceSample sample;
        sample.m_height = 0.32f * broad + 0.2f * clod + 0.08f * crumb + 0.06f * grit - 0.16f * crack + 0.22f * dome;
        const float tone = Saturate(0.15f + 1.1f * (0.62f * broad + 0.38f * grit) - 0.25f + 0.25f * clod);
        std::array<float, 3> color = MixColor({ 0.18f, 0.13f, 0.095f }, { 0.38f, 0.29f, 0.21f }, tone);
        color = MixColor(color, { 0.13f, 0.095f, 0.075f }, Saturate(crack * 0.85f));
        const float gray = 0.25f + 0.2f * pebbles.m_random2;
        const std::array<float, 3> stone = { gray * 1.04f, gray, gray * 0.93f };
        sample.m_color = MixColor(color, stone, 0.7f * Smoothstep(0.0f, 0.25f, dome));
        sample.m_roughness = Mix(0.94f, 0.7f, Smoothstep(0.0f, 0.3f, dome));
        return sample;
    }

    /// @brief 割れ目 1 本ごとの、幹の長さに沿って変わる値（0〜1。v の 1 周で繰り返す）。
    [[nodiscard]] float LaneNoise(std::int32_t lane, float v, std::int32_t periodV, std::uint32_t seed) {
        const float y = v * static_cast<float>(periodV);
        const auto iy = static_cast<std::int32_t>(std::floor(y));
        const float f = y - static_cast<float>(iy);
        const float t = f * f * (3.0f - 2.0f * f);
        return Mix(Hash(lane, Wrap(iy, periodV), seed), Hash(lane, Wrap(iy + 1, periodV), seed), t);
    }

    /// @brief 縦の割れ目の深さ（0〜1）。割れ目は 1 本ずつ別の線で、横へ少しずれ、長さの途中で浅くなって消える（線どうしをつながないので、網目にならない）。
    /// @param around 周りの位置（1 増えると、割れ目の列が 1 つ進む）
    [[nodiscard]] float BarkFissures(float around, float v, std::int32_t period, std::int32_t periodV, std::uint32_t seed) {
        const auto cell = static_cast<std::int32_t>(std::floor(around));
        float fissure = 0.0f;
        for (std::int32_t offset = -1; offset <= 1; ++offset) {
            const std::int32_t lane = Wrap(cell + offset, period);
            const float laneSeed = Hash(lane, 3, seed);
            const float drift = LaneNoise(lane, v, periodV, seed + 1u);
            const float segment = LaneNoise(lane, v, periodV, seed + 2u);
            const float center = static_cast<float>(cell + offset) + 0.17f + 0.66f * laneSeed + 0.28f * (drift - 0.5f);
            const float depth = Smoothstep(0.24f, 0.67f, segment);
            const float width = Mix(0.035f, 0.19f, laneSeed * depth);
            const float coverage = 1.0f - Smoothstep(std::max(0.0f, width - 0.03f), width + 0.03f, std::abs(around - center));
            fissure = std::max(fissure, depth * coverage);
        }
        return fissure;
    }

    /// @brief 樹皮の 1 画素（u は幹の周り、v は幹の長さ）。
    [[nodiscard]] SurfaceSample SampleBark(float u, float v) {
        const float bend = ValueNoise(u, v, 7, 2, 141);
        const float grain = ValueNoise(u, v, 13, 4, 145);
        // 列の数は整数なので、周りの継ぎ目で割れ目がつながる
        const float broad = u * 29.0f + 0.83f * (bend - 0.5f);
        const float fine = u * 73.0f + 1.3f * (bend - 0.5f) + 0.48f * grain;
        const float coarseCut = BarkFissures(broad, v, 29, 6, 161);
        const float fineCut = BarkFissures(fine, v, 73, 8, 171);
        const float striations = ValueNoise(u + grain / 107.0f, v, 107, 5, 181) - 0.5f;
        const float weathering = ValueNoise(u, v, 11, 2, 191);
        // 皮目（桜の樹皮の、横に長い短い線。目立たせない）
        const CellResult lenticels = CellNoise(u, v, 22, 90, 111);
        const float lenticel = lenticels.m_random > 0.6f ? 1.0f - Smoothstep(0.08f, 0.24f, lenticels.m_first) : 0.0f;

        SurfaceSample sample;
        sample.m_height = Saturate(0.62f - 0.36f * coarseCut - 0.11f * fineCut + 0.09f * striations + 0.03f * lenticel);
        const float lightness = 0.92f - 0.25f * coarseCut - 0.1f * fineCut + 0.11f * striations;
        const std::array<float, 3> tint = MixColor({ 0.87f, 0.8f, 0.74f }, { 1.24f, 1.28f, 1.35f }, weathering);
        const std::array<float, 3> wood = { 0.36f * tint[0] * lightness, 0.27f * tint[1] * lightness, 0.21f * tint[2] * lightness };
        sample.m_color = MixColor(wood, { 0.46f, 0.37f, 0.31f }, 0.25f * lenticel);
        sample.m_roughness = Saturate(0.89f + 0.07f * coarseCut - 0.03f * weathering);
        return sample;
    }

    [[nodiscard]] std::uint8_t ToByte(float value) { return static_cast<std::uint8_t>(Saturate(value) * 255.0f + 0.5f); }

    /// @brief 高さを、継ぎ目が出ないように箱で平均する（横と縦を 1 回ずつ）。
    [[nodiscard]] std::vector<float> BlurHeights(const std::vector<float>& heights, std::int32_t size, std::int32_t radius) {
        const float scale = 1.0f / static_cast<float>(radius * 2 + 1);
        std::vector<float> horizontal(heights.size());
        ForEachRow(static_cast<std::uint32_t>(size), [&](std::uint32_t row) {
            const std::size_t start = static_cast<std::size_t>(row) * size;
            float sum = 0.0f;
            for (std::int32_t k = -radius; k <= radius; ++k) {
                sum += heights[start + Wrap(k, size)];
            }
            for (std::int32_t x = 0; x < size; ++x) {
                horizontal[start + x] = sum * scale;
                sum += heights[start + Wrap(x + radius + 1, size)] - heights[start + Wrap(x - radius, size)];
            }
        });
        std::vector<float> result(heights.size());
        ForEachRow(static_cast<std::uint32_t>(size), [&](std::uint32_t column) {
            float sum = 0.0f;
            for (std::int32_t k = -radius; k <= radius; ++k) {
                sum += horizontal[static_cast<std::size_t>(Wrap(k, size)) * size + column];
            }
            for (std::int32_t y = 0; y < size; ++y) {
                result[static_cast<std::size_t>(y) * size + column] = sum * scale;
                sum += horizontal[static_cast<std::size_t>(Wrap(y + radius + 1, size)) * size + column] - horizontal[static_cast<std::size_t>(Wrap(y - radius, size)) * size + column];
            }
        });
        return result;
    }

    /// @brief 1 画素の式から、基本色・法線・詰めた絵を作る。
    [[nodiscard]] std::optional<PhotoSurfaceTextures> TryBuild(Engine::GraphicsDevice& device, SurfaceSample (*sampleFunction)(float, float), float normalStrength, float occlusionStrength,
        const wchar_t* colorName, const wchar_t* normalName, const wchar_t* surfaceName) {
        const auto size = static_cast<std::int32_t>(kTextureSize);
        const std::size_t pixelCount = static_cast<std::size_t>(size) * size;
        std::vector<float> heights(pixelCount);
        std::vector<std::uint8_t> colorPixels(pixelCount * 4);
        std::vector<std::uint8_t> normalPixels(pixelCount * 4);
        std::vector<std::uint8_t> surfacePixels(pixelCount * 4);
        ForEachRow(kTextureSize, [&](std::uint32_t row) {
            const float v = (static_cast<float>(row) + 0.5f) / static_cast<float>(size);
            for (std::int32_t x = 0; x < size; ++x) {
                const SurfaceSample sample = sampleFunction((static_cast<float>(x) + 0.5f) / static_cast<float>(size), v);
                const std::size_t index = static_cast<std::size_t>(row) * size + x;
                heights[index] = sample.m_height;
                colorPixels[index * 4] = ToByte(sample.m_color[0]);
                colorPixels[index * 4 + 1] = ToByte(sample.m_color[1]);
                colorPixels[index * 4 + 2] = ToByte(sample.m_color[2]);
                colorPixels[index * 4 + 3] = 255;
                surfacePixels[index * 4 + 1] = ToByte(sample.m_roughness);
                surfacePixels[index * 4 + 2] = ToByte(sample.m_height);
                surfacePixels[index * 4 + 3] = 255;
            }
        });
        const std::vector<float> blurred = BlurHeights(heights, size, kOcclusionRadius);
        ForEachRow(kTextureSize, [&](std::uint32_t row) {
            const auto y = static_cast<std::int32_t>(row);
            for (std::int32_t x = 0; x < size; ++x) {
                const std::size_t index = static_cast<std::size_t>(y) * size + x;
                const float left = heights[static_cast<std::size_t>(y) * size + Wrap(x - 1, size)];
                const float right = heights[static_cast<std::size_t>(y) * size + Wrap(x + 1, size)];
                const float up = heights[static_cast<std::size_t>(Wrap(y - 1, size)) * size + x];
                const float down = heights[static_cast<std::size_t>(Wrap(y + 1, size)) * size + x];
                // 画素の y は下向き、法線の G は上向き（glTF の決まり）
                const float nx = (left - right) * normalStrength;
                const float ny = (down - up) * normalStrength;
                const float length = std::sqrt(nx * nx + ny * ny + 1.0f);
                normalPixels[index * 4] = ToByte(nx / length * 0.5f + 0.5f);
                normalPixels[index * 4 + 1] = ToByte(ny / length * 0.5f + 0.5f);
                normalPixels[index * 4 + 2] = ToByte(1.0f / length * 0.5f + 0.5f);
                normalPixels[index * 4 + 3] = 255;
                surfacePixels[index * 4] = ToByte(1.0f - occlusionStrength * std::max(0.0f, blurred[index] - heights[index]));
            }
        });

        PhotoSurfaceTextures textures;
        textures.m_baseColor = std::make_shared<Engine::Texture>();
        textures.m_normal = std::make_shared<Engine::Texture>();
        textures.m_surface = std::make_shared<Engine::Texture>();
        if (!textures.m_baseColor->Create(device, kTextureSize, kTextureSize, colorPixels, true, colorName, Engine::TextureColorSpace::Color) ||
            !textures.m_normal->Create(device, kTextureSize, kTextureSize, normalPixels, true, normalName, Engine::TextureColorSpace::Data) ||
            !textures.m_surface->Create(device, kTextureSize, kTextureSize, surfacePixels, true, surfaceName, Engine::TextureColorSpace::Data)) {
            return std::nullopt;
        }
        return textures;
    }
} // namespace

std::optional<PhotoSurfaceTextures> TryCreatePhotoDirtTextures(Engine::GraphicsDevice& device) {
    return TryBuild(device, SampleDirt, 14.0f, 4.0f, L"PhotoDirtBaseColor", L"PhotoDirtNormal", L"PhotoDirtSurface");
}

std::optional<PhotoSurfaceTextures> TryCreatePhotoBarkTextures(Engine::GraphicsDevice& device) {
    return TryBuild(device, SampleBark, 10.0f, 3.0f, L"PhotoBarkBaseColor", L"PhotoBarkNormal", L"PhotoBarkSurface");
}

std::optional<PhotoFireTextures> TryCreatePhotoFireTextures(Engine::GraphicsDevice& device) {
    constexpr std::uint32_t kEmberSize = 512;
    PhotoFireTextures textures;
    // 熾き: 炭の塊の割れ目と、ところどころの赤い所が光る
    const std::size_t emberBytes = static_cast<std::size_t>(kEmberSize) * kEmberSize * 4;
    std::vector<std::uint8_t> basePixels(emberBytes);
    std::vector<std::uint8_t> glowPixels(emberBytes);
    ForEachRow(kEmberSize, [&](std::uint32_t row) {
        const float v = (static_cast<float>(row) + 0.5f) / static_cast<float>(kEmberSize);
        for (std::uint32_t column = 0; column < kEmberSize; ++column) {
            const float u = (static_cast<float>(column) + 0.5f) / static_cast<float>(kEmberSize);
            const CellResult cells = CellNoise(u, v, 15, 15, 811);
            const float crack = 1.0f - Smoothstep(0.0f, 0.13f, cells.m_second - cells.m_first);
            const float patch = Smoothstep(0.5f, 0.72f, Fbm(u, v, 5, 5, 4, 821));
            const float glow = Saturate(patch * (0.2f + 0.8f * cells.m_random * cells.m_random) * (1.0f - 0.75f * crack)); // 炭の塊ごとにまだらに光り、すき間は暗い
            const float coal = 0.05f + 0.09f * cells.m_random + 0.05f * Fbm(u, v, 40, 40, 2, 831);
            const std::size_t index = (static_cast<std::size_t>(row) * kEmberSize + column) * 4;
            basePixels[index] = ToByte(coal * 1.05f);
            basePixels[index + 1] = ToByte(coal);
            basePixels[index + 2] = ToByte(coal * 0.95f);
            basePixels[index + 3] = 255;
            glowPixels[index] = ToByte(glow);
            glowPixels[index + 1] = ToByte(glow);
            glowPixels[index + 2] = ToByte(glow);
            glowPixels[index + 3] = 255;
        }
    });
    textures.m_emberBaseColor = std::make_shared<Engine::Texture>();
    textures.m_emberEmissive = std::make_shared<Engine::Texture>();
    if (!textures.m_emberBaseColor->Create(device, kEmberSize, kEmberSize, basePixels, true, L"PhotoEmberBaseColor", Engine::TextureColorSpace::Color) ||
        !textures.m_emberEmissive->Create(device, kEmberSize, kEmberSize, glowPixels, true, L"PhotoEmberEmissive", Engine::TextureColorSpace::Color)) {
        return std::nullopt;
    }

    // 焦げた薪（火の F4 の H2）: u は周り、v は長さ（円柱の側面は上の端が v = 0）。上の端（火の中へ向ける端）ほど黒い炭で、炭の塊の割れ目が赤く光る。
    // 下の端（外の端）へ向かって、焦げが薄れて樹皮の茶に戻り、光は消える。炭の割れ目は、長さの向きに伸びた亀甲の形（周りより長さの向きに粗い）
    std::vector<std::uint8_t> charBase(emberBytes);
    std::vector<std::uint8_t> charGlow(emberBytes);
    ForEachRow(kEmberSize, [&](std::uint32_t row) {
        const float v = (static_cast<float>(row) + 0.5f) / static_cast<float>(kEmberSize);
        const float burn = 1.0f - Smoothstep(0.35f, 0.95f, v);          // 焦げの強さ（上の端で 1）
        const float heat = Saturate(1.0f - v / 0.55f);                   // 割れ目の光（上の端で 1、v = 0.55 で 0）
        for (std::uint32_t column = 0; column < kEmberSize; ++column) {
            const float u = (static_cast<float>(column) + 0.5f) / static_cast<float>(kEmberSize);
            const CellResult cells = CellNoise(u, v, 12, 6, 911);
            const float crack = 1.0f - Smoothstep(0.0f, 0.09f, cells.m_second - cells.m_first);
            const float grain = Fbm(u, v, 6, 24, 3, 921);
            const float coal = 0.035f + 0.05f * cells.m_random + 0.03f * grain - 0.025f * crack;
            const float barkR = 0.20f + 0.06f * grain;
            const float barkG = 0.13f + 0.04f * grain;
            const float barkB = 0.08f + 0.03f * grain;
            const std::size_t index = (static_cast<std::size_t>(row) * kEmberSize + column) * 4;
            charBase[index] = ToByte(coal * 1.05f * burn + barkR * (1.0f - burn));
            charBase[index + 1] = ToByte(coal * burn + barkG * (1.0f - burn));
            charBase[index + 2] = ToByte(coal * 0.95f * burn + barkB * (1.0f - burn));
            charBase[index + 3] = 255;
            // 割れ目が光り、塊の面も熱い端ではまだらに少し光る
            const float glow = Saturate(heat * heat * (crack * (0.55f + 0.45f * cells.m_random) + 0.18f * Smoothstep(0.55f, 0.8f, grain)));
            charGlow[index] = ToByte(glow);
            charGlow[index + 1] = ToByte(glow);
            charGlow[index + 2] = ToByte(glow);
            charGlow[index + 3] = 255;
        }
    });
    textures.m_charBaseColor = std::make_shared<Engine::Texture>();
    textures.m_charEmissive = std::make_shared<Engine::Texture>();
    if (!textures.m_charBaseColor->Create(device, kEmberSize, kEmberSize, charBase, true, L"PhotoCharBaseColor", Engine::TextureColorSpace::Color) ||
        !textures.m_charEmissive->Create(device, kEmberSize, kEmberSize, charGlow, true, L"PhotoCharEmissive", Engine::TextureColorSpace::Color)) {
        return std::nullopt;
    }
    return textures;
}
