#include "Re4Parser.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
    constexpr size_t kPhysicsEntrySize = 8 + 4 + 4 + 8 + 1; // frame(u64) + x(f32) + y(f32) + y_accel(f64) + player2(u8) = 25B
    constexpr size_t kInputEntrySize = 8 + 1 + 4 + 1;       // frame(u64) + down(u8) + button(i32) + player2(u8) = 14B

    bool readExact(std::istream& f, void* dst, size_t n) {
        f.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(n));
        return static_cast<size_t>(f.gcount()) == n;
    }

    uint32_t readU32LE(const uint8_t* p) {
        return static_cast<uint32_t>(p[0])
            | (static_cast<uint32_t>(p[1]) << 8)
            | (static_cast<uint32_t>(p[2]) << 16)
            | (static_cast<uint32_t>(p[3]) << 24);
    }

    int32_t readI32LE(const uint8_t* p) {
        uint32_t bits = readU32LE(p);
        int32_t val = 0;
        std::memcpy(&val, &bits, sizeof(int32_t));
        return val;
    }

    uint64_t readU64LE(const uint8_t* p) {
        return static_cast<uint64_t>(readU32LE(p))
            | (static_cast<uint64_t>(readU32LE(p + 4)) << 32);
    }

    float readF32LE(const uint8_t* p) {
        uint32_t bits = readU32LE(p);
        float val = 0.f;
        std::memcpy(&val, &bits, sizeof(float));
        return val;
    }
}

namespace Re4Parser {
    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    ) {
        std::ifstream f(path.string(), std::ios::binary);
        if (!f) throw std::runtime_error("Cannot open .re4 file");

        f.seekg(0, std::ios::end);
        auto endPos = f.tellg();
        if (endPos < 23) throw std::runtime_error("Invalid or truncated .re4 file");
        uint64_t fileSize = static_cast<uint64_t>(endPos);
        f.seekg(0, std::ios::beg);

        uint8_t header[15] = {};
        if (!readExact(f, header, sizeof(header))) {
            throw std::runtime_error("Unexpected EOF while reading .re4 header");
        }
        if (std::memcmp(header, "RE4", 3) != 0) {
            throw std::runtime_error("Invalid RE4 file magic");
        }

        float fps = readF32LE(header + 3);
        if (std::isfinite(fps) && fps > 0.f) {
            parsedFps = static_cast<double>(fps);
            updateFps = true;
        }

        uint64_t physicsCount = readU64LE(header + 7);
        if (physicsCount > (fileSize - 15) / kPhysicsEntrySize) {
            throw std::runtime_error("Corrupted physics count in .re4 file");
        }

        uint64_t inputCountOffset = 15 + physicsCount * kPhysicsEntrySize;
        if (inputCountOffset + 8 > fileSize) {
            throw std::runtime_error("Unexpected EOF before .re4 input section");
        }
        f.seekg(static_cast<std::streamoff>(inputCountOffset), std::ios::beg);

        uint8_t countBuf[8] = {};
        if (!readExact(f, countBuf, sizeof(countBuf))) {
            throw std::runtime_error("Unexpected EOF while reading .re4 input count");
        }
        uint64_t inputCount = readU64LE(countBuf);
        if (inputCount > (fileSize - (inputCountOffset + 8)) / kInputEntrySize) {
            throw std::runtime_error("Corrupted input count in .re4 file");
        }

        std::vector<FrameAction> parsed;
        parsed.reserve(static_cast<size_t>(inputCount));

        uint8_t row[kInputEntrySize] = {};
        for (uint64_t i = 0; i < inputCount; ++i) {
            if (!readExact(f, row, sizeof(row))) {
                throw std::runtime_error("Unexpected EOF while reading .re4 inputs");
            }

            uint64_t frame = readU64LE(row);
            if (frame > static_cast<uint64_t>(std::numeric_limits<int>::max())) {
                throw std::runtime_error("RE4 frame number exceeds 32-bit int limit");
            }
            bool down = (row[8] != 0);
            int32_t rawBtn = readI32LE(row + 9);
            bool player2 = (row[13] != 0);

            int button = (rawBtn == 2) ? 2 : ((rawBtn == 3) ? 3 : 1);

            FrameAction act;
            act.frame = static_cast<int>(frame);
            act.shouldDraw = false;
            act.frameWindow = 1.0;
            act.isWindowEmpty = true;
            act.isPlayer2 = player2;
            act.ifCount = 1;
            act.isHold = down;
            act.button = button;
            act.frameOffset = 0.0;
            parsed.push_back(act);
        }

        std::stable_sort(parsed.begin(), parsed.end(), [](const FrameAction& a, const FrameAction& b) {
            return a.frame < b.frame;
            });

        outActions.reserve(outActions.size() + parsed.size());
        for (auto& act : parsed) {
            outActions.push_back(std::move(act));
        }
    }
}