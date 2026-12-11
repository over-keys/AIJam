#pragma once
#include <string_view>
namespace jam {
inline constexpr unsigned defaultRoleMask=2u; // Drums
// Canonical audio.cpp target_role tokens. The three bits are independent.
inline constexpr std::string_view roleToken(unsigned bits) noexcept {
    constexpr std::string_view tokens[]={"masked","bass","drums","bass+drums","other","bass+other","drums+other","bass+drums+other"};
    return tokens[bits&7u];
}
inline constexpr unsigned validRoleMask(int bits) noexcept {
    return bits >= 0 && bits <= 7 ? static_cast<unsigned>(bits) : defaultRoleMask;
}
}
