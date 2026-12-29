// Every control shares the v0.7.4 footer layout policy. Keep older test
// target name so downstream build scripts continue to work.
#include "PnordeFooterGeometry.h"
#include <array>
#include <iostream>
using namespace PnordeFooterGeometry;
static bool intersects(Rect a,Rect b) {
    return a.x < b.right() && b.x < a.right() &&
           a.y < b.bottom() && b.y < a.bottom();
}
int main() {
    for (int w : std::array<int,9>{800,900,1024,1200,1259,1260,1516,1720,2800})
    for (int h : std::array<int,5>{760,800,980,1080,1620})
    for (bool hppd : {false,true}) {          // v0.24.0: HPPD has a place only when it is shown
        const auto L=compute(w,h,hppd);
        const Rect items[]={L.midi,L.refresh,L.save,L.load,L.folder,
                            L.generate,L.pause,L.reset,L.zoom,L.settings,L.credit,L.dim,L.theme,
                            L.output,L.express,L.keys,L.withDaw,L.holdKey,L.stop,L.help,hppd?L.hppd:Rect{0,0,0,0}};
        for (auto r:items)
            if (r.x<0||r.y<0||r.right()>w||r.bottom()>h) return 1;
        for (unsigned i=0;i<sizeof(items)/sizeof(items[0]);++i)
        for (unsigned j=i+1;j<sizeof(items)/sizeof(items[0]);++j)
            if (intersects(items[i],items[j])) {
                std::cerr << "Overlap " << w << "x" << h << " items " << i << "," << j << "\n";
                return 1;
            }
        if (L.zoom.right()+5!=L.settings.x) return 1;
        if (hppd!=(L.hppd.w>0)||L.theme.w<30||L.theme.right()!=L.settings.right()) return 1;
        if (L.stacked) {
            // v0.25.1: a narrow window leaves out the switches of the playback, DIR and "?"
            if (L.folder.w||L.withDaw.w||L.holdKey.w||L.stop.w||L.help.w||L.reset.y<=L.pause.y) return 1;
        }
        // v0.25.1: KEYS is the biggest button of its row, EXPRESS stands under it, save and load are small
        if (L.express.x!=L.keys.x||L.express.y<=L.keys.y||L.keys.w*L.keys.h<=L.save.w*L.save.h||L.save.w>=L.generate.w) return 1;
        // v0.7.9: the credit is a 2-row lockup on the right margin.
        if (L.credit.y > L.save.y || L.credit.bottom() < L.generate.bottom()) return 1;
    }
    std::cout << "PASS footer layout v0.7.4 at 45 window sizes\n";
}
