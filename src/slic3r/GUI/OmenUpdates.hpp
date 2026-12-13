#pragma once

#include "OmenRelease.hpp"
#include <array>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <nlohmann/json.hpp>

namespace OmenRelease {
using Number = std::array<unsigned, 3>;

inline std::optional<Number> parse_version(std::string_view input)
{
    Number result{};
    const char *pos = input.data();
    const char *end = pos + input.size();
    for (size_t i = 0; i < result.size(); ++i) {
        if (i && (pos == end || *pos++ != '.')) return {};
        const auto part = std::from_chars(pos, end, result[i]);
        if (part.ec != std::errc{} || (part.ptr - pos > 1 && *pos == '0')) return {};
        pos = part.ptr;
    }
    if (pos != end) return {};
    return result;
}

struct Build {
    Number number;
    std::string label;
    std::string download;
};

// Accept only complete releases of this Windows x64 fork. Never follow an
// arbitrary URL or interpret server-supplied release notes as markup.
inline std::optional<Build> select(const nlohmann::json &feed, bool include_preview)
{
    std::optional<Build> latest;
    if (!feed.is_array()) return {};
    for (const auto &release : feed) {
        if (!release.is_object() || !release.contains("tag_name") || !release["tag_name"].is_string() ||
            !release.contains("draft") || release["draft"] != false ||
            !release.contains("prerelease") || !release["prerelease"].is_boolean() ||
            (!include_preview && release["prerelease"] == true) ||
            !release.contains("assets") || !release["assets"].is_array()) continue;
        const std::string tag = release["tag_name"].get<std::string>();
        if (tag.rfind("omen-v", 0) != 0) continue;
        const auto label = tag.substr(6);
        const auto number = parse_version(label);
        if (!number || (latest && latest->number >= *number)) continue;
        const auto file = "Omen-BambuStudio-" + label + "-win-x64.zip";
        const auto url = std::string(releases) + "/download/" + tag + "/" + file;
        for (const auto &asset : release["assets"]) {
            if (asset.is_object() && asset.contains("name") && asset["name"] == file &&
                asset.contains("state") && asset["state"] == "uploaded" &&
                asset.contains("browser_download_url") && asset["browser_download_url"] == url) {
                latest = Build{*number, label, url};
                break;
            }
        }
    }
    return latest;
}
}
