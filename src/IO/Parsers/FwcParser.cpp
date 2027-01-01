#include "FwcParser.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>

namespace FwcParser {
    void writeStream(
        std::ostream& f,
        const std::vector<FrameAction>& exportList,
        double fps
    ) {
        f.write("FWC4", 4);
        f.write(reinterpret_cast<const char*>(&fps), sizeof(double));
        uint32_t count = static_cast<uint32_t>(exportList.size());
        f.write(reinterpret_cast<const char*>(&count), sizeof(uint32_t));

        for (const auto& act : exportList) {
            int32_t frame = act.frame;
            double frameWindow = act.frameWindow;
            uint8_t flags = (act.shouldDraw ? 1 : 0)
                | (act.isPlayer2 ? 2 : 0)
                | (act.isHold ? 4 : 0)
                | (act.isWindowEmpty ? 8 : 0)
                | (!act.customName.empty() ? 16 : 0)
                | (!act.note.empty() ? 32 : 0);
            int32_t ifCount = act.ifCount;
            int32_t button = act.button;

            f.write(reinterpret_cast<const char*>(&frame), sizeof(int32_t));
            f.write(reinterpret_cast<const char*>(&frameWindow), sizeof(double));
            f.write(reinterpret_cast<const char*>(&flags), sizeof(uint8_t));
            f.write(reinterpret_cast<const char*>(&ifCount), sizeof(int32_t));
            f.write(reinterpret_cast<const char*>(&button), sizeof(int32_t));
            f.write(reinterpret_cast<const char*>(&act.frameOffset), sizeof(double));

            if (!act.customName.empty()) {
                uint32_t nameLen = static_cast<uint32_t>(act.customName.size());
                f.write(reinterpret_cast<const char*>(&nameLen), sizeof(uint32_t));
                f.write(act.customName.data(), nameLen);
            }
            if (!act.note.empty()) {
                uint32_t noteLen = static_cast<uint32_t>(act.note.size());
                f.write(reinterpret_cast<const char*>(&noteLen), sizeof(uint32_t));
                f.write(act.note.data(), noteLen);
            }
        }
    }

    void writeFile(
        const std::filesystem::path& path,
        const std::vector<FrameAction>& exportList,
        double fps
    ) {
        std::ofstream f(path.string(), std::ios::binary);
        if (!f) {
            throw std::runtime_error("Failed to open file for writing.");
        }
        writeStream(f, exportList, fps);
    }

    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    ) {
        std::ifstream f(path.string(), std::ios::binary);
        if (!f) throw std::runtime_error("Cannot open .fwc file");

        char magic[5] = { 0 };
        f.read(magic, 4);
        std::string magicStr(magic);

        bool isLegacy = (magicStr == "FWCB");
        bool isNew = (magicStr == "FWC2");
        bool isV3 = (magicStr == "FWC3");
        bool isV4 = (magicStr == "FWC4");
        if (!isLegacy && !isNew && !isV3 && !isV4) {
            throw std::runtime_error("Invalid binary FWC file signature");
        }

        f.read(reinterpret_cast<char*>(&parsedFps), sizeof(double));
        updateFps = true;
        uint32_t count = 0;
        f.read(reinterpret_cast<char*>(&count), sizeof(uint32_t));
        if (!f) throw std::runtime_error("Unexpected EOF in .fwc header");

        auto readLengthPrefixedStr = [&f]() -> std::string {
            uint32_t len = 0;
            f.read(reinterpret_cast<char*>(&len), sizeof(uint32_t));
            if (!f || len > 1024 * 1024) {
                throw std::runtime_error("Invalid string length in .fwc file");
            }
            std::string s(len, '\0');
            if (len > 0) {
                f.read(s.data(), len);
                if (!f) throw std::runtime_error("Unexpected EOF in .fwc file");
            }
            return s;
            };

        outActions.reserve(outActions.size() + count);
        for (uint32_t i = 0; i < count; ++i) {
            int32_t frame = 0;
            double frameWindow = 1.0;
            uint8_t flags = 0;
            int32_t ifCount = 1;
            int32_t button = 1;
            double frameOffset = 0.0;
            std::string customName;
            std::string note;

            f.read(reinterpret_cast<char*>(&frame), sizeof(int32_t));
            if (isLegacy) {
                int32_t legacyWindow = 1;
                f.read(reinterpret_cast<char*>(&legacyWindow), sizeof(int32_t));
                frameWindow = static_cast<double>(legacyWindow);
            }
            else {
                f.read(reinterpret_cast<char*>(&frameWindow), sizeof(double));
            }
            f.read(reinterpret_cast<char*>(&flags), sizeof(uint8_t));

            if (!isLegacy) {
                f.read(reinterpret_cast<char*>(&ifCount), sizeof(int32_t));
                if (ifCount < 1) ifCount = 1;
            }
            if (isV3 || isV4) {
                f.read(reinterpret_cast<char*>(&button), sizeof(int32_t));
                f.read(reinterpret_cast<char*>(&frameOffset), sizeof(double));
            }
            if (isV4) {
                if (flags & 16) customName = readLengthPrefixedStr();
                if (flags & 32) note = readLengthPrefixedStr();
            }
            if (!f) throw std::runtime_error("Unexpected EOF while reading .fwc entries");

            outActions.push_back({
                frame,
                (flags & 1) != 0,
                frameWindow,
                (flags & 2) != 0,
                ifCount,
                (flags & 4) != 0
                });
            outActions.back().button = std::clamp(button, 1, 3);
            outActions.back().frameOffset = frameOffset;
            outActions.back().isWindowEmpty = (isV3 || isV4) && (flags & 8) != 0;
            outActions.back().customName = std::move(customName);
            outActions.back().note = std::move(note);
        }
    }
}