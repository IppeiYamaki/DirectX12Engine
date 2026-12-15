#include "Engine/Scene/Options/OptionsInput.h"

#include <cmath>

#include "Engine/Platform/Input.h"
#include "Engine/Platform/InputNames.h"

namespace Engine {
    namespace {
        /// @brief 雛形の操作の名前（RegisterOptionsMenuActions と GetOptionsMenuFixedActionNames が同じ表を使う）。
        constexpr std::string_view kMapName = "OptionsMenu";
        constexpr std::string_view kUp = "OptionsUp";
        constexpr std::string_view kDown = "OptionsDown";
        constexpr std::string_view kLeft = "OptionsLeft";
        constexpr std::string_view kRight = "OptionsRight";
        constexpr std::string_view kConfirm = "OptionsConfirm";
        constexpr std::string_view kBack = "OptionsBack";
        constexpr std::string_view kPrevTab = "OptionsPrevTab";
        constexpr std::string_view kNextTab = "OptionsNextTab";
        constexpr std::string_view kPrevPage = "OptionsPrevPage";
        constexpr std::string_view kNextPage = "OptionsNextPage";
        constexpr std::string_view kSubMenu = "OptionsSubMenu";
        constexpr std::string_view kFilter = "OptionsFilter";
        constexpr std::array<std::string_view, 12> kActionNames = { kUp, kDown, kLeft, kRight, kConfirm, kBack, kPrevTab, kNextTab, kPrevPage, kNextPage, kSubMenu,
            kFilter };

        /// @brief スティックとトリガーを「触った」とみなす倒し方（最後に触った機器）。
        constexpr float kAnalogTouch = 0.5f;

        /// @brief Button の操作を 1 つ足し、割り当てを付ける。
        InputActionId AddButton(InputActions& actions, InputActionMapId map, std::string_view name, std::initializer_list<InputBinding> bindings) {
            const InputActionId id = actions.AddAction(map, name, InputActionKind::Button);
            for (const InputBinding& binding : bindings) {
                actions.AddBinding(id, binding);
            }
            return id;
        }

        /// @brief 操作が有効な持ち手で、このフレームに押されたか。
        [[nodiscard]] bool IsPressed(const InputActions& actions, InputActionId action) { return action.IsValid() && actions.IsPressed(action); }
    } // namespace

    bool OptionsMenuActions::IsValid() const {
        return m_map.IsValid() && m_up.IsValid() && m_down.IsValid() && m_left.IsValid() && m_right.IsValid() && m_confirm.IsValid() && m_back.IsValid() &&
               m_prevTab.IsValid() && m_nextTab.IsValid() && m_prevPage.IsValid() && m_nextPage.IsValid() && m_subMenu.IsValid() && m_filter.IsValid();
    }

    std::span<const std::string_view> GetOptionsMenuFixedActionNames() { return kActionNames; }

    OptionsMenuActions RegisterOptionsMenuActions(InputActions& actions, InputActionId gameBack, InputActionId gameOptions) {
        using enum GamepadButton;
        const auto key = [](Key value) { return InputBinding::FromKey(value); };
        const auto pad = [](GamepadButton value) { return InputBinding::FromGamepadButton(value); };
        const auto stick = [](InputAxisPart part) { return InputBinding::FromGamepadStick(GamepadSide::Left, part); };
        OptionsMenuActions result;
        result.m_map = actions.AddMap(kMapName);
        const InputActionMapId map = result.m_map;
        result.m_up = AddButton(actions, map, kUp, { key(Key::Up), key(Key::W), pad(DPadUp), stick(InputAxisPart::PositiveY) });
        result.m_down = AddButton(actions, map, kDown, { key(Key::Down), key(Key::S), pad(DPadDown), stick(InputAxisPart::NegativeY) });
        result.m_left = AddButton(actions, map, kLeft, { key(Key::Left), key(Key::A), pad(DPadLeft), stick(InputAxisPart::NegativeX) });
        result.m_right = AddButton(actions, map, kRight, { key(Key::Right), key(Key::D), pad(DPadRight), stick(InputAxisPart::PositiveX) });
        result.m_confirm = AddButton(actions, map, kConfirm, { key(Key::Enter), key(Key::Space), InputBinding::FromMouseButton(MouseButton::Left), pad(GamepadButton::A) });
        result.m_back = AddButton(actions, map, kBack, { InputBinding::FromMouseButton(MouseButton::Right), pad(GamepadButton::B) });
        result.m_prevTab = AddButton(actions, map, kPrevTab, { key(Key::Q), pad(LeftShoulder) });
        result.m_nextTab = AddButton(actions, map, kNextTab, { key(Key::E), pad(RightShoulder) });
        result.m_prevPage = AddButton(actions, map, kPrevPage, { key(Key::Z), InputBinding::FromGamepadTrigger(GamepadSide::Left) });
        result.m_nextPage = AddButton(actions, map, kNextPage, { key(Key::C), InputBinding::FromGamepadTrigger(GamepadSide::Right) });
        result.m_subMenu = AddButton(actions, map, kSubMenu, { key(Key::R), pad(GamepadButton::Y) });
        result.m_filter = AddButton(actions, map, kFilter, { key(Key::X), pad(GamepadButton::X) });
        result.m_gameBack = gameBack;
        result.m_gameOptions = gameOptions;
        actions.SetMapEnabled(map, false);
        return result;
    }

    OptionsInput::OptionsInput(OptionsMenuActions actions, OptionsRepeatTiming timing) : m_actions(actions), m_timing(timing) {
        m_repeats[0].m_command = OptionsCommand::Up;
        m_repeats[0].m_action = m_actions.m_up;
        m_repeats[1].m_command = OptionsCommand::Down;
        m_repeats[1].m_action = m_actions.m_down;
        m_repeats[2].m_command = OptionsCommand::Left;
        m_repeats[2].m_action = m_actions.m_left;
        m_repeats[3].m_command = OptionsCommand::Right;
        m_repeats[3].m_action = m_actions.m_right;
    }

    void OptionsInput::BeginOpen() {
        for (Repeat& repeat : m_repeats) {
            repeat.m_heldSeconds = 0.0f;
            repeat.m_nextSeconds = 0.0f;
            repeat.m_order = 0;
        }
        m_isOpening = true;
    }

    void OptionsInput::UpdateLastDevice(const Input& input) {
        bool isGamepad = false;
        for (std::size_t index = 0; index < Input::kGamepadCount && !isGamepad; ++index) {
            if (!input.IsGamepadConnected(index)) {
                continue;
            }
            for (const GamepadButton button : GetAllGamepadButtons()) {
                if (input.IsGamepadButtonPressed(index, button)) {
                    isGamepad = true;
                    break;
                }
            }
            isGamepad = isGamepad || input.GetGamepadLeftStick(index).Length() >= kAnalogTouch || input.GetGamepadRightStick(index).Length() >= kAnalogTouch ||
                        input.GetGamepadLeftTrigger(index) >= kAnalogTouch || input.GetGamepadRightTrigger(index) >= kAnalogTouch;
        }
        if (isGamepad) {
            m_lastDevice = OptionsDevice::Gamepad;
            return;
        }
        bool isKeyboardMouse = input.GetMouseWheel() != 0.0f || input.GetMouseDelta().LengthSquared() > 0.0f;
        for (const MouseButton button : GetAllMouseButtons()) {
            isKeyboardMouse = isKeyboardMouse || input.IsMousePressed(button);
        }
        if (!isKeyboardMouse) {
            for (const Key key : GetAllKeys()) {
                if (input.IsKeyPressed(key)) {
                    isKeyboardMouse = true;
                    break;
                }
            }
        }
        if (isKeyboardMouse) {
            m_lastDevice = OptionsDevice::KeyboardMouse;
        }
    }

    void OptionsInput::Update(const Input& input, const InputActions& actions, float deltaSeconds, std::vector<OptionsCommandEvent>& outCommands) {
        UpdateLastDevice(input);
        const float delta = std::isfinite(deltaSeconds) && deltaSeconds > 0.0f ? deltaSeconds : 0.0f;
        // 押し続け（押したフレームに 1 回、m_firstDelay の後から m_interval ごと）。後に押した向きだけ繰り返す
        std::size_t latest = m_repeats.size();
        for (std::size_t index = 0; index < m_repeats.size(); ++index) {
            Repeat& repeat = m_repeats[index];
            if (!repeat.m_action.IsValid() || !actions.IsDown(repeat.m_action)) {
                repeat.m_heldSeconds = 0.0f;
                repeat.m_order = 0;
                continue;
            }
            if (actions.IsPressed(repeat.m_action) || repeat.m_order == 0) {
                repeat.m_heldSeconds = 0.0f;
                repeat.m_nextSeconds = m_timing.m_firstDelay;
                repeat.m_order = ++m_pressCounter;
                if (!m_isOpening && actions.IsPressed(repeat.m_action)) {
                    outCommands.push_back({ repeat.m_command, false });
                }
            }
            else {
                repeat.m_heldSeconds += delta;
            }
            if (latest == m_repeats.size() || repeat.m_order > m_repeats[latest].m_order) {
                latest = index;
            }
        }
        if (latest < m_repeats.size() && !m_isOpening) {
            Repeat& repeat = m_repeats[latest];
            const bool isHorizontal = repeat.m_command == OptionsCommand::Left || repeat.m_command == OptionsCommand::Right;
            const bool isFast = isHorizontal && repeat.m_heldSeconds >= m_timing.m_fastDelay;
            const float interval = m_timing.m_interval > 0.0f ? m_timing.m_interval : 0.0f;
            // 1 フレームに何回も越えたときも 1 回だけ出す（重いフレームの後に、カーソルが飛ばないように）
            if (repeat.m_heldSeconds >= repeat.m_nextSeconds && repeat.m_heldSeconds > 0.0f) {
                outCommands.push_back({ repeat.m_command, isFast });
                repeat.m_nextSeconds = interval > 0.0f ? repeat.m_nextSeconds + std::ceil((repeat.m_heldSeconds - repeat.m_nextSeconds + 1.0e-6f) / interval) * interval
                                                       : repeat.m_heldSeconds;
            }
        }
        if (m_isOpening) {
            m_isOpening = false;
            return;
        }
        // ホイール（1 ノッチで 1 行。奥へ回すと上）
        const float wheel = input.GetMouseWheel();
        if (std::isfinite(wheel) && wheel != 0.0f) {
            const int notches = static_cast<int>(std::lround(wheel));
            for (int count = 0; count < std::abs(notches); ++count) {
                outCommands.push_back({ notches > 0 ? OptionsCommand::Up : OptionsCommand::Down, false });
            }
        }
        // 押したフレームに 1 回の命令
        const auto pushIfPressed = [&](InputActionId action, OptionsCommand command) {
            if (IsPressed(actions, action)) {
                outCommands.push_back({ command, false });
            }
        };
        pushIfPressed(m_actions.m_confirm, OptionsCommand::Confirm);
        if (IsPressed(actions, m_actions.m_back) || IsPressed(actions, m_actions.m_gameBack) || IsPressed(actions, m_actions.m_gameOptions)) {
            outCommands.push_back({ OptionsCommand::Back, false });
        }
        pushIfPressed(m_actions.m_prevTab, OptionsCommand::PrevTab);
        pushIfPressed(m_actions.m_nextTab, OptionsCommand::NextTab);
        pushIfPressed(m_actions.m_prevPage, OptionsCommand::PrevPage);
        pushIfPressed(m_actions.m_nextPage, OptionsCommand::NextPage);
        pushIfPressed(m_actions.m_subMenu, OptionsCommand::SubMenu);
        pushIfPressed(m_actions.m_filter, OptionsCommand::Filter);
    }
} // namespace Engine
