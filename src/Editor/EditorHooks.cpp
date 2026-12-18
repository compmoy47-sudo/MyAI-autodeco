#include <Geode/Geode.hpp>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>
#include <Geode/modify/LevelEditorLayer.hpp>

#include "../Decoration/Planner.hpp"

using namespace geode::prelude;

class $modify(MyAILevelEditorLayer, LevelEditorLayer) {
    struct Fields {
        CCDrawNode* preview = nullptr;
        bool previewReady = false;
    };

    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) {
            return false;
        }

        if (!noUI) {
            auto menu = CCMenu::create();
            if (menu) {
                auto previewSprite = ButtonSprite::create(
                    "AI Preview", 0, 0, "bigFont.fnt", "GJ_button_01.png", 0, 0.65f
                );
                auto previewButton = CCMenuItemSpriteExtra::create(
                    previewSprite, this, menu_selector(MyAILevelEditorLayer::onMyAIPreview)
                );

                auto clearSprite = ButtonSprite::create(
                    "Clear", 0, 0, "bigFont.fnt", "GJ_button_02.png", 0, 0.65f
                );
                auto clearButton = CCMenuItemSpriteExtra::create(
                    clearSprite, this, menu_selector(MyAILevelEditorLayer::onMyAIClearPreview)
                );

                if (previewButton && clearButton) {
                    previewButton->setPosition({-50.f, 0.f});
                    clearButton->setPosition({50.f, 0.f});
                    menu->addChild(previewButton);
                    menu->addChild(clearButton);
                    menu->setPosition({
                        CCDirector::sharedDirector()->getWinSize().width - 120.f,
                        CCDirector::sharedDirector()->getWinSize().height - 28.f
                    });
                    this->addChild(menu, 10000);
                }
            }
        }

        return true;
    }

    void onMyAIPreview(CCObject*) {
        if (m_fields->previewReady && m_fields->preview) {
            m_fields->preview->setVisible(!m_fields->preview->isVisible());
            return;
        }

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

        if (!m_fields->preview) {
            m_fields->preview = CCDrawNode::create();
            if (m_fields->preview) {
                m_fields->preview->setID("myai-decoration-preview");
                this->addChild(m_fields->preview, 9998);
            }
        }

        if (!m_fields->preview) {
            FLAlertLayer::create("MyAI Auto Deco", "Couldn't create the preview renderer.", "OK")->show();
            return;
        }

        m_fields->preview->clear();

        // Draw detected edges first, then candidate markers on top.
        const ccColor4F edgeColor{0.20f, 0.75f, 1.0f, 0.45f};
        for (auto const& surface : geometry.surfaces) {
            m_fields->preview->drawSegment(
                {surface.start.x, surface.start.y},
                {surface.end.x, surface.end.y},
                1.25f,
                edgeColor
            );
        }

        const std::size_t maxPreviewDots = 2500;
        const std::size_t drawCount = std::min(candidates.size(), maxPreviewDots);
        for (std::size_t i = 0; i < drawCount; ++i) {
            auto const& candidate = candidates[i];
            ccColor4F color{0.25f, 0.95f, 0.75f, 0.9f};
            float radius = 3.5f;

            switch (candidate.kind) {
                case myai::DecorationKind::EdgeTrim:
                    color = {0.25f, 0.95f, 0.75f, 0.9f};
                    radius = 3.5f;
                    break;
                case myai::DecorationKind::SmallAccent:
                    color = {1.0f, 0.78f, 0.22f, 0.95f};
                    radius = 4.0f;
                    break;
                case myai::DecorationKind::GlowNode:
                    color = {0.35f, 0.55f, 1.0f, 0.9f};
                    radius = 5.0f;
                    break;
                case myai::DecorationKind::SupportDetail:
                    color = {1.0f, 0.42f, 0.35f, 0.9f};
                    radius = 4.0f;
                    break;
            }

            m_fields->preview->drawDot(
                {candidate.position.x, candidate.position.y},
                radius,
                color
            );
        }

        m_fields->preview->setVisible(true);
        m_fields->previewReady = true;

        auto message = fmt::format(
            "Preview generated.\n\n"
            "Objects scanned: {}\n"
            "Solid objects: {}\n"
            "Hazards / slopes: {}\n"
            "Other objects: {}\n"
            "Detected surface segments: {}\n"
            "Decoration candidates: {}\n"
            "Preview markers drawn: {}\n\n"
            "Green: edge details   Yellow: accents\n"
            "Blue: glow points   Red: supports\n\n"
            "This is a visual preview only. No level objects were changed.",
            objects->count(),
            solidCount,
            hazardCount,
            decorationCount,
            geometry.surfaces.size(),
            candidates.size(),
            drawCount
        );

        FLAlertLayer::create("MyAI Auto Deco", message, "OK")->show();
    }

    void onMyAIClearPreview(CCObject*) {
        if (m_fields->preview) {
            m_fields->preview->clear();
            m_fields->preview->setVisible(false);
        }
        m_fields->previewReady = false;
    }
};
