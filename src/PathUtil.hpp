#pragma once

// Geode v6 replaced std::filesystem with its own path type in its API.
// These helpers let the rest of the mod keep using std::filesystem::path internally.

#include <Geode/Geode.hpp>
#include <filesystem>
#include <string>
#include <type_traits>

// Geode path (any type) -> std::filesystem::path
template <class P>
inline std::filesystem::path toStdPath(P const& p) {
    if constexpr (std::is_convertible_v<P const&, std::filesystem::path>) {
        return std::filesystem::path(p);
    } else {
        std::string s = geode::utils::string::pathToString(p);
        return std::filesystem::path(std::u8string(s.begin(), s.end()));
    }
}

// std::filesystem::path -> UTF-8 std::string (no exceptions on odd characters)
inline std::string toUtf8(std::filesystem::path const& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}
