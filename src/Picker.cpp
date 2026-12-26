#include "Picker.hpp"
#include "AlphaMask.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace geode::prelude;

namespace {
    constexpr float NEAR_PIXELS = 3.f;  // on screen
    constexpr int MIN_ALPHA = AlphaMask::MIN_ALPHA;

    // Position in the drawing order: z order and order of arrival of every node from the
    // object layer down to the sprite. Compares like the scene graph draws.
    using DrawOrder = std::vector<std::pair<int, unsigned>>;

    bool drawnBefore(DrawOrder const& a, DrawOrder const& b) {
        auto common = std::min(a.size(), b.size());
        for (size_t i = 0; i < common; i++) {
            if (a[i] != b[i]) return a[i] < b[i];
        }
        // One is an ancestor of the other: children with a negative z order are drawn first.
        if (a.size() < b.size()) return b[common].first >= 0;
        if (a.size() > b.size()) return a[common].first < 0;
        return false;
    }

    DrawOrder drawOrder(CCNode* node, CCNode* layer) {
        DrawOrder order;
        for (; node && node != layer; node = node->getParent()) {
            order.emplace_back(node->getZOrder(), node->getOrderOfArrival());
        }
        std::reverse(order.begin(), order.end());
        return order;
    }

    // Includes separate X and Y rotation, which is what the game's boxes ignore.
    CCAffineTransform toLayer(CCNode* node, CCNode* layer) {
        auto transform = node->nodeToParentTransform();
        for (auto p = node->getParent(); p && p != layer; p = p->getParent()) {
            transform = CCAffineTransformConcat(transform, p->nodeToParentTransform());
        }
        return transform;
    }

    // Whether a side of polygon `a` separates it from `b`. Both are convex.
    bool hasGap(std::vector<CCPoint> const& a, std::vector<CCPoint> const& b) {
        for (size_t i = 0; i < a.size(); i++) {
            auto side = a[(i + 1) % a.size()] - a[i];
            CCPoint axis { -side.y, side.x };
            if (axis.x == 0 && axis.y == 0) continue;
            auto range = [&](std::vector<CCPoint> const& points) {
                float low = points[0].dot(axis), high = low;
                for (auto const& point : points) {
                    low = std::min(low, point.dot(axis));
                    high = std::max(high, point.dot(axis));
                }
                return std::pair { low, high };
            };
            auto [lowA, highA] = range(a);
            auto [lowB, highB] = range(b);
            if (highA < lowB || highB < lowA) return true;
        }
        return false;
    }

    struct Sprite {
        CCSprite* node;
        CCAffineTransform transform; // sprite to layer
        CCAffineTransform inverse;
        CCRect area;                 // of the picture, in the sprite's own space
        AlphaMask const* mask;
        CCPoint origin, right, up;   // texel at the area's bottom left, and along its sides
        int opacity;
        bool additive;
        int light;                   // brightest channel of the sprite's color

        CCPoint toTexel(CCPoint const& local) const {
            float s = (local.x - area.origin.x) / area.size.width;
            float t = (local.y - area.origin.y) / area.size.height;
            return origin + right * s + up * t;
        }

        // Whether the convex hull of the picture overlaps a convex polygon of the layer.
        // Unlike the whole frame, this leaves out the empty half of triangles.
        bool outlineTouches(std::vector<CCPoint> polygon) const {
            for (auto& point : polygon) {
                point = toTexel(CCPointApplyAffineTransform(point, inverse));
            }
            return !mask->outline.empty()
                && !hasGap(mask->outline, polygon) && !hasGap(polygon, mask->outline);
        }

        // Size of the hull in the layer.
        float outlineArea() const {
            float texelsPerUnit = right.getLength() * up.getLength() / (area.size.width * area.size.height);
            float scale = std::abs(transform.a * transform.d - transform.b * transform.c);
            return mask->outlineArea / texelsPerUnit * scale;
        }

        bool isOpaque(CCPoint const& local) const {
            if (local.x < area.origin.x || local.y < area.origin.y) return false;
            if (local.x >= area.getMaxX() || local.y >= area.getMaxY()) return false;
            auto texel = toTexel(local);
            auto [alpha, brightness] = mask->at(
                static_cast<int>(std::floor(texel.x)), static_cast<int>(std::floor(texel.y))
            );
            // Added to what is behind it, so black is invisible.
            if (additive) return brightness * light / 255 * opacity / 255 >= MIN_ALPHA;
            return alpha * opacity / 255 >= MIN_ALPHA;
        }

        bool isOpaqueAt(CCPoint const& layerPoint) const {
            return isOpaque(CCPointApplyAffineTransform(layerPoint, inverse));
        }
    };

    // Sprites in a batch are drawn with the batch's blending.
    ccBlendFunc blendFunc(CCSprite* node) {
        for (auto p = node->getParent(); p; p = p->getParent()) {
            if (auto batch = typeinfo_cast<CCSpriteBatchNode*>(p)) return batch->getBlendFunc();
        }
        return node->getBlendFunc();
    }

    std::optional<Sprite> makeSprite(CCSprite* node, CCNode* layer) {
        auto texture = node->getTexture();
        auto size = node->getTextureRect().size;
        if (!texture || size.width <= 0 || size.height <= 0) return std::nullopt;

        Sprite sprite;
        sprite.node = node;
        sprite.transform = toLayer(node, layer);
        auto const& m = sprite.transform;
        if (std::abs(m.a * m.d - m.b * m.c) < 1e-6f) return std::nullopt;
        sprite.inverse = CCAffineTransformInvert(m);
        sprite.area = { node->getOffsetPosition(), size };
        sprite.opacity = node->getDisplayedOpacity();
        sprite.additive = blendFunc(node).dst == GL_ONE;
        auto color = node->getDisplayedColor();
        sprite.light = std::max({ color.r, color.g, color.b });

        // The quad's texture coordinates already include flips and rotated sheet frames.
        auto quad = node->getQuad();
        float w = texture->getPixelsWide(), h = texture->getPixelsHigh();
        CCPoint bl { quad.bl.texCoords.u * w, quad.bl.texCoords.v * h };
        CCPoint br { quad.br.texCoords.u * w, quad.br.texCoords.v * h };
        CCPoint tl { quad.tl.texCoords.u * w, quad.tl.texCoords.v * h };
        CCPoint tr = br + tl - bl;
        sprite.origin = bl;
        sprite.right = br - bl;
        sprite.up = tl - bl;

        int x0 = std::max(0.f, std::floor(std::min({ bl.x, br.x, tl.x, tr.x }) + 0.01f));
        int y0 = std::max(0.f, std::floor(std::min({ bl.y, br.y, tl.y, tr.y }) + 0.01f));
        int x1 = std::min(w, std::ceil(std::max({ bl.x, br.x, tl.x, tr.x }) - 0.01f));
        int y1 = std::min(h, std::ceil(std::max({ bl.y, br.y, tl.y, tr.y }) - 0.01f));
        if (x1 <= x0 || y1 <= y0) return std::nullopt;
        sprite.mask = &AlphaMask::get(texture, x0, y0, x1 - x0, y1 - y0);
        return sprite;
    }

    // Calls `visit` for every sprite of the object, without its glow, that may touch `rect`.
    // Returns whether the object has any sprite at all.
    template <class F>
    bool forEachSprite(CCNode* node, GameObject* object, CCNode* layer, CCRect const& rect, F&& visit) {
        bool any = false;
        if (node == object->m_glowSprite) return false;
        if (auto ccSprite = typeinfo_cast<CCSprite*>(node)) {
            auto size = ccSprite->getTextureRect().size;
            if (ccSprite->getTexture() && size.width > 0 && size.height > 0) {
                any = true;
                CCRect area { ccSprite->getOffsetPosition(), size };
                auto bounds = CCRectApplyAffineTransform(area, toLayer(node, layer));
                if (bounds.intersectsRect(rect)) {
                    if (auto sprite = makeSprite(ccSprite, layer)) visit(*sprite);
                }
            }
        }
        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
            if (child->isVisible()) any |= forEachSprite(child, object, layer, rect, visit);
        }
        return any;
    }

    template <class F>
    bool forEachSprite(GameObject* object, CCNode* layer, CCRect const& rect, F&& visit) {
        bool any = forEachSprite(object, object, layer, rect, visit);
        // The detail sprite usually sits in a different batch node.
        auto detail = object->m_colorSprite;
        if (detail && detail->getParent() != object) {
            any |= forEachSprite(detail, object, layer, rect, visit);
        }
        return any;
    }

    bool touchesRect(Sprite const& sprite, CCRect const& rect) {
        // A coarse grid finds large sprites quickly, and covers boxes smaller than a texel.
        constexpr int STEPS = 8;
        for (int i = 0; i <= STEPS; i++) {
            for (int j = 0; j <= STEPS; j++) {
                CCPoint point {
                    rect.origin.x + rect.size.width * i / STEPS,
                    rect.origin.y + rect.size.height * j / STEPS
                };
                if (sprite.isOpaqueAt(point)) return true;
            }
        }

        // Then every texel that could be inside.
        auto local = CCRectApplyAffineTransform(rect, sprite.inverse);
        auto const& area = sprite.area;
        int columns = std::max(1.f, std::round(sprite.right.getLength()));
        int rows = std::max(1.f, std::round(sprite.up.getLength()));
        auto index = [](float value, float start, float length, int count) {
            return static_cast<int>(
                std::clamp(std::floor((value - start) / length * count), 0.f, count - 1.f)
            );
        };
        int c0 = index(local.getMinX(), area.origin.x, area.size.width, columns);
        int c1 = index(local.getMaxX(), area.origin.x, area.size.width, columns);
        int r0 = index(local.getMinY(), area.origin.y, area.size.height, rows);
        int r1 = index(local.getMaxY(), area.origin.y, area.size.height, rows);
        for (int r = r0; r <= r1; r++) {
            for (int c = c0; c <= c1; c++) {
                CCPoint point {
                    area.origin.x + (c + 0.5f) / columns * area.size.width,
                    area.origin.y + (r + 0.5f) / rows * area.size.height
                };
                if (!sprite.isOpaque(point)) continue;
                if (rect.containsPoint(CCPointApplyAffineTransform(point, sprite.transform))) return true;
            }
        }
        return false;
    }

    float layerUnitsPerPixel(CCNode* layer) {
        auto a = layer->convertToWorldSpace({ 0, 0 });
        auto b = layer->convertToWorldSpace({ 1, 0 });
        float pixels = a.getDistance(b) * CCEGLView::get()->getScaleX();
        return pixels > 0 ? 1 / pixels : 1;
    }
}

std::vector<picker::Candidate> picker::atPoint(
    LevelEditorLayer* editor, CCPoint const& point, CCArray* boxHits
) {
    struct Found {
        GameObject* object;
        Hit hit;
        DrawOrder order;
        float area = 0; // only for hollow hits
    };
    std::vector<Found> found;

    CCNode* layer = editor->m_objectLayer;
    float radius = NEAR_PIXELS * layerUnitsPerPixel(layer);
    CCRect around { point.x - radius, point.y - radius, radius * 2, radius * 2 };
    bool hollow = Mod::get()->getSettingValue<bool>("hollow");

    std::unordered_set<GameObject*> boxOnly;
    for (auto object : CCArrayExt<GameObject*>(boxHits)) boxOnly.insert(object);

    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) {
        // Objects outside the screen have no parent, but the game's boxes may still reach here.
        if (!object->getParent()) {
            boxOnly.erase(object);
            continue;
        }
        if (!editor->validGroup(object, true)) continue;

        Found best { object, Hit::None, {} };
        bool hasSprite = forEachSprite(object, layer, around, [&](Sprite const& sprite) {
            auto hit = Hit::None;
            if (object->isVisible()) {
                if (sprite.isOpaqueAt(point)) hit = Hit::Visible;
                for (int i = 0; hit == Hit::None && i < 16; i++) {
                    float angle = i * 0.7853982f;
                    float distance = i < 8 ? radius : radius / 2;
                    CCPoint offset { std::cos(angle) * distance, std::sin(angle) * distance };
                    if (sprite.isOpaqueAt(point + offset)) hit = Hit::Near;
                }
            }
            if (hit == Hit::None) {
                if (!hollow || !sprite.outlineTouches({ point })) return;
                hit = Hit::Hollow;
                best.area = std::max(best.area, sprite.outlineArea());
            }
            if (hit > best.hit) return;
            auto order = drawOrder(sprite.node, layer);
            if (hit < best.hit || drawnBefore(best.order, order)) {
                best.hit = hit;
                best.order = std::move(order);
            }
        });
        if (hasSprite) boxOnly.erase(object);
        else if (hollow && boxOnly.contains(object)) best.hit = Hit::Hollow;
        if (best.hit != Hit::None) found.push_back(std::move(best));
    }

    std::stable_sort(found.begin(), found.end(), [](Found const& a, Found const& b) {
        if (a.hit != b.hit) return a.hit < b.hit;
        // Large objects must not get in the way of the small one that was meant.
        if (a.hit == Hit::Hollow && a.area != b.area) return a.area < b.area;
        return drawnBefore(b.order, a.order);
    });

    std::vector<Candidate> result;
    for (auto const& f : found) result.push_back({ f.object, f.hit });
    return result;
}

std::vector<GameObject*> picker::inRect(
    LevelEditorLayer* editor, CCRect const& rect, bool ignoreLayers
) {
    CCNode* layer = editor->m_objectLayer;
    std::vector<GameObject*> visible, hollow;

    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) {
        if (!ignoreLayers && !editor->validGroup(object, true)) continue;

        bool touched = false, outlined = false;
        bool hasSprite = forEachSprite(object, layer, rect, [&](Sprite const& sprite) {
            if (touched) return;
            touched = touchesRect(sprite, rect);
            outlined = outlined || sprite.outlineTouches({
                { rect.getMinX(), rect.getMinY() }, { rect.getMaxX(), rect.getMinY() },
                { rect.getMaxX(), rect.getMaxY() }, { rect.getMinX(), rect.getMaxY() }
            });
        });
        if (touched) visible.push_back(object);
        else if (outlined || (!hasSprite && rect.containsPoint(object->getPosition()))) {
            hollow.push_back(object);
        }
    }

    if (visible.empty() && Mod::get()->getSettingValue<bool>("hollow")) return hollow;
    return visible;
}
