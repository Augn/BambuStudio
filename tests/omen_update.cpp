// Standalone C++17 smoke test. Build with the repository's src include directory.
#include "slic3r/GUI/OmenUpdates.hpp"
#include <cassert>
#include <iostream>

using nlohmann::json;

static json release(const std::string &version, bool preview = false)
{
    const auto tag = "omen-v" + version;
    const auto file = "Omen-BambuStudio-" + version + "-win-x64.zip";
    json asset = {{"name", file}, {"state", "uploaded"},
        {"browser_download_url", "https://github.com/Augn/BambuStudio/releases/download/" + tag + "/" + file}};
    return {{"tag_name", tag}, {"draft", false}, {"prerelease", preview}, {"assets", json::array({asset})}};
}

int main()
{
    using namespace OmenRelease;
    assert(parse_version(OmenRelease::version));
    for (const auto bad : {"", "1", "1.0", "1.2.3.", "1.2.3.4", "1.0.0/evil", "1.00.1", "2.-1.1", "1.2.4294967296"})
        assert(!parse_version(bad));
    assert(!select(json::array(), false));
    assert(!select(json::parse("not json", nullptr, false), true));
    assert(!select(json::object(), true));
    auto official = release("20.0.0");
    official["tag_name"] = "v02.09.02.65";
    auto draft = release("21.0.0");
    draft["draft"] = true;
    auto foreign = release("22.0.0");
    foreign["assets"][0]["browser_download_url"] = "https://example.invalid/release.zip";
    auto arm = release("23.0.0");
    arm["assets"][0]["name"] = "Omen-BambuStudio-23.0.0-win-arm64.zip";
    auto partial = release("24.0.0");
    partial["assets"][0]["state"] = "starter";
    auto feed = json::array({official, draft, foreign, arm, partial, nullptr});
    assert(!select(feed, true));
    feed.push_back(release("1.10.0"));
    feed.push_back(release("1.9.7"));
    feed.push_back(release("2.0.0", true));
    assert(select(feed, false)->label == "1.10.0");
    assert(select(feed, true)->label == "2.0.0");
    assert(select(feed, false)->number > *parse_version("1.9.9"));
    assert(select(json::array({release(OmenRelease::version)}), false)->number == *parse_version(OmenRelease::version));
    std::cout << "Omen release checks passed\n";
}
