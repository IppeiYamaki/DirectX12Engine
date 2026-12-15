#pragma once

#if ENGINE_DEBUG_TOOLS

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Engine {
    /// @brief 裏で MSBuild を 1 本走らせて、Game のプロジェクトだけをビルドする（エンジン化の E4 ③。問 7 の A）。
    /// @note  主のスレッドからだけ使う。Poll はフレームごとに呼び、待たない。MSBuild とその子（cl、link）は Windows のジョブに入れ、これを消すと止まる
    ///        （エディターを閉じたときに、裏のビルドを残さない）。同時に 1 本だけ。LT12 のビルドの鍵とは別。
    class ScriptBuildProcess final {
    public:
        /// @brief ビルドの頼み。
        struct Request final {
            std::filesystem::path m_msBuild;    ///< MSBuild.exe（一番新しい Visual Studio の物。FindMsBuildPath）
            std::filesystem::path m_project;    ///< ビルドする .vcxproj（Game.vcxproj。参照するプロジェクト（Engine）はビルドしない）
            std::string m_configuration;        ///< 構成（今の exe と同じ。"Debug" か "Development"）
            std::filesystem::path m_logFile;    ///< MSBuild のログを書くファイル（UTF-8。前の物は上書き）
        };

        /// @brief 終わったビルドの結果。
        struct Result final {
            bool m_isSucceeded = false;           ///< MSBuild が 0 で終わったか
            std::uint32_t m_exitCode = 0;
            std::vector<std::string> m_errorLines; ///< ログの誤りの行（ExtractBuildErrorLines）
            std::chrono::steady_clock::duration m_elapsed{};
        };

        ScriptBuildProcess();
        ScriptBuildProcess(const ScriptBuildProcess&) = delete;
        ScriptBuildProcess& operator=(const ScriptBuildProcess&) = delete;
        ~ScriptBuildProcess();

        /// @brief ビルドを始める（走っている間は始めない）。
        /// @return 始められなければ false（outError に理由の英語の文）
        bool Start(const Request& request, std::string& outError);

        [[nodiscard]] bool IsRunning() const;

        /// @brief 終わっていれば、結果を 1 回だけ返す（走っている間と、走らせていないときは std::nullopt）。
        [[nodiscard]] std::optional<Result> Poll();

    private:
        struct State;
        std::unique_ptr<State> m_state; ///< Windows の持ち手（ヘッダーに Windows.h を入れないため）
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
