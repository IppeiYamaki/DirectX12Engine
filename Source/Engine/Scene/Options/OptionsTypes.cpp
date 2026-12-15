#include "Engine/Scene/Options/OptionsTypes.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Engine/Utility/Assert.h"

namespace Engine {
    namespace {
        /// @brief 名前の長さの上限。
        constexpr std::size_t kMaxIdLength = 64;

        /// @brief 名前を木の中から探す（組の子も）。
        [[nodiscard]] const OptionsItemDesc* FindInItems(const std::vector<OptionsItemDesc>& items, std::string_view id) {
            for (const OptionsItemDesc& item : items) {
                if (item.m_id == id) {
                    return &item;
                }
                if (const OptionsItemDesc* const child = FindInItems(item.m_children, id)) {
                    return child;
                }
            }
            return nullptr;
        }

        /// @brief item とその子孫の名前を out に足す。
        void CollectIds(const OptionsItemDesc& item, std::vector<std::string_view>& out) {
            out.push_back(item.m_id);
            for (const OptionsItemDesc& child : item.m_children) {
                CollectIds(child, out);
            }
        }

        /// @brief 名前の列に重なりがあるか（並べ替えて隣を比べる）。
        [[nodiscard]] bool HasDuplicates(std::vector<std::string_view> ids) {
            std::sort(ids.begin(), ids.end());
            return std::adjacent_find(ids.begin(), ids.end()) != ids.end();
        }

        /// @brief 選択肢の値の検査（数、既定、「カスタム」の番号）。
        [[nodiscard]] bool AreChoicesValid(const OptionsItemDesc& item) {
            if (item.m_choices.empty()) {
                return false;
            }
            const float count = static_cast<float>(item.m_choices.size());
            if (!std::isfinite(item.m_default) || item.m_default < 0.0f || item.m_default >= count || std::floor(item.m_default) != item.m_default) {
                return false;
            }
            return !item.m_customChoice.has_value() || *item.m_customChoice < item.m_choices.size();
        }
    } // namespace

    bool OptionsItemDesc::HasValue() const { return m_get != nullptr && m_set != nullptr; }

    bool OptionsItemDesc::IsChoiceLike() const {
        return m_kind == OptionsItemKind::Choice || (m_kind == OptionsItemKind::Group && HasValue() && !m_choices.empty());
    }

    bool OptionsItemDesc::IsToggleLike() const {
        return m_kind == OptionsItemKind::Toggle || (m_kind == OptionsItemKind::Group && HasValue() && m_choices.empty());
    }

    OptionsValueRange OptionsValueRange::FromItem(const OptionsItemDesc& item) {
        OptionsValueRange range;
        range.m_kind = item.m_kind;
        range.m_min = item.m_min;
        range.m_max = item.m_max;
        range.m_step = item.m_step;
        range.m_choiceCount = item.IsChoiceLike() ? item.m_choices.size() : 0;
        range.m_isToggle = item.IsToggleLike();
        return range;
    }

    float NormalizeOptionsValue(const OptionsValueRange& range, float value) {
        if (range.m_kind == OptionsItemKind::Slider) {
            if (!std::isfinite(value) || !(range.m_step > 0.0f) || !(range.m_min < range.m_max)) {
                return range.m_min;
            }
            const float steps = std::round((value - range.m_min) / range.m_step);
            return std::clamp(range.m_min + steps * range.m_step, range.m_min, range.m_max);
        }
        if (range.m_choiceCount > 0) {
            if (!std::isfinite(value) || value <= 0.0f) {
                return 0.0f;
            }
            return std::min(std::round(value), static_cast<float>(range.m_choiceCount - 1));
        }
        if (range.m_isToggle) {
            return std::isfinite(value) && value >= 0.5f ? 1.0f : 0.0f;
        }
        return std::isfinite(value) ? value : 0.0f;
    }

    bool IsValidOptionsId(std::string_view id) {
        if (id.empty() || id.size() > kMaxIdLength) {
            return false;
        }
        for (const char c : id) {
            const bool isAlnum = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
            if (!isAlnum && c != '_') {
                return false;
            }
        }
        return true;
    }

    bool IsValidOptionsItem(const OptionsItemDesc& item) {
        if (!IsValidOptionsId(item.m_id)) {
            return false;
        }
        if (item.m_kind != OptionsItemKind::Group && !item.m_children.empty()) {
            return false;
        }
        switch (item.m_kind) {
        case OptionsItemKind::Slider:
            return item.HasValue() && std::isfinite(item.m_min) && std::isfinite(item.m_max) && std::isfinite(item.m_step) && item.m_min < item.m_max &&
                   item.m_step > 0.0f && std::isfinite(item.m_default) && item.m_default >= item.m_min && item.m_default <= item.m_max;
        case OptionsItemKind::Choice:
            return item.HasValue() && AreChoicesValid(item);
        case OptionsItemKind::Toggle:
            return item.HasValue() && (item.m_default == 0.0f || item.m_default == 1.0f);
        case OptionsItemKind::KeyBinding:
            return item.m_action.IsValid();
        case OptionsItemKind::Action:
            return item.m_onConfirm != nullptr;
        case OptionsItemKind::Info:
            return true;
        case OptionsItemKind::Group:
            if (item.HasValue()) {
                const bool isValueValid = item.m_choices.empty() ? (item.m_default == 0.0f || item.m_default == 1.0f) : AreChoicesValid(item);
                if (!isValueValid) {
                    return false;
                }
            }
            for (const OptionsItemDesc& child : item.m_children) {
                if (!IsValidOptionsItem(child)) {
                    return false;
                }
            }
            std::vector<std::string_view> ids;
            CollectIds(item, ids);
            return !HasDuplicates(std::move(ids));
        }
        return false;
    }

    OptionsItemDesc MakeOptionsSlider(std::string id, std::wstring label, float min, float max, float step, float defaultValue, std::function<float()> get,
        std::function<void(float)> set) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::Slider;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_min = min;
        item.m_max = max;
        item.m_step = step;
        item.m_default = defaultValue;
        item.m_get = std::move(get);
        item.m_set = std::move(set);
        return item;
    }

    OptionsItemDesc MakeOptionsChoice(std::string id, std::wstring label, std::vector<OptionsChoice> choices, std::size_t defaultIndex, std::function<float()> get,
        std::function<void(float)> set) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::Choice;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_choices = std::move(choices);
        item.m_default = static_cast<float>(defaultIndex);
        item.m_get = std::move(get);
        item.m_set = std::move(set);
        return item;
    }

    OptionsItemDesc MakeOptionsToggle(std::string id, std::wstring label, bool defaultValue, std::function<float()> get, std::function<void(float)> set) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::Toggle;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_default = defaultValue ? 1.0f : 0.0f;
        item.m_get = std::move(get);
        item.m_set = std::move(set);
        return item;
    }

    OptionsItemDesc MakeOptionsKeyBinding(std::string id, std::wstring label, InputActionId action, InputAxisPart part) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::KeyBinding;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_action = action;
        item.m_part = part;
        return item;
    }

    OptionsItemDesc MakeOptionsAction(std::string id, std::wstring label, std::function<void()> onConfirm) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::Action;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_onConfirm = std::move(onConfirm);
        return item;
    }

    OptionsItemDesc MakeOptionsInfo(std::string id, std::wstring label, std::function<std::vector<OptionsInfoLine>()> info) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::Info;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_info = std::move(info);
        return item;
    }

    OptionsItemDesc MakeOptionsGroup(std::string id, std::wstring label, bool isInitiallyOpen) {
        OptionsItemDesc item;
        item.m_kind = OptionsItemKind::Group;
        item.m_id = std::move(id);
        item.m_label = std::move(label);
        item.m_isInitiallyOpen = isInitiallyOpen;
        return item;
    }

    OptionsItemDesc* OptionsTabDesc::Add(OptionsItemDesc item) {
        if (!IsValidOptionsItem(item)) {
            ENGINE_ASSERT(false, "OptionsTabDesc::Add got an invalid item (id, range, choices or callbacks).");
            return nullptr;
        }
        std::vector<std::string_view> ids;
        for (const OptionsItemDesc& existing : m_items) {
            CollectIds(existing, ids);
        }
        CollectIds(item, ids);
        if (HasDuplicates(std::move(ids))) {
            ENGINE_ASSERT(false, "OptionsTabDesc::Add got an item id that is already used in the tab.");
            return nullptr;
        }
        m_items.push_back(std::move(item));
        return &m_items.back();
    }

    const OptionsItemDesc* OptionsTabDesc::Find(std::string_view id) const { return FindInItems(m_items, id); }

    OptionsTabDesc* OptionsMenuDesc::AddTab(std::string id, std::wstring label) {
        if (!IsValidOptionsId(id)) {
            ENGINE_ASSERT(false, "OptionsMenuDesc::AddTab got an invalid tab id.");
            return nullptr;
        }
        for (const OptionsTabDesc& tab : m_tabs) {
            if (tab.m_id == id) {
                ENGINE_ASSERT(false, "OptionsMenuDesc::AddTab got a tab id that is already used.");
                return nullptr;
            }
        }
        OptionsTabDesc tab;
        tab.m_id = std::move(id);
        tab.m_label = std::move(label);
        m_tabs.push_back(std::move(tab));
        return &m_tabs.back();
    }

    void OptionsMenuDesc::AddSaveHandler(std::function<void()> handler) {
        if (handler != nullptr) {
            m_saveHandlers.push_back(std::move(handler));
        }
    }
} // namespace Engine
