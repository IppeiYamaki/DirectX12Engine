#include "Game/Scenes/Tests/TestSceneCatalog.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>

#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/ArmBodyTestScene.h"
#include "Game/Scenes/Tests/InertializationTestScene.h"
#include "Game/Scenes/Tests/InputRebindTestScene.h"
#include "Game/Scenes/Tests/MaterialEditTestScene.h"
#include "Game/Scenes/Tests/ObjectCreateTestScene.h"
#include "Game/Scenes/Tests/PathTraceEnvironmentTestScene.h"
#include "Game/Scenes/Tests/PathTraceTestScene.h"
#include "Game/Scenes/Tests/PunctualShadowTestScene.h"
#include "Game/Scenes/Tests/FixedOutputTestScene.h"
#include "Game/Scenes/Tests/RenderBaselineTestScene.h"
#include "Game/Scenes/Tests/ScriptReloadTestScene.h"
#include "Game/Scenes/Tests/TaaTestScene.h"
#include "Game/Scenes/Tests/TreeShadowTestScene.h"
#include "Game/Scenes/Tests/WorldTextTestScene.h"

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
        TestSceneInfo{ TestSceneId::WorldText, "WorldTextTestScene", "Source/Game/Scenes/Tests/WorldTextTestScene.h" },
        TestSceneInfo{ TestSceneId::TreeShadow, "TreeShadowTestScene", "Source/Game/Scenes/Tests/TreeShadowTestScene.h" },
        TestSceneInfo{ TestSceneId::PathTraceEnvironment, "PathTraceEnvironmentTestScene", "Source/Game/Scenes/Tests/PathTraceEnvironmentTestScene.h" },
        TestSceneInfo{ TestSceneId::Taa, "TaaTestScene", "Source/Game/Scenes/Tests/TaaTestScene.h" },
        TestSceneInfo{ TestSceneId::RenderBaseline, "RenderBaselineTestScene", "Source/Game/Scenes/Tests/RenderBaselineTestScene.h" },
        TestSceneInfo{ TestSceneId::ScriptReload, "ScriptReloadTestScene", "Source/Game/Scenes/Tests/ScriptReloadTestScene.h" },
        TestSceneInfo{ TestSceneId::ArmBody, "ArmBodyTestScene", "Source/Game/Scenes/Tests/ArmBodyTestScene.h" },
        TestSceneInfo{ TestSceneId::FixedOutput, "FixedOutputTestScene", "Source/Game/Scenes/Tests/FixedOutputTestScene.h" },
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
    case TestSceneId::WorldText:
        return std::make_unique<WorldTextTestScene>(context);
    case TestSceneId::TreeShadow:
        return std::make_unique<TreeShadowTestScene>(context);
    case TestSceneId::PathTraceEnvironment:
        return std::make_unique<PathTraceEnvironmentTestScene>(context);
    case TestSceneId::Taa:
        return std::make_unique<TaaTestScene>(context);
    case TestSceneId::RenderBaseline:
        return std::make_unique<RenderBaselineTestScene>(context);
    case TestSceneId::ScriptReload:
        return std::make_unique<ScriptReloadTestScene>(context);
    case TestSceneId::ArmBody:
        ENGINE_ASSERT(context.m_kit != nullptr, "CreateTestScene: the kit is null.");
        return std::make_unique<ArmBodyTestScene>(context);
    case TestSceneId::FixedOutput:
        return std::make_unique<FixedOutputTestScene>(context);
    case TestSceneId::Count:
        break;
    }
    ENGINE_ASSERT(false, "CreateTestScene: the test scene is unknown.");
    return nullptr;
}
