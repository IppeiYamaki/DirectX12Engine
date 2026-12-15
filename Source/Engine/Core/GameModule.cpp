#include "Engine/Core/GameModule.h"

#include <chrono>
#include <format>
#include <system_error>
#include <utility>

#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    namespace {
        /// 写しを置くフォルダ（exe の隣）
        constexpr wchar_t kCopyFolderName[] = L"GameModules";

        /// @brief 掴まれていない古い写しを消す（消せない物は、ほかのプロセスかデバッガーが使っているので残す）。
        void RemoveOldCopies(const std::filesystem::path& folder) {
            std::error_code error;
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, error)) {
                const std::wstring name = entry.path().filename().wstring();
                if (name.starts_with(L"Game_") && (entry.path().extension() == L".dll")) {
                    std::error_code removeError;
                    std::filesystem::remove(entry.path(), removeError);
                }
            }
        }

        /// @brief Game.dll より前に書かれた古い PDB（Game_<時刻>.pdb。リンクのたびに名前が変わる。Directory.Build.targets）を消す。
        ///        今の Game.dll の PDB は Game.dll と同じ時に書かれるので、Game.dll より 1 分以上古い物だけを消す。
        void RemoveOldPdbs(const std::filesystem::path& libraryPath) {
            std::error_code error;
            const std::filesystem::file_time_type libraryTime = std::filesystem::last_write_time(libraryPath, error);
            if (error) {
                return;
            }
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(libraryPath.parent_path(), error)) {
                const std::wstring name = entry.path().filename().wstring();
                if (!name.starts_with(L"Game_") || entry.path().extension() != L".pdb") {
                    continue;
                }
                std::error_code timeError;
                const std::filesystem::file_time_type time = entry.last_write_time(timeError);
                if (!timeError && time + std::chrono::minutes(1) < libraryTime) {
                    std::error_code removeError;
                    std::filesystem::remove(entry.path(), removeError);
                }
            }
        }
    } // namespace

    GameModule GameModule::CreateLinked(CreateGameFunction create, DestroyGameFunction destroy) {
        GameModule module;
        module.m_current = Entry{ NativeModule{}, create, destroy, "linked" };
        return module;
    }

    std::optional<GameModule> GameModule::CreateFromLibrary(const std::filesystem::path& libraryPath) {
        GameModule module;
        module.m_libraryPath = libraryPath;
        const std::filesystem::path folder = libraryPath.parent_path() / kCopyFolderName;
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        RemoveOldCopies(folder);
        RemoveOldPdbs(libraryPath);
        const void* loadedBase = nullptr;
        std::string loadError;
        std::optional<Entry> entry = module.LoadCopy(loadedBase, loadError);
        if (!entry.has_value()) {
            ENGINE_LOG_ERROR(std::format("failed: Could not load the game module {} ({}).", PathToUtf8(libraryPath), loadError));
            return std::nullopt;
        }
        module.m_current = std::move(*entry);
        return module;
    }

    GameModule::GameModule(GameModule&& other) noexcept
        : m_libraryPath(std::move(other.m_libraryPath)), m_copyCount(other.m_copyCount), m_current(std::move(other.m_current)), m_previous(std::move(other.m_previous)),
          m_game(std::exchange(other.m_game, nullptr)), m_gameDestroy(std::exchange(other.m_gameDestroy, nullptr)) {}

    GameModule& GameModule::operator=(GameModule&& other) noexcept {
        if (this != &other) {
            DestroyGame();
            m_libraryPath = std::move(other.m_libraryPath);
            m_copyCount = other.m_copyCount;
            m_current = std::move(other.m_current);
            m_previous = std::move(other.m_previous);
            m_game = std::exchange(other.m_game, nullptr);
            m_gameDestroy = std::exchange(other.m_gameDestroy, nullptr);
        }
        return *this;
    }

    GameModule::~GameModule() { DestroyGame(); }

    IGame* GameModule::CreateGame() {
        DestroyGame();
        if (m_current.m_create == nullptr) {
            return nullptr;
        }
        m_game = m_current.m_create();
        m_gameDestroy = m_game != nullptr ? m_current.m_destroy : nullptr;
        return m_game;
    }

    void GameModule::DestroyGame() {
        if (m_game != nullptr && m_gameDestroy != nullptr) {
            m_gameDestroy(m_game);
        }
        m_game = nullptr;
        m_gameDestroy = nullptr;
    }

    GameModule::SwitchResult GameModule::SwitchToNewCopy() {
        SwitchResult result;
        if (!CanSwitch()) {
            result.m_error = "the game module is linked statically";
            return result;
        }
        std::optional<Entry> entry = LoadCopy(result.m_loadedBase, result.m_error);
        if (!entry.has_value()) {
            return result;
        }
        m_previous = std::move(m_current);
        m_current = std::move(*entry);
        result.m_isSwitched = true;
        return result;
    }

    bool GameModule::RevertToPrevious() {
        if (!m_previous.has_value()) {
            return false;
        }
        m_current = std::move(*m_previous);
        m_previous.reset();
        return true;
    }

    std::optional<GameModule::Entry> GameModule::LoadCopy(const void*& outLoadedBase, std::string& outError) {
        outLoadedBase = nullptr;
        ++m_copyCount;
        const std::wstring name = std::format(L"Game_{}_{}.dll", GetCurrentProcessNumber(), m_copyCount);
        const std::filesystem::path copyPath = m_libraryPath.parent_path() / kCopyFolderName / name;
        std::error_code error;
        std::filesystem::copy_file(m_libraryPath, copyPath, std::filesystem::copy_options::overwrite_existing, error);
        if (error) {
            outError = std::format("could not copy {} to {} (error {})", PathToUtf8(m_libraryPath), PathToUtf8(copyPath), error.value());
            return std::nullopt;
        }
        const std::optional<NativeModule> module = LoadNativeModule(copyPath, outError);
        if (!module.has_value()) {
            return std::nullopt;
        }
        outLoadedBase = module->m_base;
        Entry entry;
        entry.m_module = *module;
        entry.m_create = reinterpret_cast<CreateGameFunction>(FindNativeModuleFunction(*module, kCreateGameFunctionName));
        entry.m_destroy = reinterpret_cast<DestroyGameFunction>(FindNativeModuleFunction(*module, kDestroyGameFunctionName));
        entry.m_name = PathToUtf8(name);
        if (entry.m_create == nullptr || entry.m_destroy == nullptr) {
            outError = std::format("{} does not export {} and {}", entry.m_name, kCreateGameFunctionName, kDestroyGameFunctionName);
            return std::nullopt;
        }
        return entry;
    }
} // namespace Engine
