#include "../src/GenerationSettings.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <set>
int main(){
    using namespace jam;
    GenerationSettings g;
    const std::array<std::string,5> expected{{"1.4","0.6","3.6","1.0","30"}};
    for(size_t i=0;i<generationSpecs.size();++i){
        auto& s=generationSpecs[i];
        assert(g.option(i)==expected[i]);
        assert(GenerationSettings::toPosition(i,g.value(i))==.5);
        assert(GenerationSettings::fromPosition(i,.5)==g.value(i));
        assert(GenerationSettings::fromPosition(i,0)==double(s.min)/s.divisor);
        assert(GenerationSettings::fromPosition(i,1)==double(s.max)/s.divisor);
        for(int n=s.min;n<=s.max;n+=s.step){
            const auto v=double(n)/s.divisor;
            const double p=GenerationSettings::toPosition(i,v);
            assert(p>=0&&p<=1);
            g.set(i,GenerationSettings::fromPosition(i,p));assert(g.units[i]==n);
        }
        g.set(i,-10000);assert(g.units[i]==s.min);
        g.set(i,10000);assert(g.units[i]==s.max);
        g.set(i,std::numeric_limits<double>::quiet_NaN());assert(g.units[i]==s.initial);
        g.set(i,std::numeric_limits<double>::infinity());assert(g.units[i]==s.initial);
        g.units[i]=std::numeric_limits<int>::max();assert(g.value(i)==double(s.max)/s.divisor);
        g.set(i,double(s.initial)/s.divisor);assert(g.option(i)==expected[i]);
    }
    std::set<std::string> names;
    for(auto& s:builtinStyles){assert(*s.name&&*s.prompt);assert(names.insert(s.name).second);}
    for(auto name:{"Jazz / Swing","Jazz / Bossa Nova","Jazz / Ballad","Jazz / Latin","Jazz / Waltz"})assert(names.count(name));
    std::cout<<"PASS: default midpoint, every allowed step, limits, round-trip mapping, invalid values, option formatting, unique built-in styles\n";
}
