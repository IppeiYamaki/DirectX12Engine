#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "Engine/Core/GameEntry.h"
#include "Engine/Platform/NativeModule.h"

namespace Engine {
    class IGame;

    /// @brief Game のモジュール（入口の関数 FW12_CreateGame と FW12_DestroyGame）と、それが作った Game 1 つを持つ（エンジン化の E4 ②。ADR-0009）。
    /// @note  2 つの形がある:
    ///        - 静的にリンクした入口（Release。CreateLinked）: 差し替えられない。
    ///        - Game.dll（Debug と Development。CreateFromLibrary）: Game.dll を exe の隣の GameModules/Game_<プロセスの番号>_<番号>.dll に写してから読む
    ///          （exe が Game.dll そのものを掴むと、VS のビルドが Game.dll を書き替えられないため）。SwitchToNewCopy で、ビルドし直した Game.dll の新しい写しに
    ///          差し替えられる。読んだ DLL は外さない（古い DLL の関数を Engine が後で呼んでも落ちないように）。作るときに、掴まれていない古い写しと古い PDB を消す。
    ///        Application::Run(GameModule&) が使う。主のスレッドからだけ使う。
    class GameModule final {
    public:
        /// @brief 静的にリンクした入口で作る（差し替えない）。
        [[nodiscard]] static GameModule CreateLinked(CreateGameFunction create, DestroyGameFunction destroy);

        /// @brief Game.dll を写して読む。
        /// @param libraryPath Game.dll のパス（exe の隣）
        /// @return 読めなければ std::nullopt（Error のログを出す）
        [[nodiscard]] static std::optional<GameModule> CreateFromLibrary(const std::filesystem::path& libraryPath);

        GameModule(const GameModule&) = delete;
        GameModule& operator=(const GameModule&) = delete;
        GameModule(GameModule&& other) noexcept;
        GameModule& operator=(GameModule&& other) noexcept;
        ~GameModule();

        /// @brief 今の入口で Game を作る（前の Game があれば、先に消す）。
        /// @return 作った Game（作れなければ nullptr）。DestroyGame か、次の CreateGame か、このモジュールが消えるまで有効
        IGame* CreateGame();

        /// @brief 作った Game を、作った入口の FW12_DestroyGame で消す（無ければ何もしない）。
        void DestroyGame();

        [[nodiscard]] IGame* FindGame() const { return m_game; }

        /// @brief 差し替えられる形か（Game.dll の形）。
        [[nodiscard]] bool CanSwitch() const { return !m_libraryPath.empty(); }

        /// @brief 今の入口のモジュールの頭の番地（静的にリンクした形では nullptr）。型の登録の関数が、どの DLL の物かを比べるのに使う。
        [[nodiscard]] const void* GetModuleBase() const { return m_current.m_module.m_base; }

        /// @brief 写した DLL のファイルの名前（ログ用。静的にリンクした形では "linked"）。
        [[nodiscard]] const std::string& GetModuleName() const { return m_current.m_name; }

        /// @brief SwitchToNewCopy の結果。
        struct SwitchResult final {
            bool m_isSwitched = false;          ///< 新しい写しの入口に替わったか
            const void* m_loadedBase = nullptr; ///< 新しい写しを読めたときの頭の番地（入口が無くて替わらなかったときも入る。その DLL の型の登録を外すため）
            std::string m_error;                ///< 替わらなかった理由（英語）
        };

        /// @brief Game.dll の新しい写しを読み、その入口に替える（作った Game が無いときに呼ぶ）。替わらなければ、今の入口のまま。
        [[nodiscard]] SwitchResult SwitchToNewCopy();

        /// @brief 1 つ前の入口に戻す（新しい入口で作った Game が OnInitialize に失敗したとき。作った Game が無いときに呼ぶ）。
        /// @return 戻したら true（前が無ければ false）
        bool RevertToPrevious();

    private:
        struct Entry final {
            NativeModule m_module;
            CreateGameFunction m_create = nullptr;
            DestroyGameFunction m_destroy = nullptr;
            std::string m_name;
        };

        GameModule() = default;

        /// @brief Game.dll を次の名前に写して読み、入口を引く（読めた番地は outLoadedBase に入れる）。
        [[nodiscard]] std::optional<Entry> LoadCopy(const void*& outLoadedBase, std::string& outError);

        std::filesystem::path m_libraryPath; ///< Game.dll（空なら静的にリンクした形）
        std::uint32_t m_copyCount = 0;       ///< 作った写しの数（写しの名前の番号）
        Entry m_current;
        std::optional<Entry> m_previous;     ///< 1 つ前の入口（RevertToPrevious 用）
        IGame* m_game = nullptr;             ///< 作った Game（m_gameDestroy で消す）
        DestroyGameFunction m_gameDestroy = nullptr;
    };
} // namespace Engine
