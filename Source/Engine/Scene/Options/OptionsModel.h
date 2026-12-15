#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Scene/Options/OptionsTypes.h"

namespace Engine {
    /// @brief 左の欄の 1 行（見える項目と字下げの深さ）。
    struct OptionsRow {
        std::size_t m_node = 0;    ///< タブの中の項目の番号（OptionsModel::GetItem に渡す）
        std::uint32_t m_depth = 0; ///< 組の中の深さ（一番上が 0）
    };

    /// @brief カーソルがどこにあるか。
    enum class OptionsFocus : std::uint8_t {
        List,    ///< 左の行
        Choices, ///< 右の欄の選択肢の箱
    };

    /// @brief 命令で何が起きたか（絵が描き直す所と、呼ぶ側がする事を決める）。
    enum class OptionsEffectKind : std::uint8_t {
        None,             ///< 何も替わらない
        CursorMoved,      ///< 同じページの中でカーソルが動いた（右の箱のカーソル、割り当ての札も）
        PageChanged,      ///< ページが替わった
        TabChanged,       ///< タブが替わった
        FocusChanged,     ///< 左の行と右の箱の間でカーソルが移った
        ValueChanged,     ///< 値が替わった（書く関数を呼んだ。ほかの行の値・使えるか・見えるかも替わることがある）
        GroupToggled,     ///< 組を開け閉めした（行が並び直った）
        FilterChanged,    ///< 絞り込みが替わった（行が並び直った）
        ActionRun,        ///< Action の関数を呼んだ
        ConfirmRequested, ///< Action の前に確かめの窓を出す（はいなら RunConfirmedAction を呼ぶ）
        BindingRequested, ///< 割り当ての札を聞き始める（m_node の行の GetBindingSlot の札）
        SubMenuRequested, ///< サブメニューを開く
        CloseRequested,   ///< 画面を閉じる
    };

    /// @brief 命令の結果。
    struct OptionsEffect {
        static constexpr std::size_t kNoNode = std::numeric_limits<std::size_t>::max();
        OptionsEffectKind m_kind = OptionsEffectKind::None;
        std::size_t m_node = kNoNode; ///< 関わった項目（無ければ kNoNode）
    };

    /// @brief オプション画面の中身（設計 306 の「OptionsModel」）。タブ・行・ページ・カーソル・絞り込み・組の開け閉めと、命令を受けて値を替える手順。
    /// @note  描画と入力に触れない（Tests12 で窓なしに試す）。値はゲームが持ち、項目の m_get と m_set を呼ぶだけ。主のスレッドからだけ使う。
    ///        行の決め方: 絞り込みに合い（Any の項目と組はいつも合う）、m_isVisible が true で、親の組が全部開いている項目を、木の順に並べる。
    ///        ページ分け: 行を 1 ページの行の数で上から分ける。開いた組の頭の行（すぐ下に子の行がある物）は、ページの最後の行にしない（次のページへ送る）。
    ///        カーソル: 上下でページの端を越えると、次・前のページへ移る。タブの最初と最後の行では止まる。使えない行と情報の行にも止まる。
    ///        タブを替えて戻ると、前の行に戻る。行が並び直ったときは、同じ項目（隠れたなら、見えている一番近い親か、前と同じ番号の行）に置く。
    ///        品質の組: 選択肢を選ぶと、その選択肢の表の値を同じタブの項目に書く。値が替わったあとに、表とずれた組の項目には「カスタム」を書く。
    class OptionsModel final {
    public:
        static constexpr std::size_t kNoNode = OptionsEffect::kNoNode;
        static constexpr std::size_t kDefaultRowsPerPage = 13; ///< 1 ページの行の数の既定

        /// @param desc        登録（タブが 1 つも無ければアサートする。空の画面になる）
        /// @param rowsPerPage 1 ページの行の数（1 以上。0 ならアサートして 1）
        explicit OptionsModel(OptionsMenuDesc desc, std::size_t rowsPerPage = kDefaultRowsPerPage);

        // ---- タブ ----
        [[nodiscard]] std::size_t GetTabCount() const { return m_tabs.size(); }
        [[nodiscard]] std::size_t GetTabIndex() const { return m_tabIndex; }
        [[nodiscard]] const std::string& GetTabId(std::size_t tab) const;
        [[nodiscard]] const std::wstring& GetTabLabel(std::size_t tab) const;
        /// @brief タブを名前で選ぶ（無い名前なら false で替えない）。カーソルは左の行へ戻る。
        bool SelectTab(std::string_view id);
        /// @brief タブを番号で選ぶ（範囲の外は替えない）。
        void SelectTabIndex(std::size_t tab);

        // ---- 開いた場所・絞り込み・行の数 ----
        void SetContext(OptionsContext context);
        [[nodiscard]] OptionsContext GetContext() const { return m_context; }
        void SetFilter(OptionsFilter filter);
        [[nodiscard]] OptionsFilter GetFilter() const { return m_filter; }
        void SetRowsPerPage(std::size_t rowsPerPage);
        [[nodiscard]] std::size_t GetRowsPerPage() const { return m_rowsPerPage; }
        /// @brief 全部の項目の見せるか・使えるかを読み直し、行を並べ直す（開いたときと、ゲームが値を外から替えたときに呼ぶ）。品質の組も合わせる。
        void Refresh();

        // ---- 行とページ（今のタブ） ----
        /// @brief 見える行の全部（タブの中）。
        [[nodiscard]] std::span<const OptionsRow> GetRows() const;
        /// @brief 今のページの行。
        [[nodiscard]] std::span<const OptionsRow> GetPageRows() const;
        [[nodiscard]] std::size_t GetPageIndex() const;
        /// @brief ページの数（見える行が無いタブも 1）。
        [[nodiscard]] std::size_t GetPageCount() const;
        /// @brief カーソルの行の、今のページの中の番号（見える行が無ければ kNoNode）。
        [[nodiscard]] std::size_t GetCursorRowInPage() const;
        /// @brief カーソルの項目（見える行が無ければ kNoNode）。
        [[nodiscard]] std::size_t GetCursorNode() const;

        // ---- 項目（今のタブの番号） ----
        [[nodiscard]] std::size_t GetNodeCount() const;
        [[nodiscard]] const OptionsItemDesc& GetItem(std::size_t node) const;
        /// @brief 項目の名前から番号（今のタブ。無ければ kNoNode）。
        [[nodiscard]] std::size_t FindNode(std::string_view id) const;
        [[nodiscard]] bool IsGroupOpen(std::size_t node) const;
        [[nodiscard]] const OptionsEnabledState& GetEnabledState(std::size_t node) const;
        /// @brief 今の値（m_get。値を持たない項目は既定の値）。
        [[nodiscard]] float GetValue(std::size_t node) const;
        /// @brief 選択肢の項目の、見せる選択肢の番号（品質の組が表とずれていれば「カスタム」）。選択肢でなければ 0。
        [[nodiscard]] std::size_t GetDisplayedChoice(std::size_t node) const;
        /// @brief Slider の値の字（m_formatValue か、段が整数なら整数、そうでなければ小数 2 桁）。
        [[nodiscard]] std::wstring FormatValue(std::size_t node) const;
        /// @brief Slider の値の 0〜1 の割合（ゲージの満ち）。
        [[nodiscard]] float GetValueRatio(std::size_t node) const;
        /// @brief 割り当ての行の、選んでいる札（0 が主、1 が副）。
        [[nodiscard]] std::size_t GetBindingSlot(std::size_t node) const;

        // ---- カーソルの場所 ----
        [[nodiscard]] OptionsFocus GetFocus() const { return m_focus; }
        /// @brief 右の箱のカーソル（選択肢の番号。右の箱にいないときも、最後の値）。
        [[nodiscard]] std::size_t GetChoiceCursor() const { return m_choiceCursor; }

        // ---- 操作 ----
        /// @brief 命令を 1 つ受ける。
        /// @param isFast 左右を長く押している（Slider の 1 段を kFastStepScale 倍にする）
        OptionsEffect Apply(OptionsCommand command, bool isFast = false);
        /// @brief マウスで行を指した（今のページの行の番号。範囲の外は何もしない）。右の箱にいれば左の行へ戻る。
        OptionsEffect PointRow(std::size_t rowInPage);
        /// @brief マウスで右の箱を指した（右の箱にカーソルを移す。選択肢でない行か、範囲の外は何もしない）。
        OptionsEffect PointChoice(std::size_t choice);
        /// @brief ページへ移る（範囲の外は何もしない）。カーソルはそのページの同じ番号の行（足りなければ最後の行）。
        OptionsEffect GoToPage(std::size_t page);
        /// @brief 値を置く（ゲージのドラッグなど。Slider は段にそろえて収める。使えない項目と値の無い項目は何もしない）。
        OptionsEffect SetValue(std::size_t node, float value);
        /// @brief 選択肢を選ぶ（右の箱のクリックと決定。品質の組の表も書く）。右の箱にいれば左の行へ戻る。
        OptionsEffect PickChoice(std::size_t node, std::size_t choice);
        /// @brief 確かめの窓で「はい」を押した: カーソルの Action の関数を呼ぶ。
        OptionsEffect RunConfirmedAction();
        /// @brief 今のタブの、既定に戻してよい項目を既定にし、タブの m_resetHandlers を呼ぶ。
        void ResetTab();
        /// @brief 全部のタブを既定に戻す。
        void ResetAll();
        /// @brief 閉じるときの保存の関数を順に呼ぶ。
        void Save() const;

        static constexpr float kFastStepScale = 5.0f; ///< 長押しの Slider の 1 段の倍率

    private:
        /// @brief 項目 1 つ（木を平らにした物。子は親の後に続く）。
        struct Node {
            OptionsItemDesc m_item;               ///< 登録（m_children は空にしてある）
            std::size_t m_parent = kNoNode;       ///< 親の組（無ければ kNoNode）
            std::uint32_t m_depth = 0;            ///< 深さ
            bool m_isOpen = false;                ///< 組が開いているか
            bool m_isVisible = true;              ///< m_isVisible の最後の結果
            OptionsEnabledState m_enabled;        ///< 使えるかの最後の結果
            std::size_t m_bindingSlot = 0;        ///< 割り当ての行の選んでいる札
        };
        /// @brief タブ 1 つ。
        struct Tab {
            std::string m_id;
            std::wstring m_label;
            std::vector<Node> m_nodes;
            std::vector<std::function<void()>> m_resetHandlers;
            std::vector<OptionsRow> m_rows;        ///< 見える行
            std::vector<std::size_t> m_pageStarts; ///< ページの頭の行の番号（1 つ以上）
            std::size_t m_cursorRow = 0;           ///< カーソルの行の番号（m_rows の中）
            std::size_t m_cursorNode = kNoNode;    ///< カーソルの項目（並び直したときに探す）
        };

        void AppendNodes(Tab& tab, std::vector<OptionsItemDesc>& items, std::size_t parent, std::uint32_t depth);
        [[nodiscard]] Tab& CurrentTab() { return m_tabs[m_tabIndex]; }
        [[nodiscard]] const Tab& CurrentTab() const { return m_tabs[m_tabIndex]; }
        [[nodiscard]] bool IsNodeShown(const Tab& tab, std::size_t node) const;
        void RefreshStates(Tab& tab);
        void RebuildRows(Tab& tab);
        void FixPresets(Tab& tab);
        [[nodiscard]] std::size_t FindPage(const Tab& tab, std::size_t row) const;
        [[nodiscard]] std::size_t ComputeDisplayedChoice(const Tab& tab, std::size_t node) const;
        void WriteValue(Tab& tab, std::size_t node, float value, bool shouldApplyPreset);
        /// @brief 値を書いた後の見直し（使えるか・見えるか・品質の組・行）。
        void AfterValueChange(Tab& tab);
        OptionsEffect MoveCursor(int delta);
        OptionsEffect ChangeValue(int direction, bool isFast);
        OptionsEffect Confirm();
        OptionsEffect ApplyInChoices(OptionsCommand command);
        void ResetTab(Tab& tab);

        std::vector<Tab> m_tabs;
        std::vector<std::function<void()>> m_saveHandlers;
        std::size_t m_tabIndex = 0;
        std::size_t m_rowsPerPage = kDefaultRowsPerPage;
        OptionsContext m_context = OptionsContext::InGame;
        OptionsFilter m_filter = OptionsFilter::All;
        OptionsFocus m_focus = OptionsFocus::List;
        std::size_t m_choiceCursor = 0;
    };
} // namespace Engine
