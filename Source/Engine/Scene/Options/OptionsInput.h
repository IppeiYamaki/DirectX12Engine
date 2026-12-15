#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/Options/OptionsTypes.h"

namespace Engine {
    class Input;

    /// @brief オプション画面の中だけの操作の持ち手（RegisterOptionsMenuActions が返す）。
    struct OptionsMenuActions {
        InputActionMapId m_map; ///< 組（開いている間だけ有効にする）
        InputActionId m_up;
        InputActionId m_down;
        InputActionId m_left;
        InputActionId m_right;
        InputActionId m_confirm;
        InputActionId m_back; ///< パッドの B と右ボタン（Esc はゲームの戻る操作を借りる）
        InputActionId m_prevTab;
        InputActionId m_nextTab;
        InputActionId m_prevPage;
        InputActionId m_nextPage;
        InputActionId m_subMenu;
        InputActionId m_filter;
        InputActionId m_gameBack;    ///< ゲームの「画面を戻る」操作（Esc。無効の持ち手なら見ない）
        InputActionId m_gameOptions; ///< ゲームの「オプションを開く」操作（開いている画面では戻る。無効の持ち手なら見ない）

        /// @brief 雛形が登録した操作が全部有効か（ゲームの 2 つは見ない）。
        [[nodiscard]] bool IsValid() const;
    };

    /// @brief 雛形の操作の名前（InputBindingRulesDesc::m_fixedActions に足す。替えない・保存しない）。
    [[nodiscard]] std::span<const std::string_view> GetOptionsMenuFixedActionNames();

    /// @brief オプション画面の中だけの操作の組を登録する（ゲームが IGame::OnInitialize で、ほかの操作と一緒に 1 回呼ぶ。組は無効で返す）。
    /// @param actions     登録する先
    /// @param gameBack    ゲームの「画面を戻る」操作（Esc）
    /// @param gameOptions ゲームの「オプションを開く」操作
    /// @note  既定の割り当て（設計 306 の表）: 上下 = ↑↓・W・S・十字・左スティック、左右 = ←→・A・D・十字・左スティック、決定 = Enter・Space・左ボタン・A、
    ///        戻る = 右ボタン・B（とゲームの 2 つ）、タブ = Q・E・LB・RB、ページ = Z・C・LT・RT、サブメニュー = R・Y、絞り込み = X・パッドの X。
    ///        ホイールは操作にせず、OptionsInput が Input から読む（1 ノッチで 1 行）。名前が使われていれば、InputActions がアサートする。
    [[nodiscard]] OptionsMenuActions RegisterOptionsMenuActions(InputActions& actions, InputActionId gameBack, InputActionId gameOptions);

    /// @brief 押し続けの時間（秒）。
    struct OptionsRepeatTiming {
        float m_firstDelay = 0.4f;  ///< 押してから繰り返しを始めるまで
        float m_interval = 0.08f;   ///< 繰り返しの間
        float m_fastDelay = 1.5f;   ///< 左右をこれだけ押し続けると、1 段を大きくする（OptionsModel::kFastStepScale）
    };

    /// @brief 1 つの命令（OptionsInput::Update が並べる）。
    struct OptionsCommandEvent {
        OptionsCommand m_command = OptionsCommand::None;
        bool m_isFast = false; ///< 左右を長く押している
    };

    /// @brief キー・マウス・パッドの押しを、オプション画面の命令にする（設計 306 の「OptionsInput」）。
    /// @note  毎フレーム Update を 1 回呼ぶ（InputActions::Update の後）。時は呼ぶ側が渡す（時を止めた画面でも動くように、倍率を掛けない時を渡す）。
    ///        上下と左右は、押したフレームに 1 回、押し続けると m_firstDelay の後から m_interval ごとに 1 回。同時に押した向きは、後に押した物だけ繰り返す。
    ///        開いたフレーム（BeginOpen の後の最初の Update）の押しは命令にしない。最後に触った機器は、Input のキー・マウス・パッドを見て決める。
    class OptionsInput final {
    public:
        explicit OptionsInput(OptionsMenuActions actions, OptionsRepeatTiming timing = {});

        /// @brief 開いたときに呼ぶ（押し続けを消し、次の Update の押しを命令にしない）。
        void BeginOpen();
        /// @brief このフレームの命令を outCommands に足す（outCommands は呼ぶ側が空にする）。
        /// @param input        キー・マウス・パッド（最後に触った機器とホイール）
        /// @param actions      操作の値
        /// @param deltaSeconds 前のフレームからの時（秒。倍率を掛けない時）
        void Update(const Input& input, const InputActions& actions, float deltaSeconds, std::vector<OptionsCommandEvent>& outCommands);
        /// @brief 最後に触った機器（下の案内の印に使う。既定はキーボードとマウス）。
        [[nodiscard]] OptionsDevice GetLastDevice() const { return m_lastDevice; }
        [[nodiscard]] const OptionsMenuActions& GetActions() const { return m_actions; }
        [[nodiscard]] const OptionsRepeatTiming& GetTiming() const { return m_timing; }

    private:
        /// @brief 押し続けの向き 1 つ。
        struct Repeat {
            OptionsCommand m_command = OptionsCommand::None;
            InputActionId m_action;
            float m_heldSeconds = 0.0f; ///< 押している時
            float m_nextSeconds = 0.0f; ///< 次に繰り返す時（押している時で）
            std::size_t m_order = 0;    ///< 押した順（大きいほど後）
        };

        void UpdateLastDevice(const Input& input);

        OptionsMenuActions m_actions;
        OptionsRepeatTiming m_timing;
        std::array<Repeat, 4> m_repeats; ///< 上・下・左・右
        std::size_t m_pressCounter = 0;
        bool m_isOpening = false;
        OptionsDevice m_lastDevice = OptionsDevice::KeyboardMouse;
    };
} // namespace Engine
