#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Scene/Options/OptionsTypes.h"

namespace Engine {
    class SaveStore;

    /// @brief OptionsValueFile::Load の結果。
    enum class OptionsValueFileLoadResult : std::uint8_t {
        NoFile,       ///< ファイルが無いので、既定のまま
        Loaded,       ///< 読めた（範囲の外を収めた物があっても入る）
        Repaired,     ///< 読めたが、型の違う値を捨てた（次の保存で本体を .broken に退かす）
        UsedDefaults, ///< 読めないか版が違うので、全部を既定にした（次の保存で本体を .broken に退かす）
    };

    /// @brief 値を自分で持たない小さなゲーム用の、オプションの項目の値の保存（設計 306 の「OptionsValueFile」）。
    /// @note  利用者のフォルダの <名前>.json（既定 options.json。SaveStore の包み。format "options"、版 1）。data は { "values": { "<タブ>.<項目>": 数 } }（書いた順）。
    ///        使う順: Bind（項目を OptionsTabDesc::Add に渡す前に。項目の m_get と m_set をこのファイルの値で動く物に置き換える）と Load（どちらが先でもよい）→
    ///        画面を閉じるときに TrySave（AddSaveHandlerTo で保存の関数に足せる）。
    ///        読み: 無い鍵は既定、数でも真偽でもない値は捨てて既定（Warn。Repaired）、範囲の外は項目の決まりで収める（Warn）。知らない鍵は持っておき、次の保存で書き戻す。
    ///        置き換えた m_get と m_set は、この OptionsValueFile を借りるので、項目を持つ画面より長く生かす。値を書く関数は、値を覚えるだけで、何も当てない
    ///        （当てる物があれば、ゲームが Bind の後に m_set を包む）。主のスレッドからだけ使う。
    class OptionsValueFile final {
    public:
        static constexpr std::string_view kDefaultFileName = "options"; ///< ファイルの名前の既定（options.json）
        static constexpr std::string_view kFormat = "options";          ///< 形式の名前
        static constexpr int kVersion = 1;                              ///< 版

        /// @param saveStore 読み書きする所（借用）
        /// @param fileName  ファイルの名前（拡張子なし。SaveStore::IsValidName）
        explicit OptionsValueFile(SaveStore& saveStore, std::string fileName = std::string(kDefaultFileName));
        OptionsValueFile(const OptionsValueFile&) = delete;
        OptionsValueFile& operator=(const OptionsValueFile&) = delete;

        /// @brief ファイルを読む（前に読んだ値と、Bind した項目の今の値は、ファイルの値で置き換わる。ファイルに無い鍵はそのまま）。
        OptionsValueFileLoadResult Load();
        /// @brief 項目（と組の子）を、このファイルの値で動くようにする（値を持つ種類だけ。鍵は "<tabId>.<m_id>"）。
        ///        読んだ値があれば項目の決まりで収めて使い、無ければ項目の既定の値にする。同じ鍵を 2 回 Bind すると、後の項目の範囲で収める。
        void Bind(std::string_view tabId, OptionsItemDesc& item);
        /// @brief 今の値を書く。
        /// @return 書けたら true（書けなければ SaveStore が Error を出す）
        bool TrySave();
        /// @brief 閉じるときに TrySave を呼ぶ関数を、登録に足す。
        void AddSaveHandlerTo(OptionsMenuDesc& desc);
        /// @brief 鍵の今の値（無ければ std::nullopt）。
        [[nodiscard]] std::optional<float> Find(std::string_view key) const;

    private:
        /// @brief 1 つの値。
        struct Entry {
            std::string m_key;
            float m_value = 0.0f;
            std::optional<OptionsValueRange> m_range; ///< Bind した項目の収め方（知らない鍵は無し）
        };

        [[nodiscard]] std::size_t FindOrAdd(std::string_view key);
        void BindOne(std::string_view tabId, OptionsItemDesc& item);

        SaveStore* m_saveStore = nullptr; ///< 借用
        std::string m_fileName;
        std::vector<Entry> m_entries; ///< 書く順（読んだ順の後に、Bind で増えた順）
    };
} // namespace Engine
