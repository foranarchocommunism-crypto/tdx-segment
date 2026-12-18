#include "PluginTCalcFunc.h"
#include "tdx_segment/tdx_segment.hpp"
#include <algorithm>
#include <atomic>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 1;
    auto dll = LoadLibraryW(argv[1]);
    if (!dll) return 2;
    auto reg = reinterpret_cast<pRegisterPluginFUNC>(GetProcAddress(dll, "RegisterTdxFunc"));
    PluginTCalcFuncInfo* table = nullptr;
    if (!reg || !reg(&table) || !table || table->nFuncMark != 1) return 3;
    auto run = table->pCallFunc;
    std::atomic<bool> ok{true};
    auto exercise = [&](int seed) {
        std::vector<float> m(16400), h(m.size()), l(m.size()), out(m.size());
        for (int i=0; i<16400; ++i) {
            l[i] = float(seed + (i % 23));
            h[i] = l[i] + 30;
            if (i<128 && i%4==0) m[i] = i%8==0 ? -1.f : 1.f;
        }
        auto check = [&](int n, bool alias=false) {
            auto ref = tdx_segment::CalculateSegmentEventsV1({n,m.data(),h.data(),l.data()});
            auto copy = h;
            auto dest = alias ? copy.data() : out.data();
            if (!alias) std::fill_n(dest,n,-1.f);
            run(n,dest,m.data(),copy.data(),l.data());
            if (!std::equal(ref.event_mask.begin(),ref.event_mask.end(),dest)) ok=false;
        };
        for (int i=0;i<64;++i) {
            check(128); check(130,true); check(125); check(124);
            h[126]+=1; check(128);
            l[126]=h[126]+1; check(128); l[126]=0;
            m[129]=std::numeric_limits<float>::quiet_NaN(); check(130); m[129]=0;
            h[128]=std::numeric_limits<float>::infinity(); check(129); h[128]=90;
            m[128]=-1; check(129); m[128]=0;
            h[44]+=1; check(130); l[21]+=0.125f; check(130);
            m[36]=0; check(130); m[36]=1; check(130);
        }
        check(16384); check(16385);
    };
    exercise(0);
    std::vector<std::thread> workers;
    for (int i=1;i<=4;++i) workers.emplace_back(exercise, 100*i);
    for (auto& t:workers) t.join();
    FreeLibrary(dll);
    if (!ok) return 4;
    std::cout << "Tail, historical edits, invalid input, aliasing and contention passed.\n";
}
