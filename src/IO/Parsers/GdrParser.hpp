#pragma once
#include "../../Data/State.hpp"
#include <filesystem>
#include <vector>

namespace GdrParser {
    void parseFile(
        const std::filesystem::path& path,
        bool isGdr2,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );
}