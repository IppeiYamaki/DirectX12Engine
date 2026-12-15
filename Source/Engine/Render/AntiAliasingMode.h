#pragma once

#include <cstdint>

namespace Engine {
    /// @brief 縁の取り方（CameraComponent の欄「縁の取り方」と、RenderFrame の PostEffectSettings。TAA の t2）。カメラごとに 1 つを選ぶ。
    ///        Scene の CameraComponent.h が include するので、ほかの型を含まない（ToneMappingMode.h と同じ）。
    /// @note  FXAA（PostEffectSettings::m_isFxaaEnabled）は別の欄で、どれと一緒にも使える。
    enum class AntiAliasingMode : std::uint8_t {
        Msaa, ///< 多重サンプル（場面の的を、エンジンの MSAA の数（settings.json の graphics.msaa。RenderSystem::GetMsaaSampleCount）で描く。Engine の既定）
        Taa,  ///< 時間方向（場面の的を 1 サンプルで、画素より小さくずらして描き、前のフレームの絵と混ぜる。TaaPass）
        None, ///< なし（場面の的を 1 サンプルで描き、何も掛けない）
    };

    /// @brief TAA の履歴の重みの範囲と既定（今の絵は 1 − 重み。CameraComponent の欄と PostEffectSettings）。
    constexpr float kMinTaaHistoryWeight = 0.8f;
    constexpr float kMaxTaaHistoryWeight = 0.98f;
    constexpr float kDefaultTaaHistoryWeight = 0.9f;
    /// @brief TAA のジッターの並びの長さ（8 か 16 のどちらか）と既定。
    constexpr std::uint32_t kShortTaaJitterLength = 8;
    constexpr std::uint32_t kLongTaaJitterLength = 16;
    constexpr std::uint32_t kDefaultTaaJitterLength = kShortTaaJitterLength;
    /// @brief TAA の描く解像度（出力に対する 1 辺の比を百分率で。100 / 77 / 67 / 59 / 50 のどれか。縁の取り方が Taa のときだけ効く。TAA の t3）と既定。
    ///        100 未満なら、場面を小さく描き、TaaPass が出力の大きさへ引き上げる（時間方向のアップスケーリング）。
    constexpr std::uint32_t kTaaRenderScalePercents[] = { 100u, 77u, 67u, 59u, 50u };
    constexpr std::uint32_t kDefaultTaaRenderScalePercent = 100u;

    /// @brief percent が kTaaRenderScalePercents のどれかか。
    [[nodiscard]] constexpr bool IsTaaRenderScalePercent(std::uint32_t percent) {
        for (const std::uint32_t candidate : kTaaRenderScalePercents) {
            if (candidate == percent) {
                return true;
            }
        }
        return false;
    }

    /// @brief 縁の取り方で、場面を描く解像度の百分率を選ぶ（TAA の t3）。
    /// @param mode    視点のカメラの縁の取り方
    /// @param percent カメラの欄「描く解像度」の値
    /// @return Taa で percent が使える値なら percent、ほかは 100（Msaa と None は、いつも出力の大きさで描く）
    [[nodiscard]] constexpr std::uint32_t SelectTaaRenderScalePercent(AntiAliasingMode mode, std::uint32_t percent) {
        return mode == AntiAliasingMode::Taa && IsTaaRenderScalePercent(percent) ? percent : 100u;
    }

    /// @brief 出力の 1 辺の画素の数と描く解像度の百分率から、場面を描く 1 辺の画素の数を出す（四捨五入。出力が 1 以上なら 1 以上。TAA の t3）。
    /// @param outputSize 出力の幅か高さ（画素。0 以下なら 0 を返す）
    /// @param percent    描く解像度（SelectTaaRenderScalePercent の値。100 以上なら outputSize のまま）
    [[nodiscard]] constexpr int MakeTaaRenderSize(int outputSize, std::uint32_t percent) {
        if (outputSize <= 0) {
            return 0;
        }
        if (percent >= 100u) {
            return outputSize;
        }
        const long long scaled = (static_cast<long long>(outputSize) * static_cast<long long>(percent) + 50) / 100;
        return scaled < 1 ? 1 : static_cast<int>(scaled);
    }

    /// @brief 縁の取り方で、場面の的のサンプルの数を選ぶ（SceneTargetPass が視点ごとに使う）。
    /// @param mode              視点のカメラの縁の取り方
    /// @param engineSampleCount エンジンの MSAA の数（1、2、4、8。この GPU が扱える数）
    /// @return Msaa なら engineSampleCount、Taa と None なら 1
    [[nodiscard]] constexpr std::uint32_t SelectSceneSampleCount(AntiAliasingMode mode, std::uint32_t engineSampleCount) {
        return mode == AntiAliasingMode::Msaa ? engineSampleCount : 1u;
    }
} // namespace Engine
