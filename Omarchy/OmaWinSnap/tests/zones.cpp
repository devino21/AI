#include "../zones.hpp"
#include <cassert>
#include <iostream>

using namespace snap;

int main() {
    // Three lower panels with a fourth above the center one.
    const CBox center{5120,0,2560,1440}, above{5120,-1440,2560,1440};
    const CBox work{5120,26,2560,1414};
    assert(edge(center,{5120,125}) == left);
    assert(edge(center,{7679,125}) == right);
    assert(edge(center,{5150,5}) == tl);
    assert(edge(center,{7679,8}) == tr);
    assert(edge(center,{5120,1439}) == bl);
    assert(edge(center,{7630,1439}) == br);
    assert(edge(center,{6420,0}) == full);
    assert(!edge(center,{6420,1439}));
    assert(!edge(center,{7000,700}));
    assert(!edge(center,{7680,800}));
    assert(!edge(above,{5120,0}));
    assert(edge(above,{5120,-1}) == bl);
    assert(!edge(center,{5120,-1}));
    assert(left.in(work) == CBox(5120,26,1280,1414));
    assert(br.in(work) == CBox(6400,733,1280,707));

    for (CBox area : {work, CBox(-1537,-800,1537,853), CBox(0,26,900,1574)}) {
        const Picker picker(area);
        int cells = 0;
        picker.cells([&](int, Zone, const CBox& cell) {
            assert(inside(picker.panel,cell.middle()));
            assert(picker.show(cell.middle(),true,false));
            ++cells;
        });
        assert(cells == 16);
        for (auto& layout : layouts) {
            double total = 0;
            for (int i = 0; i < 4 && layout[i].w; ++i) {
                auto box = layout[i].in(area);
                total += box.w * box.h;
                for (int j = 0; j < i; ++j)
                    assert(box.intersection(layout[j].in(area)).empty());
            }
            assert(total == area.w * area.h);
        }
    }
    std::cout << "Snap zones passed\n";
}
