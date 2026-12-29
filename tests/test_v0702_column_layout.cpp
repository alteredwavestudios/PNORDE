#include "PnordeChordColumns.h"
#include "PnordeProjectVersion.h"
#include <iostream>
#include <array>
#include <algorithm>
using namespace PnordeChordColumns;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " << #x << "\n"; return 1; } } while(0)
int main() {
    static_assert(PnordeProjectVersion::appBuild==706);
    static_assert(PnordeProjectVersion::schema==3);
    static_assert(PnordeProjectVersion::build==625);
    CHECK(valid(defaults));
    CHECK(!valid({{0,0,1,2,3}}));
    CHECK(!valid({{0,1,2,3,5}}));
    for(int from=0;from<count;++from) for(int to=0;to<count;++to) {
        Order order=defaults;
        auto result=move(order,from,to);
        CHECK(result==(from!=to));
        CHECK(valid(order));
        CHECK(order[static_cast<size_t>(to)]==defaults[static_cast<size_t>(from)]);
        CHECK(std::find(order.begin(),order.end(),Root)!=order.end());
    }
    CHECK(widthWeight(Root)==0);
    CHECK(widthWeight(Type)>0);
    CHECK(widthWeight(Voicing)>0);
    CHECK(widthWeight(Extensions)>0);
    std::cout<<"PASS v0.7.2 modular builder ordering / fixed narrow Root policy\n";
    return 0;
}
