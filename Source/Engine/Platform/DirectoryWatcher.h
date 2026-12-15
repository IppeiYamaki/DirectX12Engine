#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Engine {
    /// @brief フォルダの下（子のフォルダも含む）のファイルの変更を見張る（Windows の ReadDirectoryChangesW。エンジン化の E4 ③）。
    /// @note  主のスレッドからだけ使う。Poll はフレームごとに呼び、待たない（重ねた I/O の結果を見るだけ）。
    ///        見張りの間に OS の入れ物が溢れたら、どのファイルかは分からないので m_hasOverflowed を立てる（呼ぶ側は「何か変わった」として扱う）。
    class DirectoryWatcher final {
    public:
        /// @brief Poll の結果。
        struct Changes final {
            std::vector<std::filesystem::path> m_paths; ///< 変わったファイル（見張るフォルダからの相対パス。同じ物は 1 つにまとめる。消したと名前の変更の古い名前は入れない）
            bool m_hasOverflowed = false;               ///< OS の入れ物が溢れ、取りこぼしがあったか
        };

        /// @brief 見張りを始める。
        /// @return 始められなければ std::nullopt（outError に理由。Windows の誤りの番号を含む英語の文）
        [[nodiscard]] static std::optional<DirectoryWatcher> Create(const std::filesystem::path& directory, std::string& outError);

        DirectoryWatcher(const DirectoryWatcher&) = delete;
        DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;
        DirectoryWatcher(DirectoryWatcher&& other) noexcept;
        DirectoryWatcher& operator=(DirectoryWatcher&& other) noexcept;
        ~DirectoryWatcher();

        /// @brief 前に呼んでから届いた変更を受け取る（待たない。届いていなければ空）。
        [[nodiscard]] Changes Poll();

        [[nodiscard]] const std::filesystem::path& GetDirectory() const { return m_directory; }

    private:
        struct State;

        DirectoryWatcher() = default;

        std::filesystem::path m_directory;
        std::unique_ptr<State> m_state; ///< Windows の持ち手と入れ物（ヘッダーに Windows.h を入れないため）
    };
} // namespace Engine
