#include "AlphaMask.hpp"
#include <algorithm>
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
}

AlphaMask const& AlphaMask::get(CCTexture2D* texture, int x, int y, int width, int height) {
    Key key { texture->getName(), x, y, width, height };
    if (auto it = s_cache.find(key); it != s_cache.end()) return it->second;

    if (s_cachedBytes > MAX_CACHED_BYTES) clearCache();
    AlphaMask mask { x, y, width, height, readTexels(texture->getName(), x, y, width, height) };
    s_cachedBytes += mask.texels.size() * sizeof(Texel);
    return s_cache.emplace(key, std::move(mask)).first->second;
}

void AlphaMask::clearCache() {
    s_cache.clear();
    s_cachedBytes = 0;
}
