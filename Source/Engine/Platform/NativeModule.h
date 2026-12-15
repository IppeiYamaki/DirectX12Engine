#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace Engine {
    /// @brief 読み込んだ DLL 1 つ（Windows の HMODULE を出さない形。エンジン化の E4 ②）。
    /// @note  持ち手は外さない（FreeLibrary を呼ぶ口は無い。Game の DLL は、差し替えた後も終わるまで読んだままにする。ADR-0009）。
    struct NativeModule final {
        const void* m_base = nullptr; ///< DLL の頭の番地（Windows の HMODULE と同じ値）
    };

    /// @brief DLL を読む。
    /// @return 読めなければ std::nullopt（outError に理由。Windows の誤りの番号を含む英語の文）
    [[nodiscard]] std::optional<NativeModule> LoadNativeModule(const std::filesystem::path& path, std::string& outError);

    /// @brief DLL が出す関数を名前で引く（無ければ nullptr）。
    [[nodiscard]] void* FindNativeModuleFunction(NativeModule module, const char* name);

    /// @brief 番地を含む DLL か exe の頭の番地（どのモジュールにも無ければ nullptr。型の登録の関数が、どの DLL の物かを見るのに使う）。
    [[nodiscard]] const void* FindNativeModuleBaseOf(const void* address);

    /// @brief 今のプロセスの番号（写しの名前を、同時に動くほかのプロセスと重ねないため）。
    [[nodiscard]] unsigned long GetCurrentProcessNumber();
} // namespace Engine
