#include "AlphaMask.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

using namespace geode::prelude;

namespace {
    using Key = std::tuple<GLuint, int, int, int, int>;
    std::map<Key, AlphaMask> s_cache;
    size_t s_cachedBytes = 0;
    constexpr size_t MAX_CACHED_BYTES = 64 * 1024 * 1024;

    std::vector<AlphaMask::Texel> readTexels(GLuint texture, int x, int y, int width, int height) {
        std::vector<AlphaMask::Texel> texels;

        GLint previous = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
        GLuint buffer = 0;
        glGenFramebuffers(1, &buffer);
        glBindFramebuffer(GL_FRAMEBUFFER, buffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4);
            glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            texels.resize(static_cast<size_t>(width) * height);
            for (size_t i = 0; i < texels.size(); i++) {
                auto p = &pixels[i * 4];
                texels[i] = { p[3], std::max({ p[0], p[1], p[2] }) };
            }
        }

        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
        glDeleteFramebuffers(1, &buffer);
        return texels;
    }

    float cross(CCPoint const& a, CCPoint const& b, CCPoint const& c) {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    }

    void findOutline(AlphaMask& mask) {
        // The first and last visible texel of each row are enough. Going down the rows with
        // sorted ends gives both halves of the hull (Andrew's monotone chain, along y).
        std::vector<CCPoint> left, right;
        auto add = [](std::vector<CCPoint>& chain, CCPoint const& point, float side) {
            while (chain.size() >= 2 && cross(chain[chain.size() - 2], chain.back(), point) * side <= 0) {
                chain.pop_back();
            }
            chain.push_back(point);
        };
        for (int y = mask.y; y < mask.y + mask.height; y++) {
            int first = mask.x, last = mask.x + mask.width - 1;
            while (first <= last && mask.at(first, y).alpha < AlphaMask::MIN_ALPHA) first++;
            while (last >= first && mask.at(last, y).alpha < AlphaMask::MIN_ALPHA) last--;
            if (first > last) continue;
            for (int edge : { y, y + 1 }) {
                add(left, ccp(first, edge), -1);
                add(right, ccp(last + 1, edge), 1);
            }
        }
        mask.outline = std::move(right);
        mask.outline.insert(mask.outline.end(), left.rbegin(), left.rend());

        auto const& o = mask.outline;
        for (size_t i = 0; i < o.size(); i++) {
            auto const& next = o[(i + 1) % o.size()];
            mask.outlineArea += (o[i].x * next.y - o[i].y * next.x) / 2;
        }
        mask.outlineArea = std::abs(mask.outlineArea);
    }
}

AlphaMask const& AlphaMask::get(CCTexture2D* texture, int x, int y, int width, int height) {
    Key key { texture->getName(), x, y, width, height };
    if (auto it = s_cache.find(key); it != s_cache.end()) return it->second;

    if (s_cachedBytes > MAX_CACHED_BYTES) clearCache();
    AlphaMask mask { x, y, width, height, readTexels(texture->getName(), x, y, width, height) };
    findOutline(mask);
    s_cachedBytes += mask.texels.size() * sizeof(Texel);
    return s_cache.emplace(key, std::move(mask)).first->second;
}

void AlphaMask::clearCache() {
    s_cache.clear();
    s_cachedBytes = 0;
}
