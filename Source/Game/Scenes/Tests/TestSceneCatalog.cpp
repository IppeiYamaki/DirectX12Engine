#include "Game/Scenes/Tests/TestSceneCatalog.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>

#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/InertializationTestScene.h"
#include "Game/Scenes/Tests/InputRebindTestScene.h"
#include "Game/Scenes/Tests/MaterialEditTestScene.h"
#include "Game/Scenes/Tests/ObjectCreateTestScene.h"
#include "Game/Scenes/Tests/PathTraceTestScene.h"
#include "Game/Scenes/Tests/PunctualShadowTestScene.h"

namespace {
    /// @brief テストの Scene の一覧（プロジェクトの窓の「場面」の「テスト」に、この順で並ぶ。TestSceneId と同じ順）。
    /// @note  テストの Scene を足すときは、TestSceneId に種類を、ここに名前と定義のファイルを、CreateTestScene に作り方を足す（FW12-SCN-001）。
    ///        例: TestSceneInfo{ TestSceneId::PunctualShadow, "PunctualShadowTestScene", "Source/Game/Scenes/Tests/PunctualShadowTestScene.h" }
    constexpr std::array kInfos = {
        TestSceneInfo{ TestSceneId::PathTrace, "PathTraceTestScene", "Source/Game/Scenes/Tests/PathTraceTestScene.h" },
        TestSceneInfo{ TestSceneId::MaterialEdit, "MaterialEditTestScene", "Source/Game/Scenes/Tests/MaterialEditTestScene.h" },
        TestSceneInfo{ TestSceneId::PunctualShadow, "PunctualShadowTestScene", "Source/Game/Scenes/Tests/PunctualShadowTestScene.h" },
        TestSceneInfo{ TestSceneId::InputRebind, "InputRebindTestScene", "Source/Game/Scenes/Tests/InputRebindTestScene.h" },
        TestSceneInfo{ TestSceneId::ObjectCreate, "ObjectCreateTestScene", "Source/Game/Scenes/Tests/ObjectCreateTestScene.h" },
        TestSceneInfo{ TestSceneId::Inertialization, "InertializationTestScene", "Source/Game/Scenes/Tests/InertializationTestScene.h" },
    };
    static_assert(kInfos.size() == static_cast<std::size_t>(TestSceneId::Count), "kInfos must list every TestSceneId in order.");
} // namespace

std::span<const TestSceneInfo> GetTestSceneInfos() { return kInfos; }

std::unique_ptr<Engine::Scene> CreateTestScene(TestSceneId id, const TestContext& context) {
    switch (id) {
    case TestSceneId::PathTrace:
        return std::make_unique<PathTraceTestScene>(context);
    case TestSceneId::MaterialEdit:
        return std::make_unique<MaterialEditTestScene>(context);
    case TestSceneId::PunctualShadow:
        return std::make_unique<PunctualShadowTestScene>(context);
    case TestSceneId::InputRebind:
        return std::make_unique<InputRebindTestScene>(context);
    case TestSceneId::ObjectCreate:
        return std::make_unique<ObjectCreateTestScene>(context);
    case TestSceneId::Inertialization:
        ENGINE_ASSERT(context.m_kit != nullptr, "CreateTestScene: the kit is null.");
        return std::make_unique<InertializationTestScene>(context.m_kit->m_toonShader);
    case TestSceneId::Count:
        break;
    }
    ENGINE_ASSERT(false, "CreateTestScene: the test scene is unknown.");
    return nullptr;
}
