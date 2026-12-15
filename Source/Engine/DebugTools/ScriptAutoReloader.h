#pragma once

#if ENGINE_DEBUG_TOOLS

#include <filesystem>
#include <optional>
#include <string>

#include "Engine/DebugTools/ScriptAutoReload.h"
#include "Engine/DebugTools/ScriptBuildProcess.h"
#include "Engine/Platform/DirectoryWatcher.h"
#include "Engine/Utility/DebugLanguage.h"

namespace Engine {
    /// @brief 保存を見つけて、裏で Game をビルドし、差し替えを頼む（エンジン化の E4 ③）。
    /// @note  Application が、Game の DLL の形（GameModule::CanSwitch）で回すときだけ持つ。フレームごとに Update を呼ぶ。
    ///        Source/Game の下の .cpp・.h を保存したら、最後の保存から 0.5 秒待って Game のプロジェクトだけをビルドし、通ったら差し替えを頼む（停止の間だけ。
    ///        再生の間は □ の後）。Source/Engine の下の保存は、起動し直すまで入らないことをログと帯に出すだけ（問 9 の A）。
    ///        settings.json の debug.autoReloadScripts が false なら作らない（Ctrl+R の手の形だけ）。
    class ScriptAutoReloader final {
    public:
        /// @brief 見る場所とビルドする物（Application が ApplicationSettings から渡す）。
        struct Target final {
            std::filesystem::path m_sourceDirectory; ///< リポジトリの Source（見張るフォルダ）
            std::filesystem::path m_gameProject;     ///< Game.vcxproj
            std::filesystem::path m_logFile;         ///< MSBuild のログ（利用者のフォルダの ScriptBuild.log）
            std::string m_configuration;             ///< 今の exe の構成（"Debug" か "Development"）
        };

        /// @brief 見張りを始める（始められなければ Warn を出し、何もしない係になる）。
        explicit ScriptAutoReloader(Target target);
        ScriptAutoReloader(const ScriptAutoReloader&) = delete;
        ScriptAutoReloader& operator=(const ScriptAutoReloader&) = delete;
        ~ScriptAutoReloader();

        /// @brief 1 フレーム進める（変更を受け、ビルドを始め、終わったビルドの結果をログに出す）。
        /// @param canReload 今スクリプトを差し替えられるか（Application::CanReloadScripts と、Scene の切り替えの予約が無いこと）
        /// @return 差し替えを頼むべきなら true（通ったビルドごとに 1 回だけ）
        [[nodiscard]] bool Update(bool canReload);

        /// @brief メニューの帯の右に出す文字（何もしていなければ空）。
        [[nodiscard]] std::string MakeStatusText(DebugLanguage language) const;

    private:
        /// @brief ビルドを始める（MSBuild は初めて要ったときに探す）。
        void StartBuild();

        Target m_target;
        std::optional<DirectoryWatcher> m_watcher;
        ScriptAutoReloadState m_state;
        ScriptBuildProcess m_process;
        std::optional<std::optional<std::filesystem::path>> m_msBuild; ///< 探した MSBuild（外の optional が「探したか」、中が「見つかったか」）
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
