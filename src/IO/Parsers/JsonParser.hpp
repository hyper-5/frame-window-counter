#pragma once
#include "../../Data/State.hpp"
#include <filesystem>
#include <vector>

namespace JsonParser {
    void writeFile(
        const std::filesystem::path& path,
        const std::vector<FrameAction>& exportList,
        double fps
    );

    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );
}