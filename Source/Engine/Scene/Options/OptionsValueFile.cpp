#include "Engine/Scene/Options/OptionsValueFile.h"

#include <cmath>
#include <format>
#include <utility>

#include "Engine/Platform/SaveStore.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 鍵の中の区切り（"<タブ>.<項目>"）。
        constexpr char kKeySeparator = '.';

        /// @brief 値を持つ種類の項目か（Bind する物）。
        [[nodiscard]] bool IsValueItem(const OptionsItemDesc& item) {
            switch (item.m_kind) {
            case OptionsItemKind::Slider:
            case OptionsItemKind::Choice:
            case OptionsItemKind::Toggle:
                return true;
            case OptionsItemKind::Group:
                return item.m_get != nullptr || item.m_set != nullptr || !item.m_choices.empty();
            default:
                return false;
            }
        }
    } // namespace

    OptionsValueFile::OptionsValueFile(SaveStore& saveStore, std::string fileName) : m_saveStore(&saveStore), m_fileName(std::move(fileName)) {
        ENGINE_ASSERT(SaveStore::IsValidName(m_fileName), "OptionsValueFile got an invalid file name.");
    }

    std::size_t OptionsValueFile::FindOrAdd(std::string_view key) {
        for (std::size_t index = 0; index < m_entries.size(); ++index) {
            if (m_entries[index].m_key == key) {
                return index;
            }
        }
        Entry entry;
        entry.m_key = std::string(key);
        m_entries.push_back(std::move(entry));
        return m_entries.size() - 1;
    }

    std::optional<float> OptionsValueFile::Find(std::string_view key) const {
        for (const Entry& entry : m_entries) {
            if (entry.m_key == key) {
                return entry.m_value;
            }
        }
        return std::nullopt;
    }

    OptionsValueFileLoadResult OptionsValueFile::Load() {
        if (!m_saveStore->HasFile(m_fileName)) {
            return OptionsValueFileLoadResult::NoFile;
        }
        const std::optional<SaveDocument> document = m_saveStore->TryLoad(m_fileName, kFormat);
        if (!document.has_value()) {
            // 壊れている・形式が違う（SaveStore が Error を出し、次の保存で .broken に退かす）
            return OptionsValueFileLoadResult::UsedDefaults;
        }
        if (document->m_version != kVersion) {
            ENGINE_LOG_WARN(std::format("The options file '{}' has the version {} but {} is expected. The defaults are used.", m_fileName, document->m_version, kVersion));
            m_saveStore->MarkUnreadable(m_fileName);
            return OptionsValueFileLoadResult::UsedDefaults;
        }
        const JsonValue* const values = document->m_data.Find("values");
        const JsonObject* const members = values != nullptr ? values->FindObject() : nullptr;
        if (members == nullptr) {
            ENGINE_LOG_WARN(std::format("The options file '{}' has no values object. The defaults are used.", m_fileName));
            m_saveStore->MarkUnreadable(m_fileName);
            return OptionsValueFileLoadResult::UsedDefaults;
        }
        bool hasDiscarded = false;
        for (const JsonMember& member : *members) {
            float value = 0.0f;
            if (member.m_value.IsNumber() && std::isfinite(member.m_value.GetNumber())) {
                value = static_cast<float>(member.m_value.GetNumber());
            }
            else if (member.m_value.IsBool()) {
                value = member.m_value.GetBool() ? 1.0f : 0.0f;
            }
            else {
                ENGINE_LOG_WARN(std::format("The options value '{}' is not a number. The default is used.", member.m_key));
                hasDiscarded = true;
                continue;
            }
            Entry& entry = m_entries[FindOrAdd(member.m_key)];
            if (entry.m_range.has_value()) {
                const float normalized = NormalizeOptionsValue(*entry.m_range, value);
                if (normalized != value) {
                    ENGINE_LOG_WARN(std::format("The options value '{}' ({}) is out of range. It is changed to {}.", member.m_key, value, normalized));
                }
                value = normalized;
            }
            entry.m_value = value;
        }
        if (hasDiscarded) {
            m_saveStore->MarkUnreadable(m_fileName);
            return OptionsValueFileLoadResult::Repaired;
        }
        return OptionsValueFileLoadResult::Loaded;
    }

    void OptionsValueFile::BindOne(std::string_view tabId, OptionsItemDesc& item) {
        std::string key = std::format("{}{}{}", tabId, kKeySeparator, item.m_id);
        const OptionsValueRange range = OptionsValueRange::FromItem(item);
        const bool isNew = !Find(key).has_value();
        const std::size_t index = FindOrAdd(key);
        Entry& entry = m_entries[index];
        entry.m_range = range;
        if (isNew) {
            entry.m_value = NormalizeOptionsValue(range, item.m_default);
        }
        else {
            const float normalized = NormalizeOptionsValue(range, entry.m_value);
            if (normalized != entry.m_value) {
                ENGINE_LOG_WARN(std::format("The options value '{}' ({}) is out of range. It is changed to {}.", key, entry.m_value, normalized));
            }
            entry.m_value = normalized;
        }
        item.m_get = [this, index] { return m_entries[index].m_value; };
        item.m_set = [this, index](float value) {
            Entry& target = m_entries[index];
            target.m_value = target.m_range.has_value() ? NormalizeOptionsValue(*target.m_range, value) : value;
        };
    }

    void OptionsValueFile::Bind(std::string_view tabId, OptionsItemDesc& item) {
        if (IsValueItem(item)) {
            BindOne(tabId, item);
        }
        for (OptionsItemDesc& child : item.m_children) {
            Bind(tabId, child);
        }
    }

    bool OptionsValueFile::TrySave() {
        JsonValue values = JsonValue::MakeObject();
        for (const Entry& entry : m_entries) {
            values.Set(entry.m_key, JsonValue(static_cast<double>(entry.m_value)));
        }
        JsonValue data = JsonValue::MakeObject();
        data.Set("values", std::move(values));
        return m_saveStore->TrySave(m_fileName, kFormat, kVersion, std::move(data));
    }

    void OptionsValueFile::AddSaveHandlerTo(OptionsMenuDesc& desc) {
        desc.AddSaveHandler([this] { TrySave(); });
    }
} // namespace Engine
