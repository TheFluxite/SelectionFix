#pragma once
#include <Geode/Geode.hpp>
#include <vector>

namespace picker {
    // Best to worst.
    enum class Hit {
        Visible, // a pixel that can be seen
        Box,     // the game's box of an object that is not warped
        Hidden,  // the picture of a warped object that is faded out, hidden or toggled off
        Near,    // just beside a visible warped object
        Hollow,  // the empty middle of a warped object
        None
    };

    struct Candidate {
        GameObject* object;
        Hit hit;
    };

    // The game's boxes are only wrong for objects whose X and Y rotation differ.
    bool isWarped(GameObject* object);

    // The objects at a point of the object layer, best first. Visible ones go from front to
    // back, hollow ones from small to large. `boxHits` is what the game itself found, and the
    // only source of objects that are not warped.
    // Empty if no warped object is involved, so that the game can decide on its own.
    std::vector<Candidate> atPoint(
        LevelEditorLayer* editor, cocos2d::CCPoint const& point, cocos2d::CCArray* boxHits
    );

    // The objects in a rect: `boxHits` without its warped objects, and the warped ones whose
    // picture touches the rect. Hollow ones only if there are no others.
    std::vector<GameObject*> inRect(
        LevelEditorLayer* editor, cocos2d::CCRect const& rect, bool ignoreLayers,
        cocos2d::CCArray* boxHits
    );
}
