#include "Engine/Platform/DirectoryWatcher.h"

#include <algorithm>
#include <array>
#include <format>
#include <utility>

#include <Windows.h>

namespace Engine {
    namespace {
        constexpr DWORD kNotifyFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE; ///< 作る・名前を変える・書く（VS の保存は、一時のファイルから名前を変える形もある）
        constexpr std::size_t kBufferBytes = 64 * 1024;                                                                           ///< 結果の入れ物（DWORD の境に揃える。ネットワークのフォルダでは 64 KB が上限）
    } // namespace

    struct DirectoryWatcher::State final {
        HANDLE m_directory = INVALID_HANDLE_VALUE;
        HANDLE m_event = nullptr;
        OVERLAPPED m_overlapped{};
        alignas(DWORD) std::array<std::byte, kBufferBytes> m_buffer{};
        bool m_isPending = false; ///< ReadDirectoryChangesW を出していて、結果を待っているか

        State() = default;
        State(const State&) = delete;
        State& operator=(const State&) = delete;
        ~State() {
            if (m_directory != INVALID_HANDLE_VALUE) {
                if (m_isPending) {
                    // 出している読みを止めて、終わるのを待つ（入れ物を消す前に）
                    ::CancelIoEx(m_directory, &m_overlapped);
                    DWORD bytes = 0;
                    ::GetOverlappedResult(m_directory, &m_overlapped, &bytes, TRUE);
                }
                ::CloseHandle(m_directory);
            }
            if (m_event != nullptr) {
                ::CloseHandle(m_event);
            }
        }

        /// @brief 次の読みを出す。
        [[nodiscard]] bool Issue(DWORD& outError) {
            ::ResetEvent(m_event);
            m_overlapped = {};
            m_overlapped.hEvent = m_event;
            if (::ReadDirectoryChangesW(m_directory, m_buffer.data(), static_cast<DWORD>(m_buffer.size()), TRUE, kNotifyFilter, nullptr, &m_overlapped, nullptr) == FALSE) {
                outError = ::GetLastError();
                m_isPending = false;
                return false;
            }
            m_isPending = true;
            return true;
        }
    };

    std::optional<DirectoryWatcher> DirectoryWatcher::Create(const std::filesystem::path& directory, std::string& outError) {
        auto state = std::make_unique<State>();
        state->m_directory = ::CreateFileW(directory.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (state->m_directory == INVALID_HANDLE_VALUE) {
            outError = std::format("CreateFile failed (error {})", ::GetLastError());
            return std::nullopt;
        }
        state->m_event = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (state->m_event == nullptr) {
            outError = std::format("CreateEvent failed (error {})", ::GetLastError());
            return std::nullopt;
        }
        DWORD error = 0;
        if (!state->Issue(error)) {
            outError = std::format("ReadDirectoryChangesW failed (error {})", error);
            return std::nullopt;
        }
        DirectoryWatcher watcher;
        watcher.m_directory = directory;
        watcher.m_state = std::move(state);
        return std::optional<DirectoryWatcher>(std::move(watcher));
    }

    DirectoryWatcher::DirectoryWatcher(DirectoryWatcher&& other) noexcept = default;
    DirectoryWatcher& DirectoryWatcher::operator=(DirectoryWatcher&& other) noexcept = default;
    DirectoryWatcher::~DirectoryWatcher() = default;

    DirectoryWatcher::Changes DirectoryWatcher::Poll() {
        Changes changes;
        if (m_state == nullptr) {
            return changes;
        }
        State& state = *m_state;
        // 1 フレームに届いた分を全部読む（読むたびに次の読みを出す。上限の回数で切り、残りは次のフレームに）
        for (int round = 0; round < 16 && state.m_isPending; ++round) {
            DWORD bytes = 0;
            if (::GetOverlappedResult(state.m_directory, &state.m_overlapped, &bytes, FALSE) == FALSE) {
                const DWORD error = ::GetLastError();
                if (error == ERROR_IO_INCOMPLETE) {
                    break; // まだ届いていない
                }
                // 入れ物が溢れた（ERROR_NOTIFY_ENUM_DIR）か、ほかの誤り。どちらも取りこぼしとして扱う
                changes.m_hasOverflowed = true;
                bytes = 0;
                if (error != ERROR_NOTIFY_ENUM_DIR) {
                    state.m_isPending = false;
                    DWORD issueError = 0;
                    if (!state.Issue(issueError)) {
                        break;
                    }
                    continue;
                }
            }
            if (bytes == 0) {
                // 0 バイトで終わったときも、溢れたのと同じ（どのファイルかが分からない）
                changes.m_hasOverflowed = true;
            }
            else {
                std::size_t offset = 0;
                for (;;) {
                    const auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(state.m_buffer.data() + offset);
                    if (info->Action != FILE_ACTION_REMOVED && info->Action != FILE_ACTION_RENAMED_OLD_NAME) {
                        std::filesystem::path path(std::wstring_view(info->FileName, info->FileNameLength / sizeof(WCHAR)));
                        if (std::find(changes.m_paths.begin(), changes.m_paths.end(), path) == changes.m_paths.end()) {
                            changes.m_paths.push_back(std::move(path));
                        }
                    }
                    if (info->NextEntryOffset == 0) {
                        break;
                    }
                    offset += info->NextEntryOffset;
                }
            }
            DWORD issueError = 0;
            if (!state.Issue(issueError)) {
                changes.m_hasOverflowed = true;
                break;
            }
        }
        return changes;
    }
} // namespace Engine
