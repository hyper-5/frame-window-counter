#pragma once
#include "../../Data/State.hpp"
#include <filesystem>
#include <vector>

namespace Re4Parser {
    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    );
}