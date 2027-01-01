#pragma once
#include "../../Data/State.hpp"
#include <filesystem>
#include <vector>

namespace TcmParser {
    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );
}