#pragma once
#include "../../Data/State.hpp"
#include <filesystem>
#include <vector>

namespace SlcParser {
    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );
}