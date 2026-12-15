#include "Game/Photo/PhotoSceneCatalog.h"

#include <array>

#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Assert.h"
#include "Game/Photo/PhotoScene.h"
#include "Game/Scenes/Demo/DemoAoScene.h"
#include "Game/Scenes/Demo/DemoCharacterScene.h"
#include "Game/Scenes/Demo/DemoClassroomScene.h"
#include "Game/Scenes/Demo/DemoDissolveScene.h"
#include "Game/Scenes/Demo/DemoDx11Scene.h"
#include "Game/Scenes/Demo/DemoGltfScene.h"
#include "Game/Scenes/Demo/DemoHdrScene.h"
#include "Game/Scenes/Demo/DemoLightsScene.h"
#include "Game/Scenes/Demo/DemoFireScene.h"
#include "Game/Scenes/Demo/DemoWetnessScene.h"
#include "Game/Scenes/Demo/DemoSkyScene.h"
#include "Game/Scenes/Demo/DemoWeatherScene.h"
#include "Game/Scenes/Demo/DemoWaterScene.h"
#include "Game/Scenes/Demo/DemoLodScene.h"
#include "Game/Scenes/Demo/DemoOcclusionScene.h"
#include "Game/Scenes/Demo/DemoLoadingScene.h"
#include "Game/Scenes/Demo/DemoMsaaScene.h"
#include "Game/Scenes/Demo/DemoOutlineScene.h"
#include "Game/Scenes/Demo/DemoPathTraceReferenceScene.h"
#include "Game/Scenes/Demo/DemoPathTraceRoomScene.h"
#include "Game/Scenes/Demo/DemoPbrScene.h"
#include "Game/Scenes/Demo/DemoPhysicsScene.h"
#include "Game/Scenes/Demo/DemoPunctualShadowScene.h"
#include "Game/Scenes/Demo/DemoSakuraScene.h"
#include "Game/Scenes/Demo/DemoRayShadowScene.h"
#include "Game/Scenes/Demo/DemoRecordingScene.h"
#include "Game/Scenes/Demo/DemoShowcaseScene.h"
#include "Game/Scenes/Demo/DemoUiScene.h"

namespace {
    /// @brief 撮影用の Scene の一覧（プロジェクトの窓の「場面」に、この順で並ぶ。PhotoSceneId と同じ順）。
    constexpr std::array kInfos = {
        PhotoSceneInfo{ PhotoSceneId::Showcase, "DemoShowcaseScene", "Source/Game/Scenes/Demo/DemoShowcaseScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Recording, "DemoRecordingScene", "Source/Game/Scenes/Demo/DemoRecordingScene.h" },
        PhotoSceneInfo{ PhotoSceneId::RayShadow, "DemoRayShadowScene", "Source/Game/Scenes/Demo/DemoRayShadowScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Ao, "DemoAoScene", "Source/Game/Scenes/Demo/DemoAoScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Outline, "DemoOutlineScene", "Source/Game/Scenes/Demo/DemoOutlineScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Hdr, "DemoHdrScene", "Source/Game/Scenes/Demo/DemoHdrScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Pbr, "DemoPbrScene", "Source/Game/Scenes/Demo/DemoPbrScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Msaa, "DemoMsaaScene", "Source/Game/Scenes/Demo/DemoMsaaScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Dx11, "DemoDx11Scene", "Source/Game/Scenes/Demo/DemoDx11Scene.h" },
        PhotoSceneInfo{ PhotoSceneId::Dissolve, "DemoDissolveScene", "Source/Game/Scenes/Demo/DemoDissolveScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Gltf, "DemoGltfScene", "Source/Game/Scenes/Demo/DemoGltfScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Loading, "DemoLoadingScene", "Source/Game/Scenes/Demo/DemoLoadingScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Classroom, "DemoClassroomScene", "Source/Game/Scenes/Demo/DemoClassroomScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Physics, "DemoPhysicsScene", "Source/Game/Scenes/Demo/DemoPhysicsScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Sakura, "DemoSakuraScene", "Source/Game/Scenes/Demo/DemoSakuraScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Lod, "DemoLodScene", "Source/Game/Scenes/Demo/DemoLodScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Ui, "DemoUiScene", "Source/Game/Scenes/Demo/DemoUiScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Character, "DemoCharacterScene", "Source/Game/Scenes/Demo/DemoCharacterScene.h" },
        PhotoSceneInfo{ PhotoSceneId::PathTraceReference, "DemoPathTraceReferenceScene", "Source/Game/Scenes/Demo/DemoPathTraceReferenceScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Lights, "DemoLightsScene", "Source/Game/Scenes/Demo/DemoLightsScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Water, "DemoWaterScene", "Source/Game/Scenes/Demo/DemoWaterScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Weather, "DemoWeatherScene", "Source/Game/Scenes/Demo/DemoWeatherScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Sky, "DemoSkyScene", "Source/Game/Scenes/Demo/DemoSkyScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Wetness, "DemoWetnessScene", "Source/Game/Scenes/Demo/DemoWetnessScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Occlusion, "DemoOcclusionScene", "Source/Game/Scenes/Demo/DemoOcclusionScene.h" },
        PhotoSceneInfo{ PhotoSceneId::Fire, "DemoFireScene", "Source/Game/Scenes/Demo/DemoFireScene.h" },
        PhotoSceneInfo{ PhotoSceneId::PathTraceRoom, "DemoPathTraceRoomScene", "Source/Game/Scenes/Demo/DemoPathTraceRoomScene.h" },
        PhotoSceneInfo{ PhotoSceneId::PunctualShadow, "DemoPunctualShadowScene", "Source/Game/Scenes/Demo/DemoPunctualShadowScene.h" },
    };
} // namespace

std::span<const PhotoSceneInfo> GetPhotoSceneInfos() { return kInfos; }

std::unique_ptr<Engine::Scene> CreatePhotoScene(PhotoSceneId id, const PhotoContext& context) {
    switch (id) {
    case PhotoSceneId::Showcase:
        return std::make_unique<DemoShowcaseScene>(context);
    case PhotoSceneId::Recording:
        return std::make_unique<DemoRecordingScene>(context);
    case PhotoSceneId::RayShadow:
        return std::make_unique<DemoRayShadowScene>(context);
    case PhotoSceneId::Ao:
        return std::make_unique<DemoAoScene>(context);
    case PhotoSceneId::Outline:
        return std::make_unique<DemoOutlineScene>(context);
    case PhotoSceneId::Hdr:
        return std::make_unique<DemoHdrScene>(context);
    case PhotoSceneId::Pbr:
        return std::make_unique<DemoPbrScene>(context);
    case PhotoSceneId::Msaa:
        return std::make_unique<DemoMsaaScene>(context);
    case PhotoSceneId::Dx11:
        return std::make_unique<DemoDx11Scene>(context);
    case PhotoSceneId::Dissolve:
        return std::make_unique<DemoDissolveScene>(context);
    case PhotoSceneId::Gltf:
        return std::make_unique<DemoGltfScene>(context);
    case PhotoSceneId::Loading:
        return std::make_unique<DemoLoadingScene>(context);
    case PhotoSceneId::Classroom:
        return std::make_unique<DemoClassroomScene>(context);
    case PhotoSceneId::Physics:
        return std::make_unique<DemoPhysicsScene>(context);
    case PhotoSceneId::Sakura:
        return std::make_unique<DemoSakuraScene>(context);
    case PhotoSceneId::Lod:
        return std::make_unique<DemoLodScene>(context);
    case PhotoSceneId::Occlusion:
        return std::make_unique<DemoOcclusionScene>(context);
    case PhotoSceneId::Ui:
        return std::make_unique<DemoUiScene>(context);
    case PhotoSceneId::Character:
        return std::make_unique<DemoCharacterScene>(context);
    case PhotoSceneId::PathTraceReference:
        return std::make_unique<DemoPathTraceReferenceScene>(context);
    case PhotoSceneId::Lights:
        return std::make_unique<DemoLightsScene>(context);
    case PhotoSceneId::Water:
        return std::make_unique<DemoWaterScene>(context);
    case PhotoSceneId::Weather:
        return std::make_unique<DemoWeatherScene>(context);
    case PhotoSceneId::Sky:
        return std::make_unique<DemoSkyScene>(context);
    case PhotoSceneId::Wetness:
        return std::make_unique<DemoWetnessScene>(context);
    case PhotoSceneId::Fire:
        return std::make_unique<DemoFireScene>(context);
    case PhotoSceneId::PathTraceRoom:
        return std::make_unique<DemoPathTraceRoomScene>(context);
    case PhotoSceneId::PunctualShadow:
        return std::make_unique<DemoPunctualShadowScene>(context);
    default:
        break;
    }
    ENGINE_ASSERT(false, "CreatePhotoScene: the photo scene is not made yet.");
    return nullptr;
}
