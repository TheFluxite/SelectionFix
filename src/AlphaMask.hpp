#pragma once
#include <Geode/Geode.hpp>
#include <vector>

// Alpha and brightness of the part of a texture that one sprite shows, read back from the GPU
// so that texture packs and generated textures just work.
struct AlphaMask {
    int x = 0, y = 0, width = 0, height = 0; // texels
    struct Texel { uint8_t alpha, brightness; };
    std::vector<Texel> texels;               // empty: could not be read, counts as solid
    std::vector<cocos2d::CCPoint> outline;   // convex hull of the picture, in texels
    float outlineArea = 0;

    Texel at(int tx, int ty) const {
        tx -= x;
        ty -= y;
        if (tx < 0 || ty < 0 || tx >= width || ty >= height) return { 0, 0 };
        return texels.empty() ? Texel { 255, 255 } : texels[static_cast<size_t>(ty) * width + tx];
    }

    static constexpr int MIN_ALPHA = 16;     // of 255, fainter is invisible

    static AlphaMask const& get(cocos2d::CCTexture2D* texture, int x, int y, int width, int height);
    static void clearCache();
};
