#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Platform/InputActions.h"

namespace Engine {
    /// @brief オプション画面の項目の種類（設計 306 の「OptionsItem」）。
    enum class OptionsItemKind : std::uint8_t {
        Slider,     ///< ゲージ（最小〜最大を段で増減する数）
        Choice,     ///< 選択肢（選択肢の番号。右の欄に選択肢の箱を出す）
        Toggle,     ///< 切り替え（0 か 1）
        KeyBinding, ///< キーの割り当て（主と副の 2 札。聞く・断る・消すは InputRebinder）
        Action,     ///< 押すと開く（ゲームの関数を呼ぶ。確かめの窓を挟むこともある）
        Info,       ///< 情報（値を替えない。右の欄に見出しと値の表）
        Group,      ///< 組（子の行を開け閉めする。自分の値（切り替えか選択肢）を持ってもよい）
    };

    /// @brief 項目がどの機器の物か（行の頭の印と、絞り込みに使う）。
    enum class OptionsDevice : std::uint8_t {
        Any,           ///< どの機器でも（印なし。絞り込みで隠れない）
        KeyboardMouse, ///< キーボードとマウス
        Gamepad,       ///< パッド
    };

    /// @brief 見出しの帯の絞り込み（すべて → キーボードとマウス → パッド の順に回る）。
    enum class OptionsFilter : std::uint8_t {
        All,
        KeyboardMouse,
        Gamepad,
    };

    /// @brief 項目をいつ替えられるか。
    enum class OptionsAvailability : std::uint8_t {
        Anywhere,  ///< どこでも
        TitleOnly, ///< タイトルで開いたときだけ（遊びの中では使えない行にする）
    };

    /// @brief オプション画面をどこで開いたか（OptionsAvailability::TitleOnly の項目の扱いに使う）。
    enum class OptionsContext : std::uint8_t {
        Title,  ///< タイトル
        InGame, ///< 遊びの中
    };

    /// @brief 画面の中の命令（OptionsInput がキー・マウス・パッドの押しから作り、OptionsModel::Apply が受ける）。
    enum class OptionsCommand : std::uint8_t {
        None,
        Up,       ///< カーソルを上へ
        Down,     ///< カーソルを下へ
        Left,     ///< 値を減らす・前の選択肢・前の札
        Right,    ///< 値を増やす・次の選択肢・次の札
        Confirm,  ///< 決定
        Back,     ///< 戻る（右の箱から左の行へ。左の行では閉じる）
        PrevTab,  ///< 前のタブ（端で回る）
        NextTab,  ///< 次のタブ（端で回る）
        PrevPage, ///< 前のページ（端で止まる）
        NextPage, ///< 次のページ（端で止まる）
        SubMenu,  ///< サブメニューを開く
        Filter,   ///< 絞り込みを次へ
    };

    /// @brief 選択肢 1 つ。
    struct OptionsChoice {
        std::wstring m_label;       ///< 名前（左の行の値の欄と、右の箱の名前）
        std::wstring m_description; ///< 説明（右の箱。空なら名前だけの箱）
        /// @brief 品質の組の表（この選択肢を選ぶと、同じタブの項目 m_itemId に m_value を書く。空なら組でない）。
        struct PresetValue {
            std::string m_itemId; ///< 同じタブの項目の m_id
            float m_value = 0.0f; ///< 書く値
        };
        std::vector<PresetValue> m_presetValues;
    };

    /// @brief 項目が今使えるか（使えないときは右の欄に理由を出す）。
    struct OptionsEnabledState {
        bool m_isEnabled = true; ///< 使えるか
        std::wstring m_reason;   ///< 使えない理由（右の欄の注意の行。空なら出さない）
        bool m_isTitleOnly = false; ///< タイトルでだけ替えられる項目を、遊びの中で開いたので使えない（OptionsModel が立てる。絵は理由の代わりに決まった字を出す）
    };

    /// @brief 情報の表の 1 行（Info の項目の右の欄）。
    struct OptionsInfoLine {
        std::wstring m_heading; ///< 見出し
        std::wstring m_value;   ///< 値
    };

    /// @brief ゲームが登録する項目 1 つ（MakeOptions* で作り、OptionsTabDesc::Add で足す）。
    /// @note  値はゲームが持つ（設計 306）。数はどの種類も float で受け渡す（Choice は選択肢の番号、Toggle は 0 か 1）。
    ///        m_get と m_set は、開いたとき・ページを替えたとき・値を替えたときに呼ぶ（毎フレームは呼ばない）。m_set はその場で当てる（すぐ効く）。
    struct OptionsItemDesc {
        OptionsItemKind m_kind = OptionsItemKind::Info;
        std::string m_id;           ///< 英数字と _（タブの中で重ならない。既定に戻すと品質の組と OptionsValueFile の鍵に使う）
        std::wstring m_label;       ///< 名前
        std::wstring m_description; ///< 説明（右の欄）
        std::wstring m_note;        ///< 注意の 1 行（右の欄の色違いの行。空なら出さない）
        OptionsDevice m_device = OptionsDevice::Any;
        OptionsAvailability m_availability = OptionsAvailability::Anywhere;
        bool m_isResettable = true;               ///< 「既定に戻す」で替えるか
        std::function<bool()> m_isVisible;        ///< 見せるか（空なら見せる。まだ効かない項目を隠す）
        std::function<OptionsEnabledState()> m_enabled; ///< 使えるか（空なら使える）

        // 値（Slider・Choice・Toggle と、値を持つ Group）
        std::function<float()> m_get;       ///< 今の値を読む（空なら値を持たない）
        std::function<void(float)> m_set;   ///< 値を書いて当てる
        float m_default = 0.0f;             ///< 既定の値
        float m_min = 0.0f;                 ///< Slider の最小
        float m_max = 1.0f;                 ///< Slider の最大（最小より大きい）
        float m_step = 1.0f;                ///< Slider の 1 段（0 より大きい）
        std::function<std::wstring(float)> m_formatValue; ///< Slider の値の字（空なら、段が整数なら整数、そうでなければ小数 2 桁）
        std::vector<OptionsChoice> m_choices;             ///< Choice と、選択肢の値を持つ Group の選択肢（1 つ以上）
        std::optional<std::size_t> m_customChoice;        ///< 品質の組の「カスタム」の選択肢の番号（組の表とずれたときに見せる）
        std::wstring m_onLabel = L"ON";    ///< Toggle の 1 の名前
        std::wstring m_offLabel = L"OFF";  ///< Toggle の 0 の名前
        std::wstring m_onDescription;      ///< Toggle の 1 の説明（両方空なら右の欄に箱を出さない）
        std::wstring m_offDescription;     ///< Toggle の 0 の説明

        // KeyBinding
        InputActionId m_action;                         ///< 替える操作
        InputAxisPart m_part = InputAxisPart::Whole;    ///< 行の向き（歩くの上下左右など）

        // Action
        std::function<void()> m_onConfirm; ///< 決定で呼ぶ（小画面を開く、推奨の設定を当てるなど）
        std::wstring m_confirmText;        ///< 空でなければ、呼ぶ前に確かめの窓にこの本文を出す

        // Info
        std::function<std::vector<OptionsInfoLine>()> m_info; ///< 右の欄の表（開くたびとカーソルが来たときに呼ぶ）

        // Group
        bool m_isInitiallyOpen = false;          ///< 初めに開いているか
        std::vector<OptionsItemDesc> m_children; ///< 子の項目（組の中の組も可）

        /// @brief 値を持つか（m_get と m_set の両方があるか。KeyBinding・Action・Info は持たない）。
        [[nodiscard]] bool HasValue() const;
        /// @brief 値を持つ Group が、選択肢の値か（m_choices が空でなければ選択肢、空なら切り替え）。
        [[nodiscard]] bool IsChoiceLike() const;
        /// @brief Toggle か、値が切り替えの Group か。
        [[nodiscard]] bool IsToggleLike() const;
    };

    /// @brief 値の収め方（項目の種類と範囲だけを写した物。OptionsValueFile が、項目の関数を持たずに値を収めるのに使う）。
    struct OptionsValueRange {
        OptionsItemKind m_kind = OptionsItemKind::Info;
        float m_min = 0.0f;
        float m_max = 1.0f;
        float m_step = 1.0f;
        std::size_t m_choiceCount = 0; ///< 選択肢の値なら選択肢の数（0 なら選択肢でない）
        bool m_isToggle = false;       ///< 切り替えの値か

        /// @brief 項目から作る。
        [[nodiscard]] static OptionsValueRange FromItem(const OptionsItemDesc& item);
    };
    /// @brief 値を種類の決まりで収める（Slider は最小〜最大に収めて段にそろえる、選択肢は番号に丸めて収める、切り替えは 0.5 以上で 1。有限でなければ Slider は最小、ほかは 0）。
    [[nodiscard]] float NormalizeOptionsValue(const OptionsValueRange& range, float value);

    /// @brief 項目の名前（m_id）として使える文字列か（1〜64 文字の ASCII の英数字と _）。
    [[nodiscard]] bool IsValidOptionsId(std::string_view id);
    /// @brief 項目が使える値か（名前、Slider の範囲と段と既定、選択肢の数と既定と「カスタム」の番号、子の名前の重なり。KeyBinding の操作が有効か）。
    ///        使えない物はアサートせずに false（OptionsTabDesc::Add がアサートする）。
    [[nodiscard]] bool IsValidOptionsItem(const OptionsItemDesc& item);

    /// @brief ゲージの項目を作る。
    [[nodiscard]] OptionsItemDesc MakeOptionsSlider(std::string id, std::wstring label, float min, float max, float step, float defaultValue,
        std::function<float()> get, std::function<void(float)> set);
    /// @brief 選択肢の項目を作る（defaultIndex は選択肢の番号）。
    [[nodiscard]] OptionsItemDesc MakeOptionsChoice(std::string id, std::wstring label, std::vector<OptionsChoice> choices, std::size_t defaultIndex,
        std::function<float()> get, std::function<void(float)> set);
    /// @brief 切り替えの項目を作る。
    [[nodiscard]] OptionsItemDesc MakeOptionsToggle(std::string id, std::wstring label, bool defaultValue, std::function<float()> get, std::function<void(float)> set);
    /// @brief キーの割り当ての行を作る。
    [[nodiscard]] OptionsItemDesc MakeOptionsKeyBinding(std::string id, std::wstring label, InputActionId action, InputAxisPart part = InputAxisPart::Whole);
    /// @brief 押すと開く行を作る。
    [[nodiscard]] OptionsItemDesc MakeOptionsAction(std::string id, std::wstring label, std::function<void()> onConfirm);
    /// @brief 情報の行を作る。
    [[nodiscard]] OptionsItemDesc MakeOptionsInfo(std::string id, std::wstring label, std::function<std::vector<OptionsInfoLine>()> info);
    /// @brief 組を作る（子は戻り値の m_children に足す。値を持たせるときは m_get・m_set・m_default（と選択肢）を置く）。
    [[nodiscard]] OptionsItemDesc MakeOptionsGroup(std::string id, std::wstring label, bool isInitiallyOpen = false);

    /// @brief タブ 1 つ。
    struct OptionsTabDesc {
        std::string m_id;                                 ///< 英数字と _（タブの間で重ならない。OptionsMenu::Open と絵の印の引きに使う）
        std::wstring m_label;                             ///< 名前（タブの札と見出しの帯）
        std::vector<OptionsItemDesc> m_items;             ///< 項目（上から）
        std::vector<std::function<void()>> m_resetHandlers; ///< 「既定に戻す」で項目のほかに呼ぶ（キーの割り当ての既定に戻すなど）

        /// @brief 項目を足す（IsValidOptionsItem が false か、名前がタブの中の物と重なればアサートし、足さない）。
        /// @return 足した項目（足さなければ nullptr）。次の Add で動くので、持ち続けない
        OptionsItemDesc* Add(OptionsItemDesc item);
        /// @brief 名前から項目を探す（組の子も探す。無ければ nullptr）。
        [[nodiscard]] const OptionsItemDesc* Find(std::string_view id) const;
    };

    /// @brief オプション画面 1 つの登録（ゲームが作り、OptionsModel と OptionsMenu に渡す）。
    struct OptionsMenuDesc {
        std::vector<OptionsTabDesc> m_tabs;                ///< タブ（左から。1 つ以上）
        std::vector<std::function<void()>> m_saveHandlers; ///< 閉じるときに順に呼ぶ（settings.json・input_bindings.json・ゲームの設定を書く）

        /// @brief タブを足す（名前が使えないか重なればアサートし、足さない）。
        /// @return 足したタブ（足さなければ nullptr）。次の AddTab で動くので、持ち続けない
        OptionsTabDesc* AddTab(std::string id, std::wstring label);
        /// @brief 閉じるときの保存の関数を足す。
        void AddSaveHandler(std::function<void()> handler);
    };
} // namespace Engine
