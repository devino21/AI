#pragma once
#include "zones.hpp"
#include <limits>
#include <span>
#include <string_view>

// What each arrow key does, kept free of compositor state so it can be tested.
namespace snap {
enum class Direction { left, right, up, down };

inline std::optional<Direction> direction(std::string_view name) {
    if (name == "left") return Direction::left;
    if (name == "right") return Direction::right;
    if (name == "up") return Direction::up;
    if (name == "down") return Direction::down;
    return {};
}

struct Placement {
    bool maximized = false;
    std::optional<Zone> zone; // Neither: the window has its own size and place.
    bool operator==(const Placement&) const = default;
};

// The state to end up in, and whether that is on the next screen over.
struct Step {
    Placement to;
    bool cross = false;
    bool operator==(const Step&) const = default;
};

// Left and right walk through the halves, or the quarters when the window is
// in one, and carry on to the next screen. Up climbs bottom quarter, half, top
// quarter, maximized, screen above. Down comes back the same way and ends at
// the window's own size, then the screen below.
inline Step step(const Placement& from, Direction dir) {
    constexpr Placement maximized{true, {}}, own{};
    const auto snapped = [](Zone zone) { return Placement{false, zone}; };
    const auto z = from.maximized ? std::nullopt : from.zone;
    const bool column = z && z->w == 3 && (z->x == 0 || z->x == 3);
    const bool onLeft = column && z->x == 0;

    if (dir == Direction::left || dir == Direction::right) {
        const bool goLeft = dir == Direction::left;
        if (!column) return {snapped(goLeft ? left : right)};
        return {snapped({onLeft ? 3 : 0, z->y, 3, z->h}), onLeft == goLeft};
    }
    const Zone half = onLeft ? left : right, top = onLeft ? tl : tr, bottom = onLeft ? bl : br;
    if (dir == Direction::up) {
        if (from.maximized) return {maximized, true};
        if (!column || *z == top) return {maximized};
        return {snapped(*z == bottom ? half : top)};
    }
    if (from.maximized) return {own};
    if (!z) return {own, true};
    if (!column || *z == bottom) return {own};
    return {snapped(*z == top ? half : bottom)};
}

// The next screen in a direction: one directly beside this one if possible,
// else the nearest diagonal. Left and right wrap around, so a row of screens
// is a loop. Returns `from` when there is nowhere else to go.
inline size_t nextScreen(std::span<const CBox> screens, size_t from, Direction dir, Vector2D center) {
    const bool sideways = dir == Direction::left || dir == Direction::right;
    const bool back = dir == Direction::left || dir == Direction::up;
    struct Span { double lo, hi; };
    const auto along  = [&](const CBox& b) { return sideways ? Span{b.x, b.x + b.w} : Span{b.y, b.y + b.h}; };
    const auto across = [&](const CBox& b) { return sideways ? Span{b.y, b.y + b.h} : Span{b.x, b.x + b.w}; };
    const auto apart  = [](Span a, Span b) { return std::max({0., a.lo - b.hi, b.lo - a.hi}); };
    const auto here = along(screens[from]), side = across(screens[from]);
    const double at = sideways ? center.y : center.x;

    const auto nearest = [&](bool backward, bool farthest) {
        constexpr double none = std::numeric_limits<double>::infinity();
        std::array<double,3> best{none, none, none};
        size_t found = from;
        for (size_t i = 0; i < screens.size(); ++i) {
            const auto a = along(screens[i]), c = across(screens[i]);
            // Touching screens share a boundary. Allow for rounded scales.
            if (i == from || (backward ? a.hi > here.lo + 1 : a.lo < here.hi - 1)) continue;
            const bool beside = std::min(c.hi, side.hi) - std::max(c.lo, side.lo) > 1;
            const double gap = apart(a, here) + (beside ? 0 : apart(c, side));
            const std::array<double,3> rank{beside ? 0. : 1., farthest ? -gap : gap, apart(c, {at, at})};
            if (rank < best) best = rank, found = i;
        }
        return found;
    };
    const auto next = nearest(back, false);
    return next == from && sideways ? nearest(!back, true) : next;
}

// A client box for a zone. A window that can't take the zone's size keeps its
// limit and sits against the zone's outer edges, always within the screen.
inline CBox settle(Zone zone, const CBox& box, const CBox& work, Vector2D lo, Vector2D hi) {
    const auto limit = [](double want, double min, double max) {
        if (max > 0) want = std::min(want, max);
        return std::max({1., want, min});
    };
    const auto place = [](double pos, double size, double got, bool start, bool end, double from, double room) {
        if (end && !start) pos += size - got;
        else if (start == end) pos += std::round((size - got) / 2);
        return std::max(from, std::min(pos, from + room - got));
    };
    const Vector2D size{limit(box.w, lo.x, hi.x), limit(box.h, lo.y, hi.y)};
    return {place(box.x, box.w, size.x, zone.x == 0, zone.x + zone.w == 6, work.x, work.w),
            place(box.y, box.h, size.y, zone.y == 0, zone.y + zone.h == 2, work.y, work.h), size.x, size.y};
}

// The same relative spot on another screen, shrunk only if it has to be.
inline CBox carry(const CBox& box, const CBox& from, const CBox& to, Vector2D lo) {
    if (from == to) return box;
    const auto axis = [](double pos, double size, double a, double al, double b, double bl, double min) {
        const double got = std::max(min, std::min(size, bl));
        const double slack = al - size;
        const double share = slack > 0 ? std::clamp((pos - a) / slack, 0., 1.) : 0.;
        return std::array<double,2>{std::round(b + std::max(0., bl - got) * share), got};
    };
    const auto x = axis(box.x, box.w, from.x, from.w, to.x, to.w, lo.x);
    const auto y = axis(box.y, box.h, from.y, from.h, to.y, to.h, lo.y);
    return {x[0], y[0], x[1], y[1]};
}
}
