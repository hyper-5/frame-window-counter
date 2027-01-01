#pragma once
#include "../../Data/State.hpp"
#include <matjson.hpp>
#include <filesystem>
#include <vector>

namespace EchoParser {
    bool tryParseJson(
        matjson::Value const& root,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );

    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );
}