#pragma once

#include <memory>
#include <string>
#include <utility>

#include "Game/Photo/PhotoScene.h"

struct PhotoSakuraAssets;

/// @brief 遠景（草地と遠い山と森）を置く撮影用の Scene の土台（大気の空と天気の Scene）。地形・草・石・森は、桜とたき火の Scene の材料を借りて、
///        桜とたき火の Scene と同じ値で置く（桜とたき火と地面の花びらは置かない）。
class DemoLandscapeScene : public PhotoScene {
protected:
    DemoLandscapeScene(PhotoSceneId id, const PhotoContext& context, std::wstring heading, std::wstring keyHelp)
        : PhotoScene(id, context, std::move(heading), std::move(keyHelp)) {}

    /// @brief 遠景を置き、カメラの遠い面を遠くの山まで伸ばす。材料が無ければ（作れなければ）平らな地面を置く。
    /// @return 遠景を置けたか
    bool CreateLandscape();

    /// @brief CreateLandscape が借りた桜とたき火の Scene の材料（森の木の形を、ほかの物にも使う。借りられなかったら nullptr）。
    [[nodiscard]] const std::shared_ptr<const PhotoSakuraAssets>& GetLandscapeAssets() const { return m_landscapeAssets; }

private:
    std::shared_ptr<const PhotoSakuraAssets> m_landscapeAssets;
};
