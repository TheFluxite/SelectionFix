#include "AlphaMask.hpp"
#include "Picker.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>

using namespace geode::prelude;
using picker::Hit;

namespace {
    // What the game wants to do with the objects it asks for.
    enum class Action { Other, Click, Delete };
    Action s_action = Action::Other;

    struct ActionScope {
        Action previous = s_action;
        ActionScope(Action action) { s_action = action; }
        ~ActionScope() { s_action = previous; }
    };

    // The last click, to go one object further back when the same spot is clicked again.
    struct {
        CCPoint screenPoint;
        int uniqueID = 0;
    } s_lastClick;
    constexpr float SAME_SPOT = 3.f;

    bool enabled() {
        return Mod::get()->getSettingValue<bool>("enabled");
    }

    GameObject* pickForClick(
        LevelEditorLayer* editor, CCPoint const& point, std::vector<picker::Candidate> const& candidates
    ) {
        std::vector<GameObject*> objects;
        auto best = Hit::None;
        for (auto const& c : candidates) {
            // Never goes on from a real hit to a near miss, or from there to an empty middle.
            if (!objects.empty() && c.hit != best && c.hit > Hit::Hidden) break;
            best = c.hit;
            if (editor->m_editorUI->canSelectObject(c.object)) objects.push_back(c.object);
        }
        if (objects.empty()) return nullptr;

        size_t pick = 0;
        auto screenPoint = editor->m_objectLayer->convertToWorldSpace(point);
        if (screenPoint.getDistance(s_lastClick.screenPoint) <= SAME_SPOT) {
            for (size_t i = 0; i < objects.size(); i++) {
                if (objects[i]->m_uniqueID == s_lastClick.uniqueID && objects[i]->m_isSelected) {
                    pick = (i + 1) % objects.size();
                    break;
                }
            }
        }
        s_lastClick = { screenPoint, objects[pick]->m_uniqueID };
        return objects[pick];
    }
}

class $modify(LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        // Textures may have been reloaded since the last time.
        AlphaMask::clearCache();
        s_lastClick = {};
        return LevelEditorLayer::init(level, noUI);
    }

    GameObject* objectAtPosition(CCPoint position) {
        if (!enabled()) return LevelEditorLayer::objectAtPosition(position);
        auto boxHits = LevelEditorLayer::objectsAtPosition(position);
        auto candidates = picker::atPoint(this, position, boxHits);
        if (!candidates.empty()) return candidates.front().object;

        auto object = LevelEditorLayer::objectAtPosition(position);
        if (!object || !picker::isWarped(object)) return object;
        for (auto other : CCArrayExt<GameObject*>(boxHits)) {
            if (!picker::isWarped(other)) return other;
        }
        return nullptr;
    }

    CCArray* objectsAtPosition(CCPoint position) {
        auto boxHits = LevelEditorLayer::objectsAtPosition(position);
        if (!enabled()) return boxHits;

        auto candidates = picker::atPoint(this, position, boxHits);
        auto result = CCArray::create();

        // Nothing warped was hit: the game's own choice, only without the wrong boxes.
        if (candidates.empty()) {
            for (auto object : CCArrayExt<GameObject*>(boxHits)) {
                if (!picker::isWarped(object)) result->addObject(object);
            }
            return result;
        }

        // The game would now pick the object that was clicked longest ago,
        // so it only gets the one it should take.
        if (s_action == Action::Click) {
            if (auto object = pickForClick(this, position, candidates)) result->addObject(object);
            return result;
        }

        if (s_action == Action::Delete) {
            bool swiping = m_editorUI->m_swipeEnabled
                || CCKeyboardDispatcher::get()->getShiftKeyPressed();
            for (auto const& c : candidates) {
                if (c.hit != candidates.front().hit && result->count() > 0) break;
                if (!m_editorUI->canSelectObject(c.object)) continue;
                if (!m_editorUI->shouldDeleteObject(c.object)) continue;
                result->addObject(c.object);
                if (!swiping) break;
            }
            return result;
        }

        for (auto const& c : candidates) result->addObject(c.object);
        return result;
    }

    CCArray* objectsInRect(CCRect rect, bool ignoreGroups) {
        if (s_action != Action::Click || !enabled() || !Mod::get()->getSettingValue<bool>("swipe")) {
            return LevelEditorLayer::objectsInRect(rect, ignoreGroups);
        }
        auto boxHits = LevelEditorLayer::objectsInRect(rect, ignoreGroups);
        auto result = CCArray::create();
        for (auto object : picker::inRect(this, rect, ignoreGroups, boxHits)) result->addObject(object);
        return result;
    }
};

class $modify(EditorUI) {
    void ccTouchEnded(CCTouch* touch, CCEvent* event) {
        ActionScope scope(Action::Click);
        EditorUI::ccTouchEnded(touch, event);
    }

    void onDelete(CCObject* sender) {
        ActionScope scope(Action::Delete);
        EditorUI::onDelete(sender);
    }
};
