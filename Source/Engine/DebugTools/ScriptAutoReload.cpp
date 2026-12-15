#include "Engine/DebugTools/ScriptAutoReload.h"

#if ENGINE_DEBUG_TOOLS

#include <algorithm>
#include <array>
#include <charconv>
#include <system_error>

#include "Engine/DebugTools/ExternalEditor.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    namespace {
        /// @brief ビルドし直す拡張子（英字は小文字）。
        constexpr std::array<std::wstring_view, 5> kScriptExtensions = { L".cpp", L".h", L".hpp", L".inl", L".ixx" };

        /// @brief 英字だけを小文字にする。
        [[nodiscard]] std::wstring ToLowerAscii(std::wstring_view text) {
            std::wstring lower(text);
            std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c; });
            return lower;
        }

        [[nodiscard]] bool IsAsciiDigit(char c) { return c >= '0' && c <= '9'; }
        [[nodiscard]] bool IsAsciiLetter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

        /// @brief 前後の空白（と改行）を外す。
        [[nodiscard]] std::string_view Trim(std::string_view text) {
            while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
                text.remove_prefix(1);
            }
            while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) {
                text.remove_suffix(1);
            }
            return text;
        }
    } // namespace

    ScriptChangeKind ClassifyScriptChange(const std::filesystem::path& relativeToSource) {
        const std::wstring extension = ToLowerAscii(relativeToSource.extension().native());
        if (std::find(kScriptExtensions.begin(), kScriptExtensions.end(), extension) == kScriptExtensions.end()) {
            return ScriptChangeKind::None;
        }
        const auto first = relativeToSource.begin();
        if (first == relativeToSource.end() || relativeToSource.is_absolute()) {
            return ScriptChangeKind::None;
        }
        const std::wstring top = ToLowerAscii(first->native());
        if (top == L"game") {
            return ScriptChangeKind::Game;
        }
        if (top == L"engine") {
            return ScriptChangeKind::Engine;
        }
        return ScriptChangeKind::None;
    }

    std::optional<BuildLogLocation> FindBuildLogLocation(std::string_view line) {
        // "<ドライブ>:\" か "<ドライブ>:/" から始まるパスを探し、その後の最初の "(<数>[,<数>]):" を場所にする
        for (std::size_t start = 0; start + 3 <= line.size(); ++start) {
            if (!IsAsciiLetter(line[start]) || line[start + 1] != ':' || (line[start + 2] != '\\' && line[start + 2] != '/')) {
                continue;
            }
            if (start > 0 && IsAsciiLetter(line[start - 1])) {
                continue; // "abc:\" のような途中の字は、ドライブではない
            }
            for (std::size_t open = line.find('(', start + 3); open != std::string_view::npos; open = line.find('(', open + 1)) {
                std::size_t cursor = open + 1;
                std::size_t digitsEnd = cursor;
                while (digitsEnd < line.size() && IsAsciiDigit(line[digitsEnd])) {
                    ++digitsEnd;
                }
                if (digitsEnd == cursor) {
                    continue;
                }
                std::uint32_t lineNumber = 0;
                if (std::from_chars(line.data() + cursor, line.data() + digitsEnd, lineNumber).ec != std::errc{} || lineNumber == 0) {
                    continue;
                }
                cursor = digitsEnd;
                if (cursor < line.size() && line[cursor] == ',') {
                    ++cursor;
                    while (cursor < line.size() && IsAsciiDigit(line[cursor])) {
                        ++cursor;
                    }
                }
                if (cursor + 1 < line.size() && line[cursor] == ')' && line[cursor + 1] == ':') {
                    const std::optional<std::filesystem::path> path = TryUtf8ToPath(line.substr(start, open - start));
                    if (!path) {
                        return std::nullopt;
                    }
                    return BuildLogLocation{ .m_file = *path, .m_line = lineNumber };
                }
            }
            return std::nullopt;
        }
        return std::nullopt;
    }

    std::vector<std::string> ExtractBuildErrorLines(std::string_view log) {
        std::vector<std::string> lines;
        while (!log.empty()) {
            const std::size_t end = log.find('\n');
            std::string_view line = Trim(log.substr(0, end));
            log = end == std::string_view::npos ? std::string_view{} : log.substr(end + 1);
            if (line.find(": error ") == std::string_view::npos && line.find(": fatal error ") == std::string_view::npos) {
                continue;
            }
            // MSBuild が付ける " [<プロジェクト>]" を外す
            if (!line.empty() && line.back() == ']') {
                if (const std::size_t open = line.rfind(" ["); open != std::string_view::npos) {
                    line = Trim(line.substr(0, open));
                }
            }
            if (std::find(lines.begin(), lines.end(), line) == lines.end()) {
                lines.emplace_back(line);
            }
        }
        return lines;
    }

    std::filesystem::path MakeMsBuildPathFromDevenv(const std::filesystem::path& devenv) {
        // devenv.exe → IDE → Common7 → 入れ物
        const std::filesystem::path installation = devenv.parent_path().parent_path().parent_path();
        return installation / L"MSBuild" / L"Current" / L"Bin" / L"amd64" / L"MSBuild.exe";
    }

    std::optional<std::filesystem::path> FindMsBuildPath(std::span<const CodeEditor> editors) {
        for (const CodeEditor& editor : editors) {
            if (editor.m_kind != CodeEditorKind::VisualStudio) {
                continue;
            }
            std::error_code error;
            std::filesystem::path msBuild = MakeMsBuildPathFromDevenv(editor.m_executable);
            if (std::filesystem::is_regular_file(msBuild, error)) {
                return msBuild;
            }
        }
        return std::nullopt;
    }

    std::optional<std::filesystem::path> FindComponentScriptFile(std::string_view sourceFile) {
        if (sourceFile.empty()) {
            return std::nullopt;
        }
        std::optional<std::filesystem::path> path = TryUtf8ToPath(sourceFile);
        if (!path || !path->is_absolute()) {
            return std::nullopt;
        }
        std::error_code error;
        if (!std::filesystem::is_regular_file(*path, error)) {
            return std::nullopt;
        }
        return path->lexically_normal();
    }

    void ScriptAutoReloadState::NotifyChange(ScriptChangeKind kind, Clock::time_point now) {
        if (kind == ScriptChangeKind::Engine) {
            m_hasEngineChanges = true;
            return;
        }
        if (kind != ScriptChangeKind::Game) {
            return;
        }
        m_hasPendingChange = true;
        m_lastChange = now;
        // 新しい保存の後は、前に通ったビルドでは差し替えない（次のビルドの結果を待つ）
        m_isReloadReady = false;
    }

    bool ScriptAutoReloadState::ShouldStartBuild(Clock::time_point now) const {
        return m_hasPendingChange && !m_isBuilding && now - m_lastChange >= kQuietTime;
    }

    void ScriptAutoReloadState::NotifyBuildStarted() {
        m_hasPendingChange = false;
        m_isBuilding = true;
        m_isReloadReady = false;
    }

    void ScriptAutoReloadState::NotifyBuildFinished(bool isSucceeded) {
        m_isBuilding = false;
        m_isLastBuildFailed = !isSucceeded;
        // ビルドの間に保存していたら、この結果では差し替えない（すぐ次のビルドが始まる）
        m_isReloadReady = isSucceeded && !m_hasPendingChange;
    }

    bool ScriptAutoReloadState::ConsumeReload(bool canReload) {
        if (!m_isReloadReady || !canReload) {
            return false;
        }
        m_isReloadReady = false;
        return true;
    }

    ScriptAutoReloadState::Phase ScriptAutoReloadState::GetPhase() const {
        if (m_isBuilding) {
            return Phase::Building;
        }
        if (m_hasPendingChange) {
            return Phase::Waiting;
        }
        if (m_isReloadReady) {
            return Phase::WaitingForStop;
        }
        if (m_isLastBuildFailed) {
            return Phase::Failed;
        }
        return Phase::Idle;
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
