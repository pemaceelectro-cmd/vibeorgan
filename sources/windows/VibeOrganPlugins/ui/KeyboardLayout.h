#pragma once
#include <algorithm>
#include <vector>
namespace organ::ui {
struct Rect {
    float l, t, r, b;
    bool contains(float x, float y) const noexcept {
        return x >= l && x < r && y >= t && y < b;
    }
};
struct Key {
    Rect rect;
    int division, note;
    bool black;
};
inline bool isBlack(int note) noexcept {
    int p = note % 12;
    return p == 1 || p == 3 || p == 6 || p == 8 || p == 10;
}
// Absolute diatonic position, with accidentals centered between naturals.
inline float whitePosition(int note) noexcept {
    constexpr float pos[] = {0, .5f, 1, 1.5f, 2, 3, 3.5f, 4, 4.5f, 5, 5.5f, 6};
    return 7 * (note / 12) + pos[note % 12];
}
inline std::vector<Key> keyboard(Rect r, int division, int low, int high, bool pedal) {
    std::vector<Key> keys;
    if (low < 0 || high > 127 || low > high || r.r <= r.l || r.b <= r.t)
        return keys;
    const float start = whitePosition(low) - (isBlack(low) ? .32f : .5f);
    const float end = whitePosition(high) + (isBlack(high) ? .32f : .5f);
    const float scale = (r.r - r.l) / (end - start);
    for (int pass = 0; pass < 2; ++pass)
        for (int n = low; n <= high; ++n) {
            bool black = isBlack(n);
            if (black != (pass == 1))
                continue;
            float c = r.l + (whitePosition(n) - start) * scale;
            float half = scale * (black ? .32f : .5f),
                  gap = pedal && !black ? std::min(1.0f, scale * .08f) : 0.f;
            keys.push_back({{std::max(r.l, c - half + gap), r.t, std::min(r.r, c + half - gap),
                             black ? r.t + (r.b - r.t) * .62f : r.b},
                            division,
                            n,
                            black});
        }
    return keys;
}
inline const Key *hit(const std::vector<Key> &keys, float x, float y) noexcept {
    for (auto it = keys.rbegin(); it != keys.rend(); ++it)
        if (it->rect.contains(x, y))
            return &*it;
    return nullptr;
}
}
