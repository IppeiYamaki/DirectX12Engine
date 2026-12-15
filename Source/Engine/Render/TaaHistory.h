#pragma once

#include <cstdint>

#include "Engine/Utility/Math/Matrix.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    /// @brief TAA の履歴を捨てる、カメラが 1 フレームで飛んだとみなす位置の差（m）と向きの差（度）。手の確かめで決める仮の値（TAA の t2）。
    constexpr float kTaaCameraCutDistance = 10.0f;
    constexpr float kTaaCameraCutAngleDegrees = 60.0f;

    /// @brief 視点 1 つ分の、TAA の履歴の覚え（TaaPass が視点ごとに持つ）。
    struct TaaHistoryState final {
        std::uint64_t m_frameNumber = 0; ///< 前に TAA を描いたフレームの番号（Time::GetFrameCount）
        int m_width = 0;                 ///< 前に描いた履歴の大きさ（画素）
        int m_height = 0;
        Matrix m_projection;             ///< 前に描いたフレームの射影（ジッターの無い物）
        Vector3 m_cameraPosition;        ///< 前に描いたフレームのカメラの位置
        Vector3 m_cameraForward;         ///< 前に描いたフレームのカメラの前（長さ 1）
        bool m_isValid = false;          ///< 履歴があるか
    };

    /// @brief このフレームの視点の値（TaaPass が RenderView と出力の大きさから作る）。
    struct TaaHistoryInput final {
        std::uint64_t m_frameNumber = 0;
        int m_width = 0;
        int m_height = 0;
        Matrix m_projection;
        Vector3 m_cameraPosition;
        Vector3 m_cameraForward; ///< カメラの前（長さ 1。ビュー行列から MakeTaaCameraForward で作る）
    };

    /// @brief ビュー行列（ワールド → ビュー。行ベクトル × 行列）から、カメラの前（ワールドの向き。長さ 1）を出す。
    [[nodiscard]] Vector3 MakeTaaCameraForward(const Matrix& view);

    /// @brief 履歴を捨てるか（前に描いていない、前のフレームが 1 つ前でない、大きさか射影が変わった、カメラが飛んだ）。
    [[nodiscard]] bool ShouldResetTaaHistory(const TaaHistoryState& state, const TaaHistoryInput& input);

    /// @brief このフレームを、次のフレームのために覚える（描いたフレームの終わりに呼ぶ）。
    void RememberTaaHistory(TaaHistoryState& state, const TaaHistoryInput& input);
} // namespace Engine
