#pragma once

// Geode v6 replaced std::filesystem with its own path type in its API.
// These helpers let the rest of the mod keep using std::filesystem::path internally.

#include <Geode/Geode.hpp>
#include <filesystem>
#include <string>
#include <type_traits>

namespace pathutil {
    // Turn "some path-like type" into a UTF-8 std::string, whichever API it offers.
    template <class P>
    inline std::string toString(P const& p) {
        if constexpr (requires { std::string(p.string()); }) {
            return std::string(p.string());
        } else if constexpr (requires { std::string(p.c_str()); }) {
            return std::string(p.c_str());
        } else if constexpr (requires { std::string(p.native()); }) {
            return std::string(p.native());
        } else if constexpr (requires { std::string(p); }) {
            return std::string(p);
        } else {
            return fmt::format("{}", p);
        }
    }
}

// Geode path (any type) -> std::filesystem::path
template <class P>
inline std::filesystem::path toStdPath(P const& p) {
    if constexpr (std::is_convertible_v<P const&, std::filesystem::path>) {
        return std::filesystem::path(p);
    } else {
        std::string s = pathutil::toString(p);
        return std::filesystem::path(std::u8string(s.begin(), s.end()));
    }
}

// std::filesystem::path -> UTF-8 std::string (no exceptions on odd characters)
inline std::string toUtf8(std::filesystem::path const& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}
