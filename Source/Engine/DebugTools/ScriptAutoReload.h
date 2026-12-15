#pragma once

#if ENGINE_DEBUG_TOOLS

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/DebugTools/ExternalEditor.h"

namespace Engine {
    /// @brief 変わったファイルが、どちらのコードか（エンジン化の E4 ③）。
    enum class ScriptChangeKind : std::uint8_t {
        None,   ///< 見ない物（コードでない、Game と Engine の外、ThirdParty など）
        Game,   ///< Game のコード（Source/Game の下の .cpp .h .hpp .inl .ixx）。裏でビルドして差し替える
        Engine, ///< Engine のコード（Source/Engine の下）。起動し直すまで入らない（問 9 の A）
    };

    /// @brief 変わったファイルを分ける。
    /// @param relativeToSource リポジトリの Source のフォルダからの相対パス（DirectoryWatcher の結果）
    [[nodiscard]] ScriptChangeKind ClassifyScriptChange(const std::filesystem::path& relativeToSource);

    /// @brief ビルドのログの、ファイルと行の場所（MSBuild と cl の "<パス>(<行>[,<列>]): error ..." の形）。
    struct BuildLogLocation final {
        std::filesystem::path m_file; ///< 絶対パス
        std::uint32_t m_line = 0;     ///< 1 始まり
    };

    /// @brief ログの 1 行から、ファイルと行の場所を探す（ログの窓のダブルクリックで、エディターのその行を開くため）。
    /// @return "<ドライブ>:\...(<行>[,<列>]):" の形が無ければ std::nullopt
    [[nodiscard]] std::optional<BuildLogLocation> FindBuildLogLocation(std::string_view line);

    /// @brief MSBuild のログ（UTF-8）から、誤りの行だけを順に取り出す（": error " か ": fatal error " を含む行。同じ行は 1 つにまとめる。末尾の " [<プロジェクト>]" は外す）。
    [[nodiscard]] std::vector<std::string> ExtractBuildErrorLines(std::string_view log);

    /// @brief Visual Studio の devenv.exe のパスから、同じ入れ物の 64 ビットの MSBuild.exe のパスを作る（<入れ物>\Common7\IDE\devenv.exe → <入れ物>\MSBuild\Current\Bin\amd64\MSBuild.exe）。
    /// @note  ファイルがあるかは見ない。
    [[nodiscard]] std::filesystem::path MakeMsBuildPathFromDevenv(const std::filesystem::path& devenv);

    /// @brief 見つけたエディターの一覧から、一番新しい Visual Studio の MSBuild.exe を選ぶ（ファイルがある物だけ。無ければ std::nullopt）。
    [[nodiscard]] std::optional<std::filesystem::path> FindMsBuildPath(std::span<const CodeEditor> editors);

    /// @brief 型の登録が覚えている .cpp のパス（ENGINE_REGISTER_COMPONENT の __FILE__。UTF-8）から、「スクリプトを開く」で開くファイルを決める（エンジン化の E4 ④）。
    /// @note  空、相対のパス、UTF-8 として読めない、ファイルが無い（別の PC でビルドした DLL など）なら std::nullopt。Engine の型の .cpp も返す（読むための目的）。
    [[nodiscard]] std::optional<std::filesystem::path> FindComponentScriptFile(std::string_view sourceFile);

    /// @brief 保存を見つけてから、ビルドして差し替えるまでの順番（エンジン化の E4 ③。時刻を外から受けるので、窓なしで試せる）。
    /// @note  続けて保存したら、最後の保存から kQuietTime 待って 1 回にまとめる。ビルドの間に保存したら、終わった後にもう 1 回ビルドする
    ///        （そのときは、終わったビルドの結果では差し替えない）。ビルドが通ったら、差し替えられるとき（停止の間）に 1 回だけ差し替えを頼む（問 8 の A）。
    class ScriptAutoReloadState final {
    public:
        using Clock = std::chrono::steady_clock;
        static constexpr Clock::duration kQuietTime = std::chrono::milliseconds(500); ///< 最後の保存から待つ時間

        /// @brief 帯に出す今の状態。
        enum class Phase : std::uint8_t {
            Idle,           ///< 何もしていない
            Waiting,        ///< 保存を見つけ、まとめるために待っている
            Building,       ///< 裏でビルドしている
            WaitingForStop, ///< ビルドが通り、停止するのを待っている（再生の間）
            Failed,         ///< 最後のビルドが通らなかった（次の保存まで）
        };

        /// @brief 変更を受ける（None は無視。Engine は印を立てるだけ）。
        void NotifyChange(ScriptChangeKind kind, Clock::time_point now);

        /// @brief 今ビルドを始めるべきか（Game の変更があり、最後の変更から kQuietTime たち、ビルドしていない）。
        [[nodiscard]] bool ShouldStartBuild(Clock::time_point now) const;

        /// @brief ビルドを始めた（待っている変更は、このビルドに入る）。
        void NotifyBuildStarted();

        /// @brief ビルドが終わった。
        void NotifyBuildFinished(bool isSucceeded);

        /// @brief 差し替えを頼むべきか（通ったビルドがあり、canReload が true なら、1 回だけ true を返して印を消す）。
        [[nodiscard]] bool ConsumeReload(bool canReload);

        [[nodiscard]] Phase GetPhase() const;
        [[nodiscard]] bool HasEngineChanges() const { return m_hasEngineChanges; }

    private:
        bool m_hasPendingChange = false;   ///< まだビルドに入っていない Game の変更があるか
        Clock::time_point m_lastChange{};  ///< 最後の Game の変更の時刻
        bool m_isBuilding = false;
        bool m_isReloadReady = false;      ///< 通ったビルドを、まだ差し替えていない
        bool m_isLastBuildFailed = false;
        bool m_hasEngineChanges = false;   ///< 起動してから Engine のコードが変わったか（起動し直すまで消えない）
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
