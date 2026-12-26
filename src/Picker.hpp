#pragma once
#include <Geode/Geode.hpp>
#include <vector>

namespace picker {
    // Best to worst. A worse kind only counts when there is no better one.
    enum class Hit { Visible, Near, Hollow, None };

    struct Candidate {
        GameObject* object;
        Hit hit;
    };

    // All selectable objects at a point of the object layer: visible hits first, then near
    // misses, both from front to back, then hollow ones from small to large.
    // `boxHits` is what the game itself found. It is only used for objects without any sprite.
    std::vector<Candidate> atPoint(
        LevelEditorLayer* editor, cocos2d::CCPoint const& point, cocos2d::CCArray* boxHits
    );

    // All objects with visible pixels in the rect. Hollow ones only if there are no others.
    std::vector<GameObject*> inRect(
        LevelEditorLayer* editor, cocos2d::CCRect const& rect, bool ignoreLayers
    );
}
