#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MeshReduceSettings.h"

namespace MeshReduce {
    /// @brief 一括の表の形式の名前（"format"）と版（"version"）。
    inline constexpr std::string_view kJobsFormat = "MeshReduceJobs";
    inline constexpr int kJobsVersion = 1;

    /// @brief 設定の値の範囲と組み合わせを確かめる（コマンドラインと一括の表で同じ決まり）。
    /// @param outError 誤りのときの理由（日本語。使う側が頭に何の設定かを付ける）
    /// @return 正しければ true
    [[nodiscard]] bool TryValidateSettings(const ReduceSettings& settings, std::string& outError);

    /// @brief 一括の表（JSON。書き方は README.md の「一括の表」）を読み、モデルごとの設定にする。
    /// @param path     表のファイル（input、output、preview の相対パスは、このファイルのフォルダから）
    /// @param outError 読めないときの理由（日本語。どの項目か（jobs[2].triangles など）を付ける）
    /// @return 読めなければ std::nullopt
    /// @note  "defaults" の値を各項目の値で上書きする。知らない鍵は誤りにする（書き間違いで設定が黙って効かないことを防ぐ）。
    [[nodiscard]] std::optional<std::vector<ReduceSettings>> TryReadJobs(const std::filesystem::path& path, std::string& outError);

    /// @brief 一括の表の文（JSON）を読む（TryReadJobs の中身。試しのために分けてある）。
    /// @param text       表の文（UTF-8）
    /// @param baseFolder input、output、preview の相対パスの起点
    [[nodiscard]] std::optional<std::vector<ReduceSettings>> TryParseJobs(std::string_view text, const std::filesystem::path& baseFolder, std::string& outError);
} // namespace MeshReduce
