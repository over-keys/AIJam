#include "../src/Roles.h"
#include <cassert>
int main(){
    constexpr std::string_view expected[]={"masked","bass","drums","bass+drums","other","bass+other","drums+other","bass+drums+other"};
    for(int i=0;i<8;++i){assert(jam::validRoleMask(i)==static_cast<unsigned>(i));assert(jam::roleToken(static_cast<unsigned>(i))==expected[i]);}
    assert(jam::roleToken(jam::defaultRoleMask)=="drums");
    assert(jam::validRoleMask(-1)==jam::defaultRoleMask&&jam::validRoleMask(8)==jam::defaultRoleMask);
}
