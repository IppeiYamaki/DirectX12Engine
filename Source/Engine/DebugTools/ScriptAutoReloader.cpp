#include "Engine/DebugTools/ScriptAutoReloader.h"

#if ENGINE_DEBUG_TOOLS

#include <chrono>
#include <format>
#include <utility>
#include <vector>

#include "Engine/DebugTools/ExternalEditor.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    ScriptAutoReloader::ScriptAutoReloader(Target target) : m_target(std::move(target)) {
        std::string error;
        m_watcher = DirectoryWatcher::Create(m_target.m_sourceDirectory, error);
        if (!m_watcher) {
            ENGINE_LOG_WARN(std::format("The scripts are not reloaded automatically because the source folder could not be watched ({}): {}", error,
                PathToUtf8(m_target.m_sourceDirectory)));
        }
    }

    ScriptAutoReloader::~ScriptAutoReloader() = default;

    bool ScriptAutoReloader::Update(bool canReload) {
        if (!m_watcher) {
            return false;
        }
        const auto now = ScriptAutoReloadState::Clock::now();
        // 1. 変更を受ける（溢れたときは、どれかの Game のコードが変わったとして扱う）
        const DirectoryWatcher::Changes changes = m_watcher->Poll();
        if (changes.m_hasOverflowed) {
            m_state.NotifyChange(ScriptChangeKind::Game, now);
        }
        const std::filesystem::path* firstEngineChange = nullptr;
        for (const std::filesystem::path& path : changes.m_paths) {
            const ScriptChangeKind kind = ClassifyScriptChange(path);
            if (kind == ScriptChangeKind::Engine && firstEngineChange == nullptr) {
                firstEngineChange = &path;
            }
            m_state.NotifyChange(kind, now);
        }
        if (firstEngineChange != nullptr) {
            ENGINE_LOG_WARN(std::format("Engine code changed ({}). Engine changes are not applied until you build in Visual Studio and restart the editor.",
                PathToUtf8(*firstEngineChange)));
        }
        // 2. 終わったビルドの結果
        if (std::optional<ScriptBuildProcess::Result> result = m_process.Poll()) {
            const double seconds = std::chrono::duration<double>(result->m_elapsed).count();
            if (result->m_isSucceeded) {
                ENGINE_LOG_INFO(std::format("Script build succeeded ({:.1f} s).", seconds));
            }
            else {
                // 誤りの行は 1 行ずつ出す（ログの窓でダブルクリックすると、エディターのその行を開く）
                for (const std::string& line : result->m_errorLines) {
                    ENGINE_LOG_ERROR(std::format("Script build: {}", line));
                }
                ENGINE_LOG_ERROR(std::format("Script build failed (exit code {}, {:.1f} s). The previous scripts keep running. MSBuild log: {}", result->m_exitCode, seconds,
                    PathToUtf8(m_target.m_logFile)));
            }
            m_state.NotifyBuildFinished(result->m_isSucceeded);
        }
        // 3. 待ちが明けたらビルドを始める
        if (!m_process.IsRunning() && m_state.ShouldStartBuild(now)) {
            StartBuild();
        }
        // 4. 差し替え（停止の間だけ。再生の間は印を残して □ の後に）
        return m_state.ConsumeReload(canReload);
    }

    void ScriptAutoReloader::StartBuild() {
        m_state.NotifyBuildStarted();
        if (!m_msBuild) {
            // 初めて要ったときに 1 回だけ探す（vswhere を走らせるので、数百ミリ秒かかることがある）
            const std::vector<CodeEditor> editors = FindCodeEditors();
            m_msBuild.emplace(FindMsBuildPath(editors));
            if (!*m_msBuild) {
                ENGINE_LOG_WARN("The scripts are not built automatically because MSBuild of Visual Studio was not found. Build in Visual Studio and press Ctrl+R.");
            }
        }
        if (!*m_msBuild) {
            m_state.NotifyBuildFinished(false);
            return;
        }
        ScriptBuildProcess::Request request;
        request.m_msBuild = **m_msBuild;
        request.m_project = m_target.m_gameProject;
        request.m_configuration = m_target.m_configuration;
        request.m_logFile = m_target.m_logFile;
        std::string error;
        if (!m_process.Start(request, error)) {
            ENGINE_LOG_WARN(std::format("The script build could not be started ({}).", error));
            m_state.NotifyBuildFinished(false);
            return;
        }
        ENGINE_LOG_INFO(std::format("Script build started: {} ({}).", PathToUtf8(m_target.m_gameProject.filename()), m_target.m_configuration));
    }

    std::string ScriptAutoReloader::MakeStatusText(DebugLanguage language) const {
        std::string text;
        switch (m_state.GetPhase()) {
        case ScriptAutoReloadState::Phase::Waiting:
        case ScriptAutoReloadState::Phase::Building:
            text = SelectDebugText(language, "スクリプトをビルド中", "Building scripts");
            break;
        case ScriptAutoReloadState::Phase::WaitingForStop:
            text = SelectDebugText(language, "スクリプトは □ の後に反映", "Scripts apply after stop");
            break;
        case ScriptAutoReloadState::Phase::Failed:
            text = SelectDebugText(language, "スクリプトのビルドの誤り（ログの窓）", "Script build failed (see log)");
            break;
        case ScriptAutoReloadState::Phase::Idle:
            break;
        }
        if (m_state.HasEngineChanges()) {
            if (!text.empty()) {
                text += "  ";
            }
            text += SelectDebugText(language, "Engine の変更は起動し直すまで入らない", "Engine changes need a restart");
        }
        return text;
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
