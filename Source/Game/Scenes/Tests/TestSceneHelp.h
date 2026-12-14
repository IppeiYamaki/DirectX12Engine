#pragma once

#include <string>
#include <utility>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

/// @brief テストの Scene の説明（Scene の名前と、キーが何をするか）。Debug の Game の窓の絵の左上に重ねて出す（撮影用の Scene の説明と同じ所。
///        GameMain が、今の Scene にこの Component があれば読む。F9 の写真には写らない）。
/// @note  テストの Scene は、OnLoad で 1 つの GameObject にこれを付けて文を入れる（FW12-SCN-001。その Scene のキーを毎回調べ直さなくて済むように）。
///        文は日本語で持つ（言語によらず同じ。撮影用の Scene と同じ）。動きは無い。
class TestSceneHelp final : public Engine::Component {
public:
    /// @param text 説明の文（行は \n で分ける）
    explicit TestSceneHelp(std::wstring text) : m_text(std::move(text)) {}

    /// @brief 空の文で作る（データの Scene から作るため）。
    TestSceneHelp() = default;

    /// @brief 欄の表（文。インスペクター、コードとしてコピー、保存に使う）。
    static void Describe(Engine::TypeBuilder<TestSceneHelp>& t);

    void SetText(std::wstring text) { m_text = std::move(text); }
    [[nodiscard]] const std::wstring& GetText() const { return m_text; }

private:
    std::wstring m_text;
};
