#include "GdrParser.hpp"
#include "../../Common.hpp"
#include <gdr/gdr.hpp>
#include <gdr_convert.hpp>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <span>
#include <stdexcept>
#include <vector>

namespace GdrParser {
    void parseFile(
        const std::filesystem::path& path,
        bool isGdr2,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    ) {
        std::vector<gdr::Input<>> inputs;

        if (isGdr2) {
            auto importRes = MyReplay::importData(path.string());
            if (!importRes.isOk()) {
                throw std::runtime_error("Failed to parse .gdr2 file");
            }
            auto replay = importRes.unwrap();
            inputs = std::move(replay.inputs);
            parsedFps = replay.framerate;
            updateFps = true;
        }
        else {
            std::ifstream f(path.string(), std::ios::binary);
            if (!f) throw std::runtime_error("Cannot open .gdr file");
            f.seekg(0, std::ios::end);
            auto endPos = f.tellg();
            if (endPos <= 0) throw std::runtime_error("Empty .gdr file");
            size_t size = static_cast<size_t>(endPos);
            f.seekg(0, std::ios::beg);

            std::vector<uint8_t> data(size);
            f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));

            auto convertRes = gdr::convert<MyReplay, gdr::Input<>>(std::span<uint8_t>(data));
            if (!convertRes.isOk()) {
                throw std::runtime_error("Failed to convert .gdr file");
            }
            auto replay = convertRes.unwrap();
            inputs = std::move(replay.inputs);
            parsedFps = replay.framerate;
            updateFps = true;
        }

        std::stable_sort(inputs.begin(), inputs.end(), [](const auto& a, const auto& b) {
            return a.frame < b.frame;
        });

        outActions.reserve(outActions.size() + inputs.size());
        for (const auto& input : inputs) {
            FrameAction act;
            act.frame = static_cast<int>(input.frame);
            act.shouldDraw = false;
            act.frameWindow = 1.0;
            act.isWindowEmpty = true;
            act.isPlayer2 = input.player2;
            act.ifCount = 1;
            act.isHold = input.down;
            act.button = std::clamp(static_cast<int>(input.button), 1, 3);
            outActions.push_back(act);
        }
    }
}