#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Engine/Platform/InputActions.h"
#include "Engine/Platform/InputBindingRules.h"
#include "Engine/Platform/InputBindingStore.h"
#include "Engine/Platform/InputRebinder.h"
#include "Engine/Platform/SaveStore.h"
#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

/// @brief InputRebindTestScene の、キーの割り当ての最小の画面（Engine の InputBindingRules・InputBindingStore・InputRebinder を窓で確かめる。
///        「Esc でオプション」の 1 回目の X2）。字だけで、同じ GameObject の TestSceneHelp の文を毎フレーム書き替える。
/// @note  ゲームの割り当て（Application の InputActions）は使わず、自分の InputActions と SaveStore（利用者のフォルダの下の InputRebindTest/）を持つ。
///        そのため、見本の操作と input_bindings.json は変わらない。動くのは再生の間だけ（Update）。
///        壊す順は、InputRebinder → InputBindingStore → InputBindingRules → InputActions → SaveStore（メンバの並びの逆）。
class InputRebindTester final : public Engine::Component {
public:
    InputRebindTester();
    ~InputRebindTester() override;
    InputRebindTester(const InputRebindTester&) = delete;
    InputRebindTester& operator=(const InputRebindTester&) = delete;

    /// @brief 欄の表（欄は無い。登録だけ。FW12-ARC-008）。
    static void Describe(Engine::TypeBuilder<InputRebindTester>& t);

    void OnStart() override;
    void Update(float deltaTime) override;
    void OnDestroy() override;

private:
    /// @brief 画面の 1 行（操作と向き）。
    struct Row final {
        Engine::InputActionId m_action;
        Engine::InputAxisPart m_part = Engine::InputAxisPart::Whole;
        std::wstring m_label;
    };

    /// @brief 割り当ての画面で使う、替えない操作。
    struct PanelActions final {
        Engine::InputActionId m_up;
        Engine::InputActionId m_down;
        Engine::InputActionId m_left;
        Engine::InputActionId m_right;
        Engine::InputActionId m_listen;
        Engine::InputActionId m_remove;
        Engine::InputActionId m_reset;
        Engine::InputActionId m_save;
        Engine::InputActionId m_load;
    };

    /// @brief 操作の登録、決まり、保存、手順を作る（OnStart で 1 回）。
    void Setup();

    /// @brief 割り当ての画面のキーを読む（聞いていない間だけ）。
    void HandlePanelKeys();

    /// @brief 選んだ札を、InputRebinder に渡す番号にする（無い札なら、札の数 = 足して聞く）。
    [[nodiscard]] std::size_t GetSelectedSlot() const;

    /// @brief TestSceneHelp の文を作り直す。
    void RefreshText();

    std::unique_ptr<Engine::SaveStore> m_saveStore;
    std::unique_ptr<Engine::InputActions> m_actions;
    std::unique_ptr<Engine::InputBindingRules> m_rules;
    std::unique_ptr<Engine::InputBindingStore> m_store;
    std::unique_ptr<Engine::InputRebinder> m_rebinder;

    std::vector<Row> m_rows;
    PanelActions m_panel{};
    Engine::InputActionId m_optionsAction;
    Engine::InputActionId m_backAction;
    Engine::InputActionId m_jumpAction;
    std::size_t m_selectedRow = 0;
    std::size_t m_selectedColumn = 0; ///< 0 が主、1 が副、2 が足す札
    std::optional<Engine::InputBindingLoadResult> m_loadResult;
    std::wstring m_message; ///< 最後の結果（受けた・やめた・断った・保存など）
    int m_optionsCount = 0;
    int m_backCount = 0;
    int m_jumpCount = 0;
};
