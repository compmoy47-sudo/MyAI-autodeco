#include <Geode/Geode.hpp>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <unordered_set>
#include <utility>
#include <vector>
#include <Geode/modify/LevelEditorLayer.hpp>

#include "../Decoration/Planner.hpp"

using namespace geode::prelude;

class $modify(MyAILevelEditorLayer, LevelEditorLayer) {
    struct Fields {
        CCDrawNode* preview = nullptr;
        bool previewReady = false;
        myai::PlannerOptions options;
        std::vector<myai::DecorationCandidate> candidates;
        std::vector<int> generatedObjectIDs;
    };

    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) {
            return false;
        }

        if (!noUI) {
            auto menu = CCMenu::create();
            if (menu) {
                auto makeButton = [&](char const* label, char const* texture, SEL_MenuHandler callback) {
                    auto sprite = ButtonSprite::create(
                        label, 0, 0, "bigFont.fnt", texture, 0, 0.65f
                    );
                    return sprite ? CCMenuItemSpriteExtra::create(sprite, this, callback) : nullptr;
                };

                auto previewButton = makeButton(
                    "Preview", "GJ_button_01.png", menu_selector(MyAILevelEditorLayer::onMyAIPreview)
                );
                auto generateButton = makeButton(
                    "Generate", "GJ_button_04.png", menu_selector(MyAILevelEditorLayer::onMyAIGenerate)
                );
                auto lessButton = makeButton(
                    "-", "GJ_button_02.png", menu_selector(MyAILevelEditorLayer::onMyAIDensityDown)
                );
                auto moreButton = makeButton(
                    "+", "GJ_button_02.png", menu_selector(MyAILevelEditorLayer::onMyAIDensityUp)
                );
                auto styleButton = makeButton(
                    "Style", "GJ_button_05.png", menu_selector(MyAILevelEditorLayer::onMyAICycleStyle)
                );
                auto clearButton = makeButton(
                    "Clear", "GJ_button_03.png", menu_selector(MyAILevelEditorLayer::onMyAIClearPreview)
                );

                if (previewButton && generateButton && lessButton && moreButton && styleButton && clearButton) {
                    previewButton->setPosition({-205.f, 0.f});
                    generateButton->setPosition({-105.f, 0.f});
                    lessButton->setPosition({-25.f, 0.f});
                    moreButton->setPosition({25.f, 0.f});
                    styleButton->setPosition({105.f, 0.f});
                    clearButton->setPosition({190.f, 0.f});
                    menu->addChild(previewButton);
                    menu->addChild(generateButton);
                    menu->addChild(lessButton);
                    menu->addChild(moreButton);
                    menu->addChild(styleButton);
                    menu->addChild(clearButton);
                    menu->setPosition({
                        CCDirector::sharedDirector()->getWinSize().width - 220.f,
                        CCDirector::sharedDirector()->getWinSize().height - 28.f
                    });
                    this->addChild(menu, 10000);
                }
            }
        }

        return true;
    }

    void onMyAIPreview(CCObject*) {
        // Always rescan: the creator may have edited the level since the last preview.
        rebuildPreview(true);
    }

    bool rebuildPreview(bool showSummary) {
        auto objects = this->getAllObjects();
        if (!objects) {
            FLAlertLayer::create("MyAI Auto Deco", "Couldn't read the objects in this editor. Generation was cancelled.", "OK")->show();
            return false;
        }

        std::vector<myai::SolidRegion> solids;
        std::vector<myai::Rect> keepOutZones;
        std::vector<myai::Rect> existingDecoration;

        std::size_t solidCount = 0;
        std::size_t hazardCount = 0;
        std::size_t decorationCount = 0;
        std::unordered_set<int> generatedIDs(
            m_fields->generatedObjectIDs.begin(),
            m_fields->generatedObjectIDs.end()
        );

        for (auto object : CCArrayExt<GameObject>(objects)) {
            if (!object || !object->isVisible() || generatedIDs.contains(object->m_uniqueID)) {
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

        auto candidates = myai::DecorationPlanner::generate(geometry, m_fields->options);
        m_fields->candidates = candidates;

        if (!m_fields->preview) {
            m_fields->preview = CCDrawNode::create();
            if (m_fields->preview) {
                m_fields->preview->setID("myai-decoration-preview");
                this->addChild(m_fields->preview, 9998);
            }
        }

        if (!m_fields->preview) {
            FLAlertLayer::create("MyAI Auto Deco", "Couldn't create the preview renderer. Generation was cancelled.", "OK")->show();
            return false;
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
                case myai::DecorationKind::PanelDetail:
                    color = {1.0f, 0.78f, 0.22f, 0.95f};
                    radius = 5.0f;
                    break;
                case myai::DecorationKind::CornerAccent:
                    color = {1.0f, 0.42f, 0.35f, 0.95f};
                    radius = 4.5f;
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

            const float radians = candidate.rotation * 0.0174532925f;
            const float cs = std::cos(radians);
            const float sn = std::sin(radians);
            auto pointAt = [&](float x, float y) {
                return CCPoint{
                    candidate.position.x + x * cs - y * sn,
                    candidate.position.y + x * sn + y * cs
                };
            };
            auto line = [&](float x1, float y1, float x2, float y2, float width) {
                m_fields->preview->drawSegment(pointAt(x1, y1), pointAt(x2, y2), width, color);
            };

            switch (candidate.kind) {
                case myai::DecorationKind::EdgeTrim:
                    line(-9.f, 0.f, 9.f, 0.f, 3.f);
                    break;
                case myai::DecorationKind::PanelDetail:
                    line(-7.f, -5.f, 7.f, -5.f, 2.f);
                    line(7.f, -5.f, 7.f, 5.f, 2.f);
                    line(7.f, 5.f, -7.f, 5.f, 2.f);
                    line(-7.f, 5.f, -7.f, -5.f, 2.f);
                    break;
                case myai::DecorationKind::CornerAccent:
                    line(-5.f, 0.f, 5.f, 0.f, 2.5f);
                    line(0.f, -5.f, 0.f, 5.f, 2.5f);
                    break;
                case myai::DecorationKind::GlowNode:
                    m_fields->preview->drawDot(
                        {candidate.position.x, candidate.position.y}, radius, color
                    );
                    break;
                case myai::DecorationKind::SupportDetail:
                    line(0.f, -10.f, 0.f, 10.f, 3.f);
                    break;
            }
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
            "Preview markers drawn: {}\n"
            "Density: {:.0f}%\n\n"
            "Green: edge details   Yellow: accents\n"
            "Blue: glow points   Red: supports\n\n"
            "This is a visual preview only. No level objects were changed.",
            objects->count(),
            solidCount,
            hazardCount,
            decorationCount,
            geometry.surfaces.size(),
            candidates.size(),
            drawCount,
            m_fields->options.density * 100.f
        );

        if (showSummary) {
            FLAlertLayer::create("MyAI Auto Deco", message, "OK")->show();
        }
        return true;
    }

    int objectIDForCandidate(myai::DecorationKind kind, std::size_t index) const {
        switch (kind) {
            case myai::DecorationKind::EdgeTrim: {
                constexpr int rods[] = {15, 16, 17};
                return rods[index % 3];
            }
            case myai::DecorationKind::PanelDetail:
                return 115; // Small decorative bricks
            case myai::DecorationKind::CornerAccent:
                return 17; // Short rod used as a compact corner marker
            case myai::DecorationKind::GlowNode:
                return 1887; // Small glow orb
            case myai::DecorationKind::SupportDetail:
                return 15; // Tall decorative rod
        }
        return 15;
    }

    void removeGeneratedObjects() {
        for (int id : m_fields->generatedObjectIDs) {
            if (auto object = this->findGameObject(id)) {
                this->removeObject(object, false);
            }
        }
        m_fields->generatedObjectIDs.clear();
    }

    void onMyAIGenerate(CCObject*) {
        // Never generate from stale geometry; scan the current editor state first.
        if (!rebuildPreview(false)) {
            return;
        }
        if (m_fields->candidates.empty()) {
            FLAlertLayer::create(
                "MyAI Auto Deco",
                "No safe decoration candidates were found. Try increasing density or checking the level layout.",
                "OK"
            )->show();
            return;
        }

        // Regeneration replaces only objects created by this mod instance.
        removeGeneratedObjects();

        const std::size_t maxGenerated = 2500;
        const std::size_t amount = std::min(m_fields->candidates.size(), maxGenerated);
        std::size_t created = 0;

        for (std::size_t i = 0; i < amount; ++i) {
            auto const& candidate = m_fields->candidates[i];
            const int objectID = objectIDForCandidate(candidate.kind, i);
            auto object = this->createObject(
                objectID,
                {candidate.position.x, candidate.position.y},
                false
            );
            if (!object) continue;

            object->setScale(candidate.scale);
            if (candidate.kind == myai::DecorationKind::EdgeTrim) {
                object->setRotation(candidate.rotation + 90.f);
            } else if (candidate.kind == myai::DecorationKind::SupportDetail) {
                object->setRotation(0.f);
            } else if (candidate.kind == myai::DecorationKind::CornerAccent) {
                object->setRotation(candidate.rotation + 45.f);
            } else {
                object->setRotation(candidate.rotation);
            }

            m_fields->generatedObjectIDs.push_back(object->m_uniqueID);
            ++created;
        }

        if (m_fields->preview) {
            m_fields->preview->setVisible(false);
        }
        m_fields->previewReady = false;

        auto message = fmt::format(
            "Generation finished.\n\n"
            "Created objects: {}\n"
            "Candidates: {}\n"
            "Density: {:.0f}%\n\n"
            "Generated objects are tracked separately. Clear removes only objects created by MyAI Auto Deco.",
            created,
            m_fields->candidates.size(),
            m_fields->options.density * 100.f
        );
        FLAlertLayer::create("MyAI Auto Deco", message, "OK")->show();
    }

    void onMyAICycleStyle(CCObject*) {
        using myai::DecorationStyle;
        switch (m_fields->options.style) {
            case DecorationStyle::Neon: m_fields->options.style = DecorationStyle::Industrial; break;
            case DecorationStyle::Industrial: m_fields->options.style = DecorationStyle::Hell; break;
            case DecorationStyle::Hell: m_fields->options.style = DecorationStyle::Nature; break;
            case DecorationStyle::Nature: m_fields->options.style = DecorationStyle::Neon; break;
        }
        m_fields->previewReady = false;
        rebuildPreview(false);
        char const* name = "Neon";
        switch (m_fields->options.style) {
            case DecorationStyle::Neon: name = "Neon"; break;
            case DecorationStyle::Industrial: name = "Industrial"; break;
            case DecorationStyle::Hell: name = "Hell"; break;
            case DecorationStyle::Nature: name = "Nature"; break;
        }
        FLAlertLayer::create("MyAI Auto Deco", fmt::format("Style changed to: {}. Press Preview to inspect the composition.", name), "OK")->show();
    }

    void onMyAIDensityDown(CCObject*) {
        m_fields->options.density = std::max(0.1f, m_fields->options.density - 0.1f);
        m_fields->previewReady = false;
        rebuildPreview(false);
    }

    void onMyAIDensityUp(CCObject*) {
        m_fields->options.density = std::min(1.f, m_fields->options.density + 0.1f);
        m_fields->previewReady = false;
        rebuildPreview(false);
    }

    void onMyAIClearPreview(CCObject*) {
        removeGeneratedObjects();
        if (m_fields->preview) {
            m_fields->preview->clear();
            m_fields->preview->setVisible(false);
        }
        m_fields->candidates.clear();
        m_fields->previewReady = false;
    }
};
