#include "PluginTCalcFunc.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
#include <cstring>
#include <limits>

struct Sample { int n; std::vector<float> in; };
int wmain(int argc, wchar_t** argv) {
    if (argc < 5) return 1;
    FILE* file = nullptr;
    if (_wfopen_s(&file,argv[1],L"rb")) return 2;
    std::vector<Sample> cases;
    int n, limit = _wtoi(argv[2]), rounds = _wtoi(argv[3]);
    int maximum=0;
    long long bars=0;
    while (int(cases.size()) < limit && fread(&n,4,1,file)==1) {
        if (n<1 || n>1000000) return 3;
        Sample s{n, std::vector<float>(3*n)};
        if (fread(s.in.data(),4,s.in.size(),file)!=s.in.size()) return 4;
        cases.push_back(std::move(s));
        maximum=std::max(n,maximum);
        bars+=n;
    }
    fclose(file);
    if (cases.empty()) return 5;
    std::vector<pPluginFUNC> funcs;
    for(int i=4;i<argc;++i){
        auto h = LoadLibraryW(argv[i]);
        if (!h) return 6;
        auto reg=reinterpret_cast<pRegisterPluginFUNC>(GetProcAddress(h,"RegisterTdxFunc"));
        PluginTCalcFuncInfo* t=nullptr;
        if(!reg || !reg(&t) || !t || t->nFuncMark!=1 || !t->pCallFunc)return 7;
        funcs.push_back(t->pCallFunc);
    }
    std::vector<float> out(maximum), expected(maximum);
    auto call=[&](size_t j, Sample& s) {
        float* x=s.in.data();
        funcs[j](s.n,out.data(),x,x+s.n,x+2*s.n);
    };
    for(auto& s:cases){
        for(size_t j=0;j<funcs.size();++j){
            std::fill_n(out.begin(),s.n,-1.f);
            call(j,s);
            if(!j){
                std::copy_n(out.begin(),s.n,expected.begin());
                for(int i=0;i<s.n;++i)if(!(out[i]>=0 && out[i]<64))return 8;
            }else if(memcmp(out.data(),expected.data(),4*s.n))return 9;
        }
    }
    printf("cases,%zu,bars,%lld\n",cases.size(),bars);
    printf("round,dll,workload,us_per_call\n");
    for(int r=0;r<rounds;++r)for(size_t k=0;k<funcs.size();++k){
        const size_t j=(r+k)%funcs.size();
        for(int mode=0;mode<3;++mode){
            const auto start=std::chrono::steady_clock::now();
            size_t count=0;
            if(!mode){
                for(auto& s:cases){call(j,s);++count;}
            }else{
                for(size_t i=0;i<cases.size();i+=16){
                    auto& s=cases[i];
                    float& h=s.in[2*s.n-1];
                    const float old=h;
                    for(int z=0;z<8;++z){
                        if(mode==2)h=(z%2?old:std::nextafter(old,std::numeric_limits<float>::infinity()));
                        call(j,s);++count;
                    }
                    h=old;
                }
            }
            auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
            printf("%d,%zu,%s,%.4f\n",r,j,mode==0?"mixed":mode==1?"repeat":"last_high",us/count);
            fflush(stdout);
        }
    }
}
