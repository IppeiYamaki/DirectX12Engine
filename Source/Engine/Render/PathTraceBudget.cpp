#include "Engine/Render/PathTraceBudget.h"

#if ENGINE_DEBUG_TOOLS

#include <algorithm>
#include <cmath>

namespace Engine {
    namespace {
        constexpr std::uint32_t kBandRowAlignment = 8; ///< PathTraceCS の [numthreads(8, 8, 1)] の 1 辺（帯の境をグループの境にそろえる）
    } // namespace

    std::uint32_t ComputePathTraceBandHeight(std::uint32_t height) {
        const std::uint32_t rows = (height + kPathTraceBandDivisions - 1) / kPathTraceBandDivisions;
        const std::uint32_t aligned = (rows + kBandRowAlignment - 1) / kBandRowAlignment * kBandRowAlignment;
        return std::max(aligned, kBandRowAlignment);
    }

    std::uint32_t ComputePathTraceBandsPerPass(std::uint32_t height, std::uint32_t bandHeight) {
        if (height == 0 || bandHeight == 0) {
            return 0;
        }
        return (height + bandHeight - 1) / bandHeight;
    }

    std::uint32_t ComputeNextPathTraceBandBudget(std::uint32_t current, double measuredMilliseconds, std::uint32_t measuredBands, std::uint32_t maxBands) {
        const std::uint32_t limit = std::max(maxBands, 1u);
        const std::uint32_t clampedCurrent = std::clamp(current, 1u, limit);
        if (measuredBands == 0 || !(measuredMilliseconds > 0.0) || !std::isfinite(measuredMilliseconds)) {
            return clampedCurrent; // 測っていない（このフレームに流していない、時刻が取れなかった）
        }
        // 測った 1 帯の時間から、目標に入る帯の数（少なくとも 1）
        const double perBand = measuredMilliseconds / static_cast<double>(measuredBands);
        const double fit = std::floor(kPathTraceFrameBudgetMilliseconds / perBand);
        const std::uint32_t fitting = fit >= static_cast<double>(limit) ? limit : std::max(static_cast<std::uint32_t>(fit), 1u);
        // 長ければ半分（大きく減らす）、短ければ 2 倍まで（少しずつ増やす）。どちらも目標に入る数を超えない
        const std::uint32_t next = measuredMilliseconds > kPathTraceFrameBudgetMilliseconds ? std::min(clampedCurrent / 2, fitting) : std::min(clampedCurrent * 2, fitting);
        return std::clamp(next, 1u, limit);
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
