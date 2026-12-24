#include "../moves.hpp"
#include <cassert>
#include <iostream>
#include <vector>

using namespace snap;
using enum Direction;

int main() {
    const Placement own{}, maxed{true, {}};
    const auto in = [](Zone z) { return Placement{false, z}; };

    // One screen: every press from the window's own size.
    assert((step(own, Direction::left) == Step{in(snap::left)}));
    assert((step(own, Direction::right) == Step{in(snap::right)}));
    assert((step(own, up) == Step{maxed}));
    assert((step(own, down) == Step{own, true}));

    // Up climbs and down comes back the same way, on both sides.
    for (auto [half, top, bottom] : {std::array{snap::left, tl, bl}, std::array{snap::right, tr, br}}) {
        assert((step(in(bottom), up) == Step{in(half)}));
        assert((step(in(half), up) == Step{in(top)}));
        assert((step(in(top), up) == Step{maxed}));
        assert((step(in(top), down) == Step{in(half)}));
        assert((step(in(half), down) == Step{in(bottom)}));
        assert((step(in(bottom), down) == Step{own}));
    }
    assert((step(maxed, up) == Step{maxed, true}));
    assert((step(maxed, down) == Step{own}));
    assert((step(maxed, Direction::left) == Step{in(snap::left)}));

    // Sideways keeps the height, and crosses only from the outer side.
    assert((step(in(snap::left), Direction::right) == Step{in(snap::right)}));
    assert((step(in(snap::left), Direction::left) == Step{in(snap::right), true}));
    assert((step(in(snap::right), Direction::right) == Step{in(snap::left), true}));
    assert((step(in(tl), Direction::left) == Step{in(tr), true}));
    assert((step(in(br), Direction::right) == Step{in(bl), true}));
    assert((step(in(br), Direction::left) == Step{in(bl)}));

    // Thirds from the layout picker join in at the nearest step.
    for (Zone third : {first, middle, last, wideLeft, wideRight}) {
        assert((step(in(third), Direction::left) == Step{in(snap::left)}));
        assert((step(in(third), Direction::right) == Step{in(snap::right)}));
        assert((step(in(third), up) == Step{maxed}));
        assert((step(in(third), down) == Step{own}));
    }

    // Three screens in a row with a fourth above the center one.
    const std::vector<CBox> desk{{2560,0,2560,1440}, {5120,0,2560,1440}, {7680,0,2560,1440}, {5120,-1440,2560,1440}};
    const auto go = [&](size_t from, Direction dir) { return nextScreen(desk, from, dir, desk[from].middle()); };
    assert(go(0, Direction::right) == 1 && go(1, Direction::right) == 2 && go(2, Direction::right) == 0);
    assert(go(0, Direction::left) == 2 && go(2, Direction::left) == 1 && go(1, Direction::left) == 0);
    assert(go(1, up) == 3 && go(3, down) == 1);
    assert(go(3, Direction::left) == 0 && go(3, Direction::right) == 2); // Diagonals, as nothing is level with it.
    assert(go(0, up) == 3 && go(2, up) == 3);
    assert(go(3, up) == 3 && go(0, down) == 0 && go(1, down) == 1); // Up and down don't wrap.

    // Every screen can be reached from every other one.
    for (size_t start = 0; start < desk.size(); ++start) {
        std::vector<size_t> seen{start};
        for (size_t i = 0; i < seen.size(); ++i)
            for (auto dir : {Direction::left, Direction::right, up, down})
                if (auto n = go(seen[i], dir); std::ranges::find(seen, n) == seen.end()) seen.push_back(n);
        assert(seen.size() == desk.size());
    }

    // One screen wraps onto itself. Two stacked beside a tall one: the level
    // the window is on decides.
    const std::vector<CBox> alone{{0,0,1920,1080}};
    for (auto dir : {Direction::left, Direction::right, up, down}) assert(nextScreen(alone, 0, dir, {5,5}) == 0);
    const std::vector<CBox> stack{{0,0,1440,2560}, {1440,0,1920,1280}, {1440,1280,1920,1280}};
    assert(nextScreen(stack, 0, Direction::right, {720,300}) == 1);
    assert(nextScreen(stack, 0, Direction::right, {720,2000}) == 2);
    // A fractional scale can leave neighbours a fraction of a pixel apart.
    const std::vector<CBox> scaled{{0,0,1706.67,960}, {1706,0,2560,1440}};
    assert(nextScreen(scaled, 0, Direction::right, {800,400}) == 1);
    assert(nextScreen(scaled, 1, Direction::left, {3000,400}) == 0);

    // Size limits: a calculator hugs its corner, and nothing leaves the screen.
    const CBox work{0,30,2560,1410};
    const auto box = [&](Zone z) { return z.in(work); };
    assert(settle(tl, box(tl), work, {}, {}) == box(tl));
    assert(settle(snap::left, box(snap::left), work, {400,500}, {400,500}) == CBox(0,485,400,500));
    assert(settle(tr, box(tr), work, {}, {400,500}) == CBox(2160,30,400,500));
    assert(settle(br, box(br), work, {}, {400,500}) == CBox(2160,940,400,500));
    assert(settle(br, box(br), work, {1600,900}, {}) == CBox(960,540,1600,900));
    assert(settle(snap::right, box(snap::right), work, {3000,2000}, {}) == CBox(0,30,3000,2000));

    // Carrying a free window keeps its corner in the corner.
    const CBox small{2560,0,1280,720};
    assert(carry({1560,440,1000,1000}, work, small, {}) == CBox(2840,0,1000,720));
    assert(carry({0,30,1000,600}, work, small, {}) == CBox(2560,0,1000,600));
    assert(carry(carry({700,300,800,600}, work, desk[1], {}), desk[1], work, {}) == CBox(700,300,800,600));
    assert(carry({-300,900,800,900}, work, work, {}) == CBox(-300,900,800,900)); // Staying put means exactly there.
    std::cout << "Keyboard moves passed\n";
}
