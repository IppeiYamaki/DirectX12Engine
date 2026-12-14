#include "Game/Components/TriggerIndicator.h"

#include <algorithm>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Assert.h"

TriggerIndicator::TriggerIndicator(std::shared_ptr<Engine::Material> material, const Engine::Vector4& idleColor, const Engine::Vector4& activeColor)
    : m_material(std::move(material)), m_idleColor(idleColor), m_activeColor(activeColor) {
    ENGINE_ASSERT(m_material != nullptr, "TriggerIndicator needs a material.");
}

void TriggerIndicator::Describe(Engine::TypeBuilder<TriggerIndicator>& t) {
    // 色を変える Material（同じ GameObject の MeshRenderer に渡した物。エンジン化の E2 ③）。色の欄より先に入れる（色のセッターが今の Material に色を入れる）
    ENGINE_PROPERTY(t, "material", GetMaterial, SetMaterial).Label("Material", "Material");
    // 色のセッターは今の状態の色をすぐ Material に入れる（入れないと、次の重なりの始まりか終わりまで見た目が変わらない）
    ENGINE_PROPERTY(t, "idleColor", GetIdleColor, SetIdleColor).Label("待機の色", "Idle color").ColorRgb();
    ENGINE_PROPERTY(t, "activeColor", GetActiveColor, SetActiveColor).Label("重なりの色", "Active color").ColorRgb();
    // 数は重なりの始まりと終わりで数えるので、読むだけにする（読むだけの欄は書かれないので、書く関数は何もしない）
    t.Property("overlapCount", &TriggerIndicator::GetOverlapCount, [](TriggerIndicator&, int) {}).Label("重なりの数", "Overlap count").ReadOnly();
}

void TriggerIndicator::OnDisable() {
    // 無効の間に終わった重なりの Exit は届かないので、数え直す（有効に戻ったとき、重なっていれば次の固定ステップで Enter がもう一度来る）
    m_overlapCount = 0;
    ApplyColor();
}

void TriggerIndicator::SetMaterial(std::shared_ptr<Engine::Material> material) {
    m_material = std::move(material);
    ApplyColor();
}

void TriggerIndicator::SetIdleColor(const Engine::Vector4& idleColor) {
    m_idleColor = idleColor;
    ApplyColor();
}

void TriggerIndicator::SetActiveColor(const Engine::Vector4& activeColor) {
    m_activeColor = activeColor;
    ApplyColor();
}

void TriggerIndicator::ApplyColor() {
    if (m_material != nullptr) {
        m_material->SetBaseColor(m_overlapCount > 0 ? m_activeColor : m_idleColor);
    }
}

void TriggerIndicator::OnTriggerEnter([[maybe_unused]] const Engine::CollisionInfo& info) {
    ++m_overlapCount;
    ApplyColor();
}

void TriggerIndicator::OnTriggerExit([[maybe_unused]] const Engine::CollisionInfo& info) {
    // 重なっている相手がいなくなったら、元の色に戻す
    m_overlapCount = std::max(m_overlapCount - 1, 0);
    if (m_overlapCount == 0) {
        ApplyColor();
    }
}

ENGINE_REGISTER_COMPONENT(TriggerIndicator, "Game");
