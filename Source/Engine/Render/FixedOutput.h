#pragma once

#include <cmath>
#include <cstdint>

#include "Engine/Utility/Math/Vector2.h"

namespace Engine {
    /// @brief 固定の出力（Game02 の D-017）の大きさの上限（1 辺の画素。CameraComponent の欄の範囲）。
    inline constexpr std::uint32_t kMaxFixedOutputSize = 4096;

    /// @brief 窓の縦横の比が固定の出力の比とこの割合より小さく違うなら、帯を出さずに窓いっぱいに伸ばす（問 L1 の A。1366x768 と 16:9 の差は約 0.1%）。
    inline constexpr float kFixedOutputAspectTolerance = 0.01f;

    /// @brief 固定の出力の 1 辺の値として置けるか（0 は off。1〜kMaxFixedOutputSize）。
    [[nodiscard]] constexpr bool IsFixedOutputSizeUsable(std::uint32_t size) { return size <= kMaxFixedOutputSize; }

    /// @brief 固定の出力が効くか（幅と高さの両方が 1 以上のときだけ。どちらかが 0 なら off で、出力は窓の大きさ）。
    [[nodiscard]] constexpr bool IsFixedOutputActive(std::uint32_t width, std::uint32_t height) { return width > 0 && height > 0; }

    /// @brief 窓の中で固定の出力の絵を出す矩形（窓の画素。左上 (m_x, m_y)。ほかは黒い帯）。
    struct FixedOutputRect {
        int m_x = 0;      ///< 左
        int m_y = 0;      ///< 上
        int m_width = 0;  ///< 幅
        int m_height = 0; ///< 高さ
    };

    /// @brief 固定の出力（outputWidth × outputHeight）を窓（presentWidth × presentHeight）に出す矩形。
    /// @note  縦横の比を保ち、足りない向きだけ帯にする（中央に寄せる）。比の差が kFixedOutputAspectTolerance より小さければ窓いっぱい。
    ///        FixedOutputUpscalePS.hlsl が同じ式（float で計算し、floor(x + 0.5) で丸める）で矩形を出すので、式を変えたら両方を直す。
    ///        どれかが 0 以下なら、窓いっぱい（読む側は断る）。
    [[nodiscard]] inline FixedOutputRect MakeFixedOutputRect(int outputWidth, int outputHeight, int presentWidth, int presentHeight) {
        if (outputWidth <= 0 || outputHeight <= 0 || presentWidth <= 0 || presentHeight <= 0) {
            return FixedOutputRect{ 0, 0, presentWidth, presentHeight };
        }
        const float outputAspect = static_cast<float>(outputWidth) / static_cast<float>(outputHeight);
        const float presentAspect = static_cast<float>(presentWidth) / static_cast<float>(presentHeight);
        if (std::fabs(presentAspect / outputAspect - 1.0f) < kFixedOutputAspectTolerance) {
            return FixedOutputRect{ 0, 0, presentWidth, presentHeight };
        }
        const float scale = std::fmin(static_cast<float>(presentWidth) / static_cast<float>(outputWidth), static_cast<float>(presentHeight) / static_cast<float>(outputHeight));
        const int width = static_cast<int>(std::floor(static_cast<float>(outputWidth) * scale + 0.5f));
        const int height = static_cast<int>(std::floor(static_cast<float>(outputHeight) * scale + 0.5f));
        const int x = static_cast<int>(std::floor(static_cast<float>(presentWidth - width) * 0.5f));
        const int y = static_cast<int>(std::floor(static_cast<float>(presentHeight - height) * 0.5f));
        return FixedOutputRect{ x, y, width, height };
    }

    /// @brief 引き伸ばしの整数倍 k（出力 × k が矩形の幅と高さの両方以上になる、一番小さい 1 以上の整数）。
    /// @note  窓へは、出力を k 倍に最も近い画素で引き伸ばしてから、矩形へ線形で縮めたのと同じ絵を出す（矩形がちょうど k 倍なら、ただの整数倍）。
    [[nodiscard]] constexpr int MakeFixedOutputIntegerScale(int outputWidth, int outputHeight, int rectWidth, int rectHeight) {
        if (outputWidth <= 0 || outputHeight <= 0) {
            return 1;
        }
        const int scaleX = (rectWidth + outputWidth - 1) / outputWidth;
        const int scaleY = (rectHeight + outputHeight - 1) / outputHeight;
        const int scale = scaleX > scaleY ? scaleX : scaleY;
        return scale > 1 ? scale : 1;
    }

    /// @brief マウスの位置を出力の画素に直す原点と倍率（Input::SetPointerOffset と SetPointerScale の形。出力の位置 = (窓の位置 − 原点) × 倍率）。
    struct FixedOutputPointerTransform {
        float m_offsetX = 0.0f; ///< 原点の x（窓のクライアント領域の画素）
        float m_offsetY = 0.0f; ///< 原点の y
        float m_scaleX = 1.0f;  ///< 倍率の x
        float m_scaleY = 1.0f;  ///< 倍率の y
    };

    /// @brief 窓の中の絵の矩形 rect（表示の画素。MakeFixedOutputRect。固定の出力が off なら表示の全体）と出力の大きさから、マウスの位置を出力の画素に直す原点と倍率。
    /// @param panelOriginX / panelOriginY Debug の Game の窓が絵を出す左上（窓のクライアント領域の画素。Release は 0）
    /// @param panelScaleX / panelScaleY   Debug の Game の窓が見せている絵の画素を表示の画素に直す倍率（Release は 1。0 以下なら 1 として扱う）
    /// @note  黒い帯の上は、出力の外（負か、出力の大きさ以上）になる。矩形か出力が空なら、矩形の分の直しをしない（倍率 1）。
    [[nodiscard]] constexpr FixedOutputPointerTransform MakeFixedOutputPointerTransform(const FixedOutputRect& rect, int outputWidth, int outputHeight, float panelOriginX = 0.0f,
        float panelOriginY = 0.0f, float panelScaleX = 1.0f, float panelScaleY = 1.0f) {
        const float scaleX = panelScaleX > 0.0f ? panelScaleX : 1.0f;
        const float scaleY = panelScaleY > 0.0f ? panelScaleY : 1.0f;
        const bool isRectUsable = rect.m_width > 0 && rect.m_height > 0 && outputWidth > 0 && outputHeight > 0;
        const float rectScaleX = isRectUsable ? static_cast<float>(outputWidth) / static_cast<float>(rect.m_width) : 1.0f;
        const float rectScaleY = isRectUsable ? static_cast<float>(outputHeight) / static_cast<float>(rect.m_height) : 1.0f;
        const float rectX = isRectUsable ? static_cast<float>(rect.m_x) : 0.0f;
        const float rectY = isRectUsable ? static_cast<float>(rect.m_y) : 0.0f;
        return FixedOutputPointerTransform{ panelOriginX + rectX / scaleX, panelOriginY + rectY / scaleY, scaleX * rectScaleX, scaleY * rectScaleY };
    }

    /// @brief 固定の出力の座標（出力の左上が原点の画素）の点を、窓の中の絵の矩形 rect の座標（窓の左上が原点の画素）へ写す（L-2b。窓の解像度で描く UI の角）。
    /// @note  出力が空なら、rect の左上へ寄せずにそのまま返す。
    [[nodiscard]] constexpr Vector2 MapFixedOutputPointToWindow(const FixedOutputRect& rect, int outputWidth, int outputHeight, const Vector2& point) {
        if (outputWidth <= 0 || outputHeight <= 0) {
            return point;
        }
        return Vector2(static_cast<float>(rect.m_x) + point.x * static_cast<float>(rect.m_width) / static_cast<float>(outputWidth),
            static_cast<float>(rect.m_y) + point.y * static_cast<float>(rect.m_height) / static_cast<float>(outputHeight));
    }
} // namespace Engine
