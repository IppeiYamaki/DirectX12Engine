#include "Engine/Scene/Options/OptionsModel.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

#include "Engine/Utility/Assert.h"

namespace Engine {
    namespace {
        /// @brief 値の比べの幅（品質の組の表と今の値が同じか）。
        constexpr float kValueTolerance = 1.0e-4f;

        /// @brief 項目が絞り込みに合うか（Any の項目と組はいつも合う）。
        [[nodiscard]] bool MatchesFilter(const OptionsItemDesc& item, OptionsFilter filter) {
            if (filter == OptionsFilter::All || item.m_device == OptionsDevice::Any || item.m_kind == OptionsItemKind::Group) {
                return true;
            }
            return (filter == OptionsFilter::KeyboardMouse) == (item.m_device == OptionsDevice::KeyboardMouse);
        }

        /// @brief 選択肢の番号に丸めて収める。
        [[nodiscard]] std::size_t ToChoiceIndex(float value, std::size_t count) {
            if (count == 0 || !std::isfinite(value) || value <= 0.0f) {
                return 0;
            }
            const auto index = static_cast<std::size_t>(std::lround(value));
            return std::min(index, count - 1);
        }

        /// @brief 項目の値を、種類の決まりで収める（NormalizeOptionsValue）。
        [[nodiscard]] float NormalizeValue(const OptionsItemDesc& item, float value) { return NormalizeOptionsValue(OptionsValueRange::FromItem(item), value); }

        /// @brief 段が整数か（値の字を整数で出すか）。
        [[nodiscard]] bool IsIntegerStep(const OptionsItemDesc& item) {
            return std::floor(item.m_step) == item.m_step && std::floor(item.m_min) == item.m_min;
        }

        /// @brief 値の書ける項目か（使えて、値を持つ）。
        [[nodiscard]] bool IsWritable(const OptionsItemDesc& item, const OptionsEnabledState& enabled) { return enabled.m_isEnabled && item.HasValue(); }
    } // namespace

    OptionsModel::OptionsModel(OptionsMenuDesc desc, std::size_t rowsPerPage) {
        if (rowsPerPage == 0) {
            ENGINE_ASSERT(false, "OptionsModel needs at least one row per page.");
            rowsPerPage = 1;
        }
        m_rowsPerPage = rowsPerPage;
        m_saveHandlers = std::move(desc.m_saveHandlers);
        if (desc.m_tabs.empty()) {
            ENGINE_ASSERT(false, "OptionsModel needs at least one tab.");
            desc.m_tabs.emplace_back();
        }
        m_tabs.reserve(desc.m_tabs.size());
        for (OptionsTabDesc& tabDesc : desc.m_tabs) {
            Tab tab;
            tab.m_id = std::move(tabDesc.m_id);
            tab.m_label = std::move(tabDesc.m_label);
            tab.m_resetHandlers = std::move(tabDesc.m_resetHandlers);
            AppendNodes(tab, tabDesc.m_items, kNoNode, 0);
            m_tabs.push_back(std::move(tab));
        }
        Refresh();
    }

    void OptionsModel::AppendNodes(Tab& tab, std::vector<OptionsItemDesc>& items, std::size_t parent, std::uint32_t depth) {
        for (OptionsItemDesc& item : items) {
            std::vector<OptionsItemDesc> children = std::move(item.m_children);
            item.m_children.clear();
            Node node;
            node.m_isOpen = item.m_isInitiallyOpen;
            node.m_item = std::move(item);
            node.m_parent = parent;
            node.m_depth = depth;
            tab.m_nodes.push_back(std::move(node));
            AppendNodes(tab, children, tab.m_nodes.size() - 1, depth + 1);
        }
    }

    const std::string& OptionsModel::GetTabId(std::size_t tab) const {
        ENGINE_ASSERT(tab < m_tabs.size(), "OptionsModel::GetTabId got a tab out of range.");
        return m_tabs[std::min(tab, m_tabs.size() - 1)].m_id;
    }

    const std::wstring& OptionsModel::GetTabLabel(std::size_t tab) const {
        ENGINE_ASSERT(tab < m_tabs.size(), "OptionsModel::GetTabLabel got a tab out of range.");
        return m_tabs[std::min(tab, m_tabs.size() - 1)].m_label;
    }

    bool OptionsModel::SelectTab(std::string_view id) {
        for (std::size_t index = 0; index < m_tabs.size(); ++index) {
            if (m_tabs[index].m_id == id) {
                SelectTabIndex(index);
                return true;
            }
        }
        return false;
    }

    void OptionsModel::SelectTabIndex(std::size_t tab) {
        if (tab >= m_tabs.size()) {
            return;
        }
        m_tabIndex = tab;
        m_focus = OptionsFocus::List;
        RefreshStates(CurrentTab());
        RebuildRows(CurrentTab());
    }

    void OptionsModel::SetContext(OptionsContext context) {
        m_context = context;
        Refresh();
    }

    void OptionsModel::SetFilter(OptionsFilter filter) {
        m_filter = filter;
        for (Tab& tab : m_tabs) {
            RebuildRows(tab);
        }
    }

    void OptionsModel::SetRowsPerPage(std::size_t rowsPerPage) {
        if (rowsPerPage == 0) {
            ENGINE_ASSERT(false, "OptionsModel needs at least one row per page.");
            return;
        }
        m_rowsPerPage = rowsPerPage;
        for (Tab& tab : m_tabs) {
            RebuildRows(tab);
        }
    }

    void OptionsModel::Refresh() {
        for (Tab& tab : m_tabs) {
            RefreshStates(tab);
            FixPresets(tab);
            RebuildRows(tab);
        }
    }

    void OptionsModel::RefreshStates(Tab& tab) {
        for (Node& node : tab.m_nodes) {
            node.m_isVisible = node.m_item.m_isVisible == nullptr || node.m_item.m_isVisible();
            node.m_enabled = node.m_item.m_enabled != nullptr ? node.m_item.m_enabled() : OptionsEnabledState{};
            node.m_enabled.m_isTitleOnly = false;
            if (node.m_item.m_availability == OptionsAvailability::TitleOnly && m_context == OptionsContext::InGame) {
                node.m_enabled.m_isEnabled = false;
                node.m_enabled.m_isTitleOnly = true;
            }
        }
    }

    bool OptionsModel::IsNodeShown(const Tab& tab, std::size_t node) const {
        const Node& self = tab.m_nodes[node];
        if (!self.m_isVisible || !MatchesFilter(self.m_item, m_filter)) {
            return false;
        }
        for (std::size_t parent = self.m_parent; parent != kNoNode; parent = tab.m_nodes[parent].m_parent) {
            const Node& parentNode = tab.m_nodes[parent];
            if (!parentNode.m_isOpen || !parentNode.m_isVisible) {
                return false;
            }
        }
        return true;
    }

    void OptionsModel::RebuildRows(Tab& tab) {
        const std::size_t previousRow = tab.m_cursorRow;
        tab.m_rows.clear();
        for (std::size_t node = 0; node < tab.m_nodes.size(); ++node) {
            if (IsNodeShown(tab, node)) {
                tab.m_rows.push_back({ node, tab.m_nodes[node].m_depth });
            }
        }
        // ページ分け（開いた組の頭の行を、ページの最後の行にしない）
        tab.m_pageStarts.clear();
        std::size_t start = 0;
        do {
            tab.m_pageStarts.push_back(start);
            std::size_t end = std::min(start + m_rowsPerPage, tab.m_rows.size());
            if (end < tab.m_rows.size() && end - start > 1) {
                const OptionsRow& last = tab.m_rows[end - 1];
                const OptionsRow& next = tab.m_rows[end];
                if (tab.m_nodes[last.m_node].m_item.m_kind == OptionsItemKind::Group && next.m_depth > last.m_depth) {
                    --end;
                }
            }
            start = end;
        } while (start < tab.m_rows.size());
        // カーソルの置き直し（同じ項目 → 見えている一番近い親 → 前と同じ番号の行）
        if (tab.m_rows.empty()) {
            tab.m_cursorRow = 0;
            tab.m_cursorNode = kNoNode;
            return;
        }
        for (std::size_t wanted = tab.m_cursorNode; wanted != kNoNode; wanted = tab.m_nodes[wanted].m_parent) {
            const auto found = std::find_if(tab.m_rows.begin(), tab.m_rows.end(), [wanted](const OptionsRow& row) { return row.m_node == wanted; });
            if (found != tab.m_rows.end()) {
                tab.m_cursorRow = static_cast<std::size_t>(found - tab.m_rows.begin());
                tab.m_cursorNode = wanted;
                return;
            }
        }
        tab.m_cursorRow = std::min(previousRow, tab.m_rows.size() - 1);
        tab.m_cursorNode = tab.m_rows[tab.m_cursorRow].m_node;
    }

    std::size_t OptionsModel::FindPage(const Tab& tab, std::size_t row) const {
        const auto next = std::upper_bound(tab.m_pageStarts.begin(), tab.m_pageStarts.end(), row);
        return static_cast<std::size_t>(next - tab.m_pageStarts.begin()) - 1;
    }

    std::span<const OptionsRow> OptionsModel::GetRows() const { return CurrentTab().m_rows; }

    std::span<const OptionsRow> OptionsModel::GetPageRows() const {
        const Tab& tab = CurrentTab();
        if (tab.m_rows.empty()) {
            return {};
        }
        const std::size_t page = FindPage(tab, tab.m_cursorRow);
        const std::size_t start = tab.m_pageStarts[page];
        const std::size_t end = page + 1 < tab.m_pageStarts.size() ? tab.m_pageStarts[page + 1] : tab.m_rows.size();
        return std::span<const OptionsRow>(tab.m_rows).subspan(start, end - start);
    }

    std::size_t OptionsModel::GetPageIndex() const {
        const Tab& tab = CurrentTab();
        return tab.m_rows.empty() ? 0 : FindPage(tab, tab.m_cursorRow);
    }

    std::size_t OptionsModel::GetPageCount() const { return CurrentTab().m_pageStarts.size(); }

    std::size_t OptionsModel::GetCursorRowInPage() const {
        const Tab& tab = CurrentTab();
        if (tab.m_rows.empty()) {
            return kNoNode;
        }
        return tab.m_cursorRow - tab.m_pageStarts[FindPage(tab, tab.m_cursorRow)];
    }

    std::size_t OptionsModel::GetCursorNode() const { return CurrentTab().m_cursorNode; }

    std::size_t OptionsModel::GetNodeCount() const { return CurrentTab().m_nodes.size(); }

    const OptionsItemDesc& OptionsModel::GetItem(std::size_t node) const {
        const Tab& tab = CurrentTab();
        ENGINE_ASSERT(node < tab.m_nodes.size(), "OptionsModel::GetItem got a node out of range.");
        return tab.m_nodes[std::min(node, tab.m_nodes.size() - 1)].m_item;
    }

    std::size_t OptionsModel::FindNode(std::string_view id) const {
        const Tab& tab = CurrentTab();
        for (std::size_t node = 0; node < tab.m_nodes.size(); ++node) {
            if (tab.m_nodes[node].m_item.m_id == id) {
                return node;
            }
        }
        return kNoNode;
    }

    bool OptionsModel::IsGroupOpen(std::size_t node) const {
        const Tab& tab = CurrentTab();
        return node < tab.m_nodes.size() && tab.m_nodes[node].m_isOpen;
    }

    const OptionsEnabledState& OptionsModel::GetEnabledState(std::size_t node) const {
        const Tab& tab = CurrentTab();
        ENGINE_ASSERT(node < tab.m_nodes.size(), "OptionsModel::GetEnabledState got a node out of range.");
        return tab.m_nodes[std::min(node, tab.m_nodes.size() - 1)].m_enabled;
    }

    float OptionsModel::GetValue(std::size_t node) const {
        const OptionsItemDesc& item = GetItem(node);
        return item.HasValue() ? NormalizeValue(item, item.m_get()) : item.m_default;
    }

    std::size_t OptionsModel::ComputeDisplayedChoice(const Tab& tab, std::size_t node) const {
        const OptionsItemDesc& item = tab.m_nodes[node].m_item;
        if (!item.IsChoiceLike()) {
            return 0;
        }
        const std::size_t index = ToChoiceIndex(item.HasValue() ? item.m_get() : item.m_default, item.m_choices.size());
        if (!item.m_customChoice.has_value() || index == *item.m_customChoice) {
            return index;
        }
        for (const OptionsChoice::PresetValue& preset : item.m_choices[index].m_presetValues) {
            for (const Node& other : tab.m_nodes) {
                if (other.m_item.m_id == preset.m_itemId && other.m_item.HasValue()) {
                    const float expected = NormalizeValue(other.m_item, preset.m_value);
                    if (std::fabs(NormalizeValue(other.m_item, other.m_item.m_get()) - expected) > kValueTolerance) {
                        return *item.m_customChoice;
                    }
                }
            }
        }
        return index;
    }

    std::size_t OptionsModel::GetDisplayedChoice(std::size_t node) const {
        const Tab& tab = CurrentTab();
        return node < tab.m_nodes.size() ? ComputeDisplayedChoice(tab, node) : 0;
    }

    std::wstring OptionsModel::FormatValue(std::size_t node) const {
        const OptionsItemDesc& item = GetItem(node);
        const float value = GetValue(node);
        if (item.m_formatValue != nullptr) {
            return item.m_formatValue(value);
        }
        if (IsIntegerStep(item)) {
            return std::format(L"{}", static_cast<long long>(std::lround(value)));
        }
        return std::format(L"{:.2f}", value);
    }

    float OptionsModel::GetValueRatio(std::size_t node) const {
        const OptionsItemDesc& item = GetItem(node);
        if (item.m_kind != OptionsItemKind::Slider) {
            return 0.0f;
        }
        return std::clamp((GetValue(node) - item.m_min) / (item.m_max - item.m_min), 0.0f, 1.0f);
    }

    std::size_t OptionsModel::GetBindingSlot(std::size_t node) const {
        const Tab& tab = CurrentTab();
        return node < tab.m_nodes.size() ? tab.m_nodes[node].m_bindingSlot : 0;
    }

    void OptionsModel::FixPresets(Tab& tab) {
        for (std::size_t node = 0; node < tab.m_nodes.size(); ++node) {
            const OptionsItemDesc& item = tab.m_nodes[node].m_item;
            if (!item.IsChoiceLike() || !item.m_customChoice.has_value() || !item.HasValue()) {
                continue;
            }
            const std::size_t displayed = ComputeDisplayedChoice(tab, node);
            if (displayed != ToChoiceIndex(item.m_get(), item.m_choices.size())) {
                item.m_set(static_cast<float>(displayed));
            }
        }
    }

    void OptionsModel::WriteValue(Tab& tab, std::size_t node, float value, bool shouldApplyPreset) {
        const OptionsItemDesc& item = tab.m_nodes[node].m_item;
        const float normalized = NormalizeValue(item, value);
        item.m_set(normalized);
        if (!shouldApplyPreset || !item.IsChoiceLike()) {
            return;
        }
        // 品質の組: 選んだ選択肢の表の値を、同じタブの項目に書く（組の項目の書く関数は、組の表をもう一度は当てない）
        const std::size_t index = ToChoiceIndex(normalized, item.m_choices.size());
        for (const OptionsChoice::PresetValue& preset : item.m_choices[index].m_presetValues) {
            for (Node& other : tab.m_nodes) {
                if (other.m_item.m_id == preset.m_itemId && other.m_item.HasValue()) {
                    other.m_item.m_set(NormalizeValue(other.m_item, preset.m_value));
                }
            }
        }
    }

    void OptionsModel::AfterValueChange(Tab& tab) {
        RefreshStates(tab);
        FixPresets(tab);
        RebuildRows(tab);
    }

    OptionsEffect OptionsModel::Apply(OptionsCommand command, bool isFast) {
        if (m_focus == OptionsFocus::Choices) {
            return ApplyInChoices(command);
        }
        switch (command) {
        case OptionsCommand::None:
            return {};
        case OptionsCommand::Up:
            return MoveCursor(-1);
        case OptionsCommand::Down:
            return MoveCursor(1);
        case OptionsCommand::Left:
            return ChangeValue(-1, isFast);
        case OptionsCommand::Right:
            return ChangeValue(1, isFast);
        case OptionsCommand::Confirm:
            return Confirm();
        case OptionsCommand::Back:
            return { OptionsEffectKind::CloseRequested, kNoNode };
        case OptionsCommand::PrevTab:
        case OptionsCommand::NextTab: {
            if (m_tabs.size() <= 1) {
                return {};
            }
            const std::size_t count = m_tabs.size();
            SelectTabIndex(command == OptionsCommand::NextTab ? (m_tabIndex + 1) % count : (m_tabIndex + count - 1) % count);
            return { OptionsEffectKind::TabChanged, GetCursorNode() };
        }
        case OptionsCommand::PrevPage: {
            const std::size_t page = GetPageIndex();
            return page > 0 ? GoToPage(page - 1) : OptionsEffect{};
        }
        case OptionsCommand::NextPage:
            return GoToPage(GetPageIndex() + 1);
        case OptionsCommand::SubMenu:
            return { OptionsEffectKind::SubMenuRequested, GetCursorNode() };
        case OptionsCommand::Filter: {
            const auto next = static_cast<OptionsFilter>((static_cast<std::uint8_t>(m_filter) + 1) % 3);
            SetFilter(next);
            return { OptionsEffectKind::FilterChanged, GetCursorNode() };
        }
        }
        return {};
    }

    OptionsEffect OptionsModel::ApplyInChoices(OptionsCommand command) {
        Tab& tab = CurrentTab();
        const std::size_t node = tab.m_cursorNode;
        if (node == kNoNode) {
            m_focus = OptionsFocus::List;
            return { OptionsEffectKind::FocusChanged, kNoNode };
        }
        const OptionsItemDesc& item = tab.m_nodes[node].m_item;
        switch (command) {
        case OptionsCommand::Up:
        case OptionsCommand::Down: {
            const std::size_t count = item.m_choices.size();
            const std::size_t next = command == OptionsCommand::Up ? (m_choiceCursor > 0 ? m_choiceCursor - 1 : 0) : std::min(m_choiceCursor + 1, count - 1);
            if (next == m_choiceCursor) {
                return {};
            }
            m_choiceCursor = next;
            return { OptionsEffectKind::CursorMoved, node };
        }
        case OptionsCommand::Confirm:
            return PickChoice(node, m_choiceCursor);
        case OptionsCommand::Back:
            m_focus = OptionsFocus::List;
            return { OptionsEffectKind::FocusChanged, node };
        case OptionsCommand::PrevTab:
        case OptionsCommand::NextTab:
            m_focus = OptionsFocus::List;
            return Apply(command);
        default:
            return {};
        }
    }

    OptionsEffect OptionsModel::MoveCursor(int delta) {
        Tab& tab = CurrentTab();
        if (tab.m_rows.empty()) {
            return {};
        }
        const std::size_t current = tab.m_cursorRow;
        std::size_t next = current;
        if (delta < 0 && current > 0) {
            next = current - 1;
        }
        else if (delta > 0 && current + 1 < tab.m_rows.size()) {
            next = current + 1;
        }
        if (next == current) {
            return {};
        }
        const std::size_t pageBefore = FindPage(tab, current);
        tab.m_cursorRow = next;
        tab.m_cursorNode = tab.m_rows[next].m_node;
        const OptionsEffectKind kind = FindPage(tab, next) != pageBefore ? OptionsEffectKind::PageChanged : OptionsEffectKind::CursorMoved;
        return { kind, tab.m_cursorNode };
    }

    OptionsEffect OptionsModel::ChangeValue(int direction, bool isFast) {
        Tab& tab = CurrentTab();
        const std::size_t node = tab.m_cursorNode;
        if (node == kNoNode) {
            return {};
        }
        Node& self = tab.m_nodes[node];
        const OptionsItemDesc& item = self.m_item;
        if (item.m_kind == OptionsItemKind::KeyBinding) {
            const std::size_t slot = direction < 0 ? 0 : 1;
            if (slot == self.m_bindingSlot) {
                return {};
            }
            self.m_bindingSlot = slot;
            return { OptionsEffectKind::CursorMoved, node };
        }
        if (!IsWritable(item, self.m_enabled)) {
            return {};
        }
        const float before = NormalizeValue(item, item.m_get());
        float after = before;
        if (item.m_kind == OptionsItemKind::Slider) {
            after = NormalizeValue(item, before + static_cast<float>(direction) * item.m_step * (isFast ? kFastStepScale : 1.0f));
        }
        else if (item.IsChoiceLike()) {
            const std::size_t index = ToChoiceIndex(before, item.m_choices.size());
            if (direction < 0 && index > 0) {
                after = static_cast<float>(index - 1);
            }
            else if (direction > 0 && index + 1 < item.m_choices.size()) {
                after = static_cast<float>(index + 1);
            }
        }
        else if (item.IsToggleLike()) {
            after = before >= 0.5f ? 0.0f : 1.0f;
        }
        if (after == before) {
            return {};
        }
        WriteValue(tab, node, after, true);
        AfterValueChange(tab);
        return { OptionsEffectKind::ValueChanged, node };
    }

    OptionsEffect OptionsModel::Confirm() {
        Tab& tab = CurrentTab();
        const std::size_t node = tab.m_cursorNode;
        if (node == kNoNode) {
            return {};
        }
        Node& self = tab.m_nodes[node];
        const OptionsItemDesc& item = self.m_item;
        if (item.m_kind == OptionsItemKind::Group) {
            self.m_isOpen = !self.m_isOpen;
            RebuildRows(tab);
            return { OptionsEffectKind::GroupToggled, node };
        }
        if (!self.m_enabled.m_isEnabled) {
            return {};
        }
        switch (item.m_kind) {
        case OptionsItemKind::Choice:
            m_focus = OptionsFocus::Choices;
            m_choiceCursor = ComputeDisplayedChoice(tab, node);
            return { OptionsEffectKind::FocusChanged, node };
        case OptionsItemKind::Toggle:
            WriteValue(tab, node, item.m_get() >= 0.5f ? 0.0f : 1.0f, false);
            AfterValueChange(tab);
            return { OptionsEffectKind::ValueChanged, node };
        case OptionsItemKind::Action:
            if (!item.m_confirmText.empty()) {
                return { OptionsEffectKind::ConfirmRequested, node };
            }
            item.m_onConfirm();
            AfterValueChange(tab);
            return { OptionsEffectKind::ActionRun, node };
        case OptionsItemKind::KeyBinding:
            return { OptionsEffectKind::BindingRequested, node };
        default:
            return {};
        }
    }

    OptionsEffect OptionsModel::PointRow(std::size_t rowInPage) {
        const std::span<const OptionsRow> rows = GetPageRows();
        if (rowInPage >= rows.size()) {
            return {};
        }
        Tab& tab = CurrentTab();
        const std::size_t row = tab.m_pageStarts[GetPageIndex()] + rowInPage;
        const bool wasInChoices = m_focus == OptionsFocus::Choices;
        m_focus = OptionsFocus::List;
        if (row == tab.m_cursorRow) {
            return wasInChoices ? OptionsEffect{ OptionsEffectKind::FocusChanged, tab.m_cursorNode } : OptionsEffect{};
        }
        tab.m_cursorRow = row;
        tab.m_cursorNode = tab.m_rows[row].m_node;
        return { wasInChoices ? OptionsEffectKind::FocusChanged : OptionsEffectKind::CursorMoved, tab.m_cursorNode };
    }

    OptionsEffect OptionsModel::PointChoice(std::size_t choice) {
        Tab& tab = CurrentTab();
        const std::size_t node = tab.m_cursorNode;
        if (node == kNoNode) {
            return {};
        }
        const Node& self = tab.m_nodes[node];
        if (self.m_item.m_kind != OptionsItemKind::Choice || !self.m_enabled.m_isEnabled || choice >= self.m_item.m_choices.size()) {
            return {};
        }
        const bool wasInList = m_focus == OptionsFocus::List;
        if (!wasInList && choice == m_choiceCursor) {
            return {};
        }
        m_focus = OptionsFocus::Choices;
        m_choiceCursor = choice;
        return { wasInList ? OptionsEffectKind::FocusChanged : OptionsEffectKind::CursorMoved, node };
    }

    OptionsEffect OptionsModel::GoToPage(std::size_t page) {
        Tab& tab = CurrentTab();
        if (tab.m_rows.empty() || page >= tab.m_pageStarts.size()) {
            return {};
        }
        const std::size_t current = FindPage(tab, tab.m_cursorRow);
        if (page == current) {
            return {};
        }
        const std::size_t offset = tab.m_cursorRow - tab.m_pageStarts[current];
        const std::size_t start = tab.m_pageStarts[page];
        const std::size_t end = page + 1 < tab.m_pageStarts.size() ? tab.m_pageStarts[page + 1] : tab.m_rows.size();
        tab.m_cursorRow = std::min(start + offset, end - 1);
        tab.m_cursorNode = tab.m_rows[tab.m_cursorRow].m_node;
        m_focus = OptionsFocus::List;
        return { OptionsEffectKind::PageChanged, tab.m_cursorNode };
    }

    OptionsEffect OptionsModel::SetValue(std::size_t node, float value) {
        Tab& tab = CurrentTab();
        if (node >= tab.m_nodes.size()) {
            return {};
        }
        const Node& self = tab.m_nodes[node];
        if (!IsWritable(self.m_item, self.m_enabled)) {
            return {};
        }
        const float before = NormalizeValue(self.m_item, self.m_item.m_get());
        if (NormalizeValue(self.m_item, value) == before) {
            return {};
        }
        WriteValue(tab, node, value, true);
        AfterValueChange(tab);
        return { OptionsEffectKind::ValueChanged, node };
    }

    OptionsEffect OptionsModel::PickChoice(std::size_t node, std::size_t choice) {
        Tab& tab = CurrentTab();
        if (node >= tab.m_nodes.size()) {
            return {};
        }
        const Node& self = tab.m_nodes[node];
        if (!self.m_item.IsChoiceLike() || !IsWritable(self.m_item, self.m_enabled) || choice >= self.m_item.m_choices.size()) {
            return {};
        }
        const bool wasInChoices = m_focus == OptionsFocus::Choices;
        m_focus = OptionsFocus::List;
        m_choiceCursor = choice;
        // 品質の組で、表とずれて「カスタム」に見えている物を同じ選択肢で選び直したときも、表を当て直す
        const bool isSame = ToChoiceIndex(self.m_item.m_get(), self.m_item.m_choices.size()) == choice && ComputeDisplayedChoice(tab, node) == choice;
        if (isSame) {
            return wasInChoices ? OptionsEffect{ OptionsEffectKind::FocusChanged, node } : OptionsEffect{};
        }
        WriteValue(tab, node, static_cast<float>(choice), true);
        AfterValueChange(tab);
        return { OptionsEffectKind::ValueChanged, node };
    }

    OptionsEffect OptionsModel::RunConfirmedAction() {
        Tab& tab = CurrentTab();
        const std::size_t node = tab.m_cursorNode;
        if (node == kNoNode) {
            return {};
        }
        const Node& self = tab.m_nodes[node];
        if (self.m_item.m_kind != OptionsItemKind::Action || !self.m_enabled.m_isEnabled) {
            return {};
        }
        self.m_item.m_onConfirm();
        AfterValueChange(tab);
        return { OptionsEffectKind::ActionRun, node };
    }

    void OptionsModel::ResetTab(Tab& tab) {
        for (Node& node : tab.m_nodes) {
            if (node.m_item.m_isResettable && node.m_item.HasValue()) {
                node.m_item.m_set(NormalizeValue(node.m_item, node.m_item.m_default));
            }
        }
        for (const std::function<void()>& handler : tab.m_resetHandlers) {
            if (handler != nullptr) {
                handler();
            }
        }
        AfterValueChange(tab);
    }

    void OptionsModel::ResetTab() { ResetTab(CurrentTab()); }

    void OptionsModel::ResetAll() {
        for (Tab& tab : m_tabs) {
            ResetTab(tab);
        }
    }

    void OptionsModel::Save() const {
        for (const std::function<void()>& handler : m_saveHandlers) {
            handler();
        }
    }
} // namespace Engine
