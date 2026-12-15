#pragma once

#if ENGINE_DEBUG_TOOLS

#include <cstdint>

namespace Engine {
    /// @brief パストレースが 1 フレームに使う GPU の時間の目標（ms。PT6 の時間の枠。計画 final_pt6.md の 1）。
    inline constexpr double kPathTraceFrameBudgetMilliseconds = 33.0;
    /// @brief 画面を行の帯に分ける数の目安（帯の高さは、画面の高さ ÷ この数を 8 の倍数に切り上げた行の数）。
    inline constexpr std::uint32_t kPathTraceBandDivisions = 16;
    /// @brief 1 フレームに流す画面の周の数の上限（速い場面でも、1 フレームのサンプルはこの数まで）。
    inline constexpr std::uint32_t kPathTraceMaxPassesPerFrame = 4;

    /// @brief 帯の高さ（行の数）。画面の高さ ÷ kPathTraceBandDivisions を、計算シェーダーのグループの 1 辺（8）の倍数に切り上げる（最小 8）。
    /// @param height 画面の高さ（画素。0 でもよい）
    [[nodiscard]] std::uint32_t ComputePathTraceBandHeight(std::uint32_t height);

    /// @brief 画面を 1 周する帯の数（height ÷ bandHeight の切り上げ。height が 0 なら 0）。
    [[nodiscard]] std::uint32_t ComputePathTraceBandsPerPass(std::uint32_t height, std::uint32_t bandHeight);

    /// @brief 次のフレームに流す帯の数を、前に測った GPU の時間から決める。
    /// @param current             今の帯の数
    /// @param measuredMilliseconds 測ったフレームの、帯を流した GPU の時間（ms）
    /// @param measuredBands        測ったフレームに流した帯の数（0 なら測っていないので、current のまま）
    /// @param maxBands             帯の数の上限（1 以上。画面の帯の数 × kPathTraceMaxPassesPerFrame）
    /// @return 1〜maxBands の帯の数。目標の時間より長ければ半分にし、短ければ 2 倍まで増やす（どちらも、測った 1 帯の時間から出した目標に入る数を超えない）
    [[nodiscard]] std::uint32_t ComputeNextPathTraceBandBudget(std::uint32_t current, double measuredMilliseconds, std::uint32_t measuredBands, std::uint32_t maxBands);
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
