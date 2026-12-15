#pragma once

#include <cstdint>

#include "Engine/Utility/Math/Matrix.h"
#include "Engine/Utility/Math/Vector2.h"

namespace Engine {
    /// @brief Halton の列の 1 つの値（0 以上 1 未満。index は 1 から。base は 2 以上）。
    /// @note  TAA のジッターは base 2 と 3 を x と y に使う（GetTaaJitterPixels）。
    [[nodiscard]] float ComputeHalton(std::uint32_t index, std::uint32_t base);

    /// @brief TAA のジッター（画素の単位。x は右、y は下が +。−0.5 以上 0.5 未満）。
    /// @param sequenceIndex 視点ごとに TAA を描いたフレームで進める番号（0 から。length で回す）
    /// @param length        並びの長さ（kShortTaaJitterLength か kLongTaaJitterLength。0 は 1 として扱う）
    /// @return Halton(2, 3) の (sequenceIndex mod length) + 1 番の値から 0.5 を引いた値
    [[nodiscard]] Vector2 GetTaaJitterPixels(std::uint32_t sequenceIndex, std::uint32_t length);

    /// @brief 射影の行列に、画素の単位のジッターを足す（行ベクトル × 行列の形。透視も平行も、クリップの x と y に jitter × 2 / 大きさ × w を足す）。
    /// @param projection   ジッターの無い射影
    /// @param jitterPixels GetTaaJitterPixels の値（y は下が +）
    /// @param width        出力の幅（画素。0 以下なら projection をそのまま返す）
    /// @param height       出力の高さ（画素。0 以下なら projection をそのまま返す）
    /// @return 写した点の NDC が (2 × jitter.x / width, −2 × jitter.y / height) だけ動く行列
    [[nodiscard]] Matrix MakeJitteredProjection(const Matrix& projection, const Vector2& jitterPixels, int width, int height);

    /// @brief 画素の単位のジッターを、画面の UV の単位（x は右、y は下が +）にする（FrameCB の g_jitterUv。0 以下の大きさは 0）。
    [[nodiscard]] Vector2 ToTaaJitterUv(const Vector2& jitterPixels, int width, int height);
} // namespace Engine
