#include "Game/Scenes/Tests/InputRebindTester.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <string_view>
#include <utility>

#include "Engine/Platform/Input.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief この試しの操作の名前（InputActions に登録する名前。保存のファイルの鍵）。
    constexpr std::string_view kOptions = "Options";
    constexpr std::string_view kMenuBack = "MenuBack";
    constexpr std::string_view kJump = "Jump";
    constexpr std::string_view kInteract = "Interact";
    constexpr std::string_view kMove = "Move";
    constexpr std::string_view kSwitchView = "SwitchView";

    /// @brief 保存のフォルダ（利用者のフォルダの下。ゲームの input_bindings.json と分ける）。
    constexpr std::wstring_view kSaveFolder = L"InputRebindTest";

    /// @brief 画面に出す札の列の数（主・副・足す札）。
    constexpr std::size_t kColumnCount = 3;

    /// @brief ASCII の文字列を wstring にする（DescribeBinding と操作の名前は ASCII）。
    [[nodiscard]] std::wstring Widen(std::string_view text) { return std::wstring(text.begin(), text.end()); }

    /// @brief 断る理由の文。
    [[nodiscard]] std::wstring_view DescribeRefusal(Engine::InputBindingRefusal refusal) {
        switch (refusal) {
        case Engine::InputBindingRefusal::None:
            return L"なし";
        case Engine::InputBindingRefusal::NotRebindable:
            return L"替えられない物（替えない操作・札が無い・聞いている間・割り当てられない元）";
        case Engine::InputBindingRefusal::Gamepad:
            return L"パッドのボタンは付けない";
        case Engine::InputBindingRefusal::Alt:
            return L"Alt は付けない";
        case Engine::InputBindingRefusal::MouseButton:
            return L"この操作には、マウスのボタンを付けない";
        case Engine::InputBindingRefusal::EscapeReserved:
            return L"Esc は、戻る操作とオプションを開く操作だけに使う";
        case Engine::InputBindingRefusal::UsedByAction:
            return L"ほかの操作が使っている物は、オプションに付けない";
        case Engine::InputBindingRefusal::UsedByOptions:
            return L"オプションを開く操作が使っている物は、ほかの操作に付けない";
        case Engine::InputBindingRefusal::LastBinding:
            return L"最後の 1 本なので、消さない";
        }
        return L"?";
    }

    /// @brief 読み込みの結果の文。
    [[nodiscard]] std::wstring_view DescribeLoadResult(Engine::InputBindingLoadResult result) {
        switch (result) {
        case Engine::InputBindingLoadResult::NoFile:
            return L"ファイルが無いので、既定のまま";
        case Engine::InputBindingLoadResult::Loaded:
            return L"読めた";
        case Engine::InputBindingLoadResult::Repaired:
            return L"読めたが、使えない値を捨てたか既定に戻した（ログの Warn）";
        case Engine::InputBindingLoadResult::UsedDefaults:
            return L"読めないので、全部を既定にした";
        }
        return L"?";
    }
} // namespace

InputRebindTester::InputRebindTester() = default;

InputRebindTester::~InputRebindTester() = default;

void InputRebindTester::Describe([[maybe_unused]] Engine::TypeBuilder<InputRebindTester>& t) {}

void InputRebindTester::OnStart() {
    Setup();
    RefreshText();
}

void InputRebindTester::OnDestroy() {
    // 聞いている途中で Scene が終わっても、前の割り当てに戻す（壊す順はメンバの並びの逆）
    if (m_rebinder) {
        m_rebinder->Cancel();
    }
}

void InputRebindTester::Setup() {
    const Engine::EngineServices& services = GetServices();
    m_actions = std::make_unique<Engine::InputActions>(services.GetInput());
    Engine::InputActions& actions = *m_actions;

    // 試しのゲームの操作（替えてよい物と、替えない戻る操作）
    const Engine::InputActionMapId game = actions.AddMap("RebindTest");
    m_optionsAction = actions.AddAction(game, kOptions, Engine::InputActionKind::Button);
    actions.AddBinding(m_optionsAction, Engine::InputBinding::FromKey(Engine::Key::Escape));
    m_backAction = actions.AddAction(game, kMenuBack, Engine::InputActionKind::Button);
    actions.AddBinding(m_backAction, Engine::InputBinding::FromKey(Engine::Key::Escape));
    m_jumpAction = actions.AddAction(game, kJump, Engine::InputActionKind::Button);
    actions.AddBinding(m_jumpAction, Engine::InputBinding::FromKey(Engine::Key::Space));
    const Engine::InputActionId interact = actions.AddAction(game, kInteract, Engine::InputActionKind::Button);
    actions.AddBinding(interact, Engine::InputBinding::FromKey(Engine::Key::E));
    const Engine::InputActionId move = actions.AddAction(game, kMove, Engine::InputActionKind::Axis2D);
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::W, Engine::InputAxisPart::PositiveY));
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::S, Engine::InputAxisPart::NegativeY));
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::A, Engine::InputAxisPart::NegativeX));
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::D, Engine::InputAxisPart::PositiveX));
    const Engine::InputActionId switchView = actions.AddAction(game, kSwitchView, Engine::InputActionKind::Button);
    actions.AddBinding(switchView, Engine::InputBinding::FromKey(Engine::Key::Tab));

    // 割り当ての画面のキー（替えず、保存せず、重なりの印にも数えない。F5・F9・F11 は見本が使うので避ける）
    const Engine::InputActionMapId panel = actions.AddMap("RebindPanel");
    const auto addPanel = [&](std::string_view name, Engine::Key key) {
        const Engine::InputActionId id = actions.AddAction(panel, name, Engine::InputActionKind::Button);
        actions.AddBinding(id, Engine::InputBinding::FromKey(key));
        return id;
    };
    m_panel.m_up = addPanel("PanelUp", Engine::Key::Up);
    m_panel.m_down = addPanel("PanelDown", Engine::Key::Down);
    m_panel.m_left = addPanel("PanelLeft", Engine::Key::Left);
    m_panel.m_right = addPanel("PanelRight", Engine::Key::Right);
    m_panel.m_listen = addPanel("PanelListen", Engine::Key::Enter);
    m_panel.m_remove = addPanel("PanelRemove", Engine::Key::Delete);
    m_panel.m_reset = addPanel("PanelReset", Engine::Key::F2);
    m_panel.m_save = addPanel("PanelSave", Engine::Key::F3);
    m_panel.m_load = addPanel("PanelLoad", Engine::Key::F4);

    Engine::InputBindingRulesDesc desc;
    desc.m_fixedActions = { std::string(kMenuBack), "PanelUp", "PanelDown", "PanelLeft", "PanelRight", "PanelListen", "PanelRemove", "PanelReset", "PanelSave",
        "PanelLoad" };
    desc.m_keyboardOnlyActions = { std::string(kSwitchView) };
    desc.m_optionsAction = std::string(kOptions);
    desc.m_backAction = std::string(kMenuBack);
    m_rules = std::make_unique<Engine::InputBindingRules>(std::move(desc));

    m_rows = {
        Row{ m_optionsAction, Engine::InputAxisPart::Whole, L"オプションを開く" },
        Row{ m_jumpAction, Engine::InputAxisPart::Whole, L"跳ぶ" },
        Row{ interact, Engine::InputAxisPart::Whole, L"調べる" },
        Row{ move, Engine::InputAxisPart::PositiveY, L"前へ" },
        Row{ move, Engine::InputAxisPart::NegativeY, L"後ろへ" },
        Row{ move, Engine::InputAxisPart::NegativeX, L"左へ" },
        Row{ move, Engine::InputAxisPart::PositiveX, L"右へ" },
        Row{ switchView, Engine::InputAxisPart::Whole, L"視点を替える（キーだけ）" },
        Row{ m_backAction, Engine::InputAxisPart::Whole, L"戻る（Esc に固定。替えられない）" },
    };

    // 保存（ゲームの SaveStore とは別のフォルダ）
    m_saveStore = std::make_unique<Engine::SaveStore>();
    const std::filesystem::path& gameDirectory = services.GetSaveStore().GetDirectory();
    if (!gameDirectory.empty() && m_saveStore->Initialize(gameDirectory / kSaveFolder)) {
        m_store = std::make_unique<Engine::InputBindingStore>(actions, *m_saveStore, *m_rules);
        m_store->CaptureDefaults();
        m_loadResult = m_store->Load();
    }
    else {
        m_message = L"保存のフォルダが無いので、保存と読み込みは使えない";
    }
    m_rebinder = std::make_unique<Engine::InputRebinder>(actions, *m_rules);
}

std::size_t InputRebindTester::GetSelectedSlot() const {
    const Row& row = m_rows[m_selectedRow];
    const std::size_t slotCount = m_rebinder->GetSlots(row.m_action, row.m_part).size();
    return std::min(m_selectedColumn, slotCount);
}

void InputRebindTester::HandlePanelKeys() {
    const Engine::InputActions& actions = *m_actions;
    if (actions.IsPressed(m_panel.m_up)) {
        m_selectedRow = (m_selectedRow + m_rows.size() - 1) % m_rows.size();
    }
    if (actions.IsPressed(m_panel.m_down)) {
        m_selectedRow = (m_selectedRow + 1) % m_rows.size();
    }
    if (actions.IsPressed(m_panel.m_left)) {
        m_selectedColumn = (m_selectedColumn + kColumnCount - 1) % kColumnCount;
    }
    if (actions.IsPressed(m_panel.m_right)) {
        m_selectedColumn = (m_selectedColumn + 1) % kColumnCount;
    }
    const Row& row = m_rows[m_selectedRow];
    if (actions.IsPressed(m_panel.m_listen)) {
        if (m_rebinder->TryBegin(row.m_action, row.m_part, GetSelectedSlot())) {
            m_message = row.m_action == m_optionsAction ? L"キーを押す（この行は Esc も割り当てる。マウスのボタンでやめる）" : L"キーを押す（Esc でやめる）";
        }
        else {
            m_message = L"聞き始められない（替えない操作か、札の番号が使えない）";
        }
    }
    if (actions.IsPressed(m_panel.m_remove)) {
        const std::size_t slot = GetSelectedSlot();
        const Engine::InputBindingRefusal refusal = m_rebinder->TryRemove(row.m_action, row.m_part, slot);
        m_message = refusal == Engine::InputBindingRefusal::None ? std::wstring(L"消した") : std::format(L"消さない: {}", DescribeRefusal(refusal));
    }
    if (actions.IsPressed(m_panel.m_reset)) {
        if (m_store) {
            m_store->ResetToDefaults();
            m_message = L"既定に戻した（まだ保存していない）";
        }
    }
    if (actions.IsPressed(m_panel.m_save)) {
        if (m_store) {
            m_message = m_store->TrySave() ? L"保存した" : L"保存できない（ログの Error）";
        }
    }
    if (actions.IsPressed(m_panel.m_load)) {
        if (m_store) {
            m_loadResult = m_store->Load();
            m_message = L"読み直した（保存していない割り当ては消えた）";
        }
    }
}

void InputRebindTester::Update([[maybe_unused]] float deltaTime) {
    if (!m_actions || !m_rebinder) {
        return;
    }
    m_actions->Update();
    if (const std::optional<Engine::InputRebindResult> result = m_rebinder->Update()) {
        switch (result->m_kind) {
        case Engine::InputRebindResult::Kind::Accepted:
            m_message = L"受けた（割り当てた）";
            break;
        case Engine::InputRebindResult::Kind::Cancelled:
            m_message = L"やめた（前の割り当てのまま）";
            break;
        case Engine::InputRebindResult::Kind::Refused:
            m_message = std::format(L"断った: {}", DescribeRefusal(result->m_refusal));
            break;
        }
    }
    else if (!m_rebinder->IsListening()) {
        // 聞いている間は、全部の操作が押していない（InputActions の決まり）
        if (m_actions->IsPressed(m_optionsAction)) {
            ++m_optionsCount;
        }
        if (m_actions->IsPressed(m_backAction)) {
            ++m_backCount;
        }
        if (m_actions->IsPressed(m_jumpAction)) {
            ++m_jumpCount;
        }
        HandlePanelKeys();
    }
    RefreshText();
}

void InputRebindTester::RefreshText() {
    TestSceneHelp* help = GetGameObject().FindComponent<TestSceneHelp>();
    if (help == nullptr) {
        return;
    }
    std::wstring text = L"InputRebindTestScene（キーの割り当ての Engine の手順。▷ の間だけ動く。Game の窓を押してから操作）\n";
    text += L"↑↓: 行　←→: 札（主・副・足す）　Enter: 聞く　Delete: 消す　F2: 既定に戻す　F3: 保存　F4: 読み直す\n";
    if (!m_actions || !m_rules || !m_rebinder) {
        text += L"（▷ を押すと始まる）";
        help->SetText(std::move(text));
        return;
    }
    const Engine::InputActions& actions = *m_actions;
    for (std::size_t r = 0; r < m_rows.size(); ++r) {
        const Row& row = m_rows[r];
        const bool isSelectedRow = r == m_selectedRow;
        text += isSelectedRow ? L"> " : L"   ";
        text += row.m_label;
        text += L": ";
        const std::vector<std::size_t> slots = m_rebinder->GetSlots(row.m_action, row.m_part);
        bool hasOverlap = false;
        for (std::size_t column = 0; column < kColumnCount; ++column) {
            const bool isSelected = isSelectedRow && column == m_selectedColumn;
            text += isSelected ? L"[" : L" ";
            if (column < slots.size()) {
                const std::size_t index = slots[column];
                const bool isListeningHere = m_rebinder->IsListening() && isSelected;
                text += isListeningHere ? std::wstring(L"...") : Widen(Engine::DescribeBinding(actions.GetBinding(row.m_action, index)));
                hasOverlap = hasOverlap || m_rules->HasOverlap(actions, row.m_action, index);
            }
            else {
                text += column == slots.size() ? L"+" : L"-";
            }
            text += isSelected ? L"]" : L" ";
        }
        if (hasOverlap) {
            text += L"　※重なり";
        }
        text += L"\n";
    }
    text += std::format(L"押した数: オプション {}　戻る {}　跳ぶ {}　オプションの守り: {}\n", m_optionsCount, m_backCount, m_jumpCount,
        m_rules->IsOptionsValid(actions) ? L"使える" : L"使えない");
    if (m_loadResult) {
        text += std::format(L"読み込み: {}\n", DescribeLoadResult(*m_loadResult));
    }
    if (m_saveStore && m_saveStore->IsInitialized()) {
        text += std::format(L"保存先: {}\n", (m_saveStore->GetDirectory() / L"input_bindings.json").wstring());
    }
    if (!m_message.empty()) {
        text += std::format(L"結果: {}", m_message);
    }
    help->SetText(std::move(text));
}

ENGINE_REGISTER_COMPONENT(InputRebindTester, "Game");
