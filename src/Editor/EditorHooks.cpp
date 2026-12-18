#include <Geode/Geode.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>

#include "../Decoration/Planner.hpp"

using namespace geode::prelude;

class $modify(MyAILevelEditorLayer, LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) {
            return false;
        }

        if (!noUI) {
            auto menu = CCMenu::create();
            if (menu) {
                auto buttonSprite = ButtonSprite::create(
                    "AI Scan", 0, 0, "bigFont.fnt", "GJ_button_01.png", 0, 0.65f
                );
                auto button = CCMenuItemSpriteExtra::create(
                    buttonSprite, this, menu_selector(MyAILevelEditorLayer::onMyAIScan)
                );

                if (button) {
                    menu->addChild(button);
                    menu->setPosition({
                        CCDirector::sharedDirector()->getWinSize().width - 54.f,
                        CCDirector::sharedDirector()->getWinSize().height - 28.f
                    });
                    this->addChild(menu, 10000);
                }
            }
        }

        return true;
    }

    void onMyAIScan(CCObject*) {
        auto objects = this->getAllObjects();
        if (!objects) {
            FLAlertLayer::create("MyAI Auto Deco", "Couldn't read the objects in this editor.", "OK")->show();
            return;
        }

        std::vector<myai::SolidRegion> solids;
        std::vector<myai::Rect> keepOutZones;
        std::vector<myai::Rect> existingDecoration;

        std::size_t solidCount = 0;
        std::size_t hazardCount = 0;
        std::size_t decorationCount = 0;

        for (auto object : CCArrayExt<GameObject>(objects)) {
            if (!object || !object->isVisible()) {
                continue;
            }

            auto const rect = object->getObjectRect();
            myai::Rect bounds{
                rect.origin.x,
                rect.origin.y,
                rect.origin.x + rect.size.width,
                rect.origin.y + rect.size.height
            };
            if (!bounds.isValid()) {
                continue;
            }

            switch (object->m_objectType) {
                case GameObjectType::Solid:
                case GameObjectType::Breakable:
                    solids.push_back({
                        bounds,
                        myai::SurfaceKind::Floor,
                        static_cast<std::uint32_t>(object->m_uniqueID),
                        true,
                        true
                    });
                    ++solidCount;
                    break;

                case GameObjectType::Hazard:
                case GameObjectType::AnimatedHazard:
                case GameObjectType::Slope:
                    keepOutZones.push_back(bounds);
                    ++hazardCount;
                    break;

                default:
                    existingDecoration.push_back(bounds);
                    ++decorationCount;
                    break;
            }
        }

        auto geometry = myai::GeometryAnalyzer::analyze(
            solids, std::move(keepOutZones), std::move(existingDecoration)
        );

        myai::PlannerOptions options;
        auto candidates = myai::DecorationPlanner::generate(geometry, options);

        auto message = fmt::format(
            "Level scan complete.\n\n"
            "Objects scanned: {}\n"
            "Solid objects: {}\n"
            "Hazards / slopes: {}\n"
            "Other objects: {}\n"
            "Detected surface segments: {}\n"
            "Safe decoration candidates: {}\n\n"
            "This is an analysis preview only. No level objects were changed.",
            objects->count(),
            solidCount,
            hazardCount,
            decorationCount,
            geometry.surfaces.size(),
            candidates.size()
        );

        FLAlertLayer::create("MyAI Auto Deco", message, "OK")->show();
    }
};
