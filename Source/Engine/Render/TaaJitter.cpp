#include "Engine/Render/TaaJitter.h"

namespace Engine {
    float ComputeHalton(std::uint32_t index, std::uint32_t base) {
        if (base < 2) {
            return 0.0f;
        }
        // 番号を base 進で書き、桁を小数点の右へ反転させる（1 → 1/base、2 → 2/base、…）
        float fraction = 1.0f;
        float result = 0.0f;
        while (index > 0) {
            fraction /= static_cast<float>(base);
            result += fraction * static_cast<float>(index % base);
            index /= base;
        }
        return result;
    }

    Vector2 GetTaaJitterPixels(std::uint32_t sequenceIndex, std::uint32_t length) {
        const std::uint32_t count = length == 0 ? 1u : length;
        // 0 番の値（Halton の 0 番は 0）は使わず、1 番から始める
        const std::uint32_t index = sequenceIndex % count + 1u;
        return Vector2(ComputeHalton(index, 2) - 0.5f, ComputeHalton(index, 3) - 0.5f);
    }

    Matrix MakeJitteredProjection(const Matrix& projection, const Vector2& jitterPixels, int width, int height) {
        if (width <= 0 || height <= 0) {
            return projection;
        }
        // クリップの x に dx × w、y に dy × w を足す（w は 4 列目）。NDC は w で割るので dx と dy だけ動く。NDC の y は上が + なので、下が + の画素のずれは符号を反す
        const float dx = 2.0f * jitterPixels.x / static_cast<float>(width);
        const float dy = -2.0f * jitterPixels.y / static_cast<float>(height);
        Matrix result = projection;
        for (int row = 0; row < 4; ++row) {
            const float w = projection.Get(row, 3);
            result.Set(row, 0, projection.Get(row, 0) + dx * w);
            result.Set(row, 1, projection.Get(row, 1) + dy * w);
        }
        return result;
    }

    Vector2 ToTaaJitterUv(const Vector2& jitterPixels, int width, int height) {
        if (width <= 0 || height <= 0) {
            return Vector2(0.0f, 0.0f);
        }
        return Vector2(jitterPixels.x / static_cast<float>(width), jitterPixels.y / static_cast<float>(height));
    }
} // namespace Engine
