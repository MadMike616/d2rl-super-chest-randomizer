#pragma once

#include <toml++/toml.hpp>

#include <string>
#include <string_view>

namespace Settings {

struct LootStyles {
    unsigned nativePercent{50};
    unsigned individualPercent{50};
};

inline bool Parse(std::string_view text, LootStyles& output, std::string& error) {
    try {
        const auto document = toml::parse(text);
        const auto* node = document.get("loot_styles");
        if (!node) { output = {}; return true; } // Legacy IHT-only configuration.
        const auto* styles = node->as_table();
        if (!styles) { error = "[loot_styles] must be a table."; return false; }
        const auto* native = styles->get("native_percent");
        const auto* individual = styles->get("individual_percent");
        if (!native || !individual || !native->is_integer() || !individual->is_integer()) {
            error = "native_percent and individual_percent must both be integers.";
            return false;
        }
        const auto n = native->as_integer()->get();
        const auto i = individual->as_integer()->get();
        if (n < 0 || n > 100 || i < 0 || i > 100 || n + i != 100) {
            error = "native_percent and individual_percent must each be 0..100 and add up to 100.";
            return false;
        }
        output = {static_cast<unsigned>(n), static_cast<unsigned>(i)};
        return true;
    } catch (const toml::parse_error& parseError) {
        error = "Invalid TOML: ";
        error.append(parseError.description());
        return false;
    }
}

} // namespace Settings
