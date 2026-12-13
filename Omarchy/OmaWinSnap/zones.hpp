#pragma once
#include <hyprutils/math/Box.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace snap {
using Hyprutils::Math::CBox;
using Hyprutils::Math::Vector2D;

// All hit tests use logical desktop coordinates. Keep rectangles half-open
// so a pointer on a shared edge belongs to exactly one output.
inline bool inside(const CBox& box, Vector2D p) {
    return p.x >= box.x && p.x < box.x + box.w && p.y >= box.y && p.y < box.y + box.h;
}

// Six columns express both halves and thirds. Round the shared boundaries
// once so two adjacent windows fit even on odd-sized or scaled monitors.
struct Zone {
    int x, y, w, h;
    bool operator==(const Zone&) const = default;

    CBox in(const CBox& box) const {
        const auto col = [&](int i) { return std::round(box.x + box.w * i / 6); };
        const auto row = [&](int i) { return std::round(box.y + box.h * i / 2); };
        return {col(x), row(y), col(x + w) - col(x), row(y + h) - row(y)};
    }
};

constexpr Zone full{0,0,6,2}, left{0,0,3,2}, right{3,0,3,2};
constexpr Zone tl{0,0,3,1}, tr{3,0,3,1}, bl{0,1,3,1}, br{3,1,3,1};
constexpr Zone first{0,0,2,2}, middle{2,0,2,2}, last{4,0,2,2};
constexpr Zone wideLeft{0,0,4,2}, wideRight{2,0,4,2};
constexpr std::array<std::array<Zone,4>,6> layouts{{
    {left, right}, {wideLeft, last}, {first, wideRight},
    {first, middle, last}, {left, tr, br}, {tl, tr, bl, br}
}};

inline std::optional<Zone> edge(const CBox& output, Vector2D p) {
    if (!inside(output, p)) return {};
    const double l = p.x - output.x, r = output.w - l;
    const double t = p.y - output.y, b = output.h - t;
    constexpr double strip = 20, corner = 84;
    if (std::min(l, r) <= strip || (std::min(l, r) <= corner && std::min(t, b) <= strip)) {
        if (t <= corner) return l < r ? tl : tr;
        if (b <= corner) return l < r ? bl : br;
        return l < r ? left : right;
    }
    if (t <= strip) return full;
    return {};
}

struct Picker {
    CBox panel;
    double width;

    explicit Picker(const CBox& work) {
        width = std::clamp(std::floor((work.w - 120) / layouts.size()), 48., 86.);
        const double w = layouts.size() * (width + 14) + 14;
        panel = {std::round(work.x + (work.w - w) / 2), work.y + 12, w, 84};
    }

    bool show(Vector2D p, bool open, bool atTop) const {
        return p.x >= panel.x - 12 && p.x < panel.x + panel.w + 12 &&
               (atTop || (open && p.y < panel.y + panel.h + 10));
    }

    template<class Fn> void cells(Fn fn) const {
        int index = 0;
        for (auto& diagram : layouts) {
            const CBox tile{panel.x + 14 + index * (width + 14), panel.y + 14, width, 56};
            for (auto zone : diagram)
                if (zone.w) fn(index, zone, zone.in(tile));
            ++index;
        }
    }
};
}
