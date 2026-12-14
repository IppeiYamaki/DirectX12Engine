#include "Game/Scenes/Tests/TestSceneHelp.h"

#include "Engine/Scene/Reflection/ComponentRegistration.h"

void TestSceneHelp::Describe(Engine::TypeBuilder<TestSceneHelp>& t) { ENGINE_PROPERTY(t, "text", GetText, SetText).Label("説明", "Help"); }

ENGINE_REGISTER_COMPONENT(TestSceneHelp, "Game");
