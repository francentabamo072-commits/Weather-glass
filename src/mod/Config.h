#pragma once

#include <string>
#include <string_view>

#include <pl/Config.hpp>

namespace weather_glass {

struct ModConfig {
    int version = 1;
    bool enabled = true;
    std::string message = "Weather Glass is ready";
};

nlohmann::json makeDefaultConfigJson();
nlohmann::json makeConfigSchemaJson();

} // namespace weather_glass

template <> struct pl::config::Schema<weather_glass::ModConfig> {
    static constexpr std::string_view title = "Weather Glass Config";
    static constexpr std::string_view description = {};

    static constexpr FieldSchema field(std::string_view name) {
        if (name == "version")
            return {.title = "Version", .readOnly = true};
        if (name == "enabled")
            return {.title = "Enabled", .description = "Turns weather_glass behavior on or off."};
        if (name == "message")
            return {.title = "Message", .description = "Message written when the mod is enabled."};
        return {};
    }
};
