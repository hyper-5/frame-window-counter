#include "TcmParser.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
    constexpr size_t kHeaderSize = 0x10;
    constexpr size_t kMetaSize = 0x40;
    constexpr uint8_t kTcbotHeader[kHeaderSize] = {
        0x9f, 0x88, 0x89, 0x84, 0x9f, 0x3b, 0x1d, 0xd8,
        0xcc, 0xa1, 0x86, 0x8a, 0x88, 0x99, 0x84, 0x00
    };

    bool readExact(std::istream& f, void* dst, size_t n) {
        f.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(n));
        return static_cast<size_t>(f.gcount()) == n;
    }

    uint16_t readU16LE(const uint8_t* p) {
        return static_cast<uint16_t>(p[0])
            | (static_cast<uint16_t>(p[1]) << 8);
    }

    uint32_t readU32LE(const uint8_t* p) {
        return static_cast<uint32_t>(p[0])
            | (static_cast<uint32_t>(p[1]) << 8)
            | (static_cast<uint32_t>(p[2]) << 16)
            | (static_cast<uint32_t>(p[3]) << 24);
    }

    float readF32LE(const uint8_t* p) {
        uint32_t bits = readU32LE(p);
        float val = 0.f;
        std::memcpy(&val, &bits, sizeof(float));
        return val;
    }

    bool readVarU32(std::istream& f, uint32_t& out) {
        uint32_t value = 0;
        unsigned int shift = 0;
        uint8_t byte = 0;
        while (true) {
            if (!readExact(f, &byte, 1)) return false;
            if (shift >= 35) return false;
            value |= static_cast<uint32_t>(byte & 0x7F) << shift;
            if ((byte & 0x80) == 0) {
                out = value;
                return true;
            }
            shift += 7;
        }
    }

    FrameAction makeTcmAction(uint64_t frame, int button, bool push, bool player2) {
        FrameAction act;
        act.frame = static_cast<int>(frame);
        act.shouldDraw = false;
        act.frameWindow = 1.0;
        act.isWindowEmpty = true;
        act.isPlayer2 = player2;
        act.ifCount = 1;
        act.isHold = push;
        act.button = std::clamp(button, 1, 3);
        act.frameOffset = 0.0;
        return act;
    }

    void parseInputsV1(std::istream& f, std::vector<FrameAction>& outActions) {
        uint32_t inputCount = 0;
        if (!readVarU32(f, inputCount)) {
            throw std::runtime_error("Unexpected EOF while reading TCM v1 input count");
        }
        outActions.reserve(outActions.size() + inputCount);

        for (uint32_t i = 0; i < inputCount; ++i) {
            uint32_t frame = 0;
            uint8_t data = 0;
            if (!readVarU32(f, frame) || !readExact(f, &data, 1)) {
                throw std::runtime_error("Unexpected EOF while reading TCM v1 input");
            }

            uint8_t inputType = data & 0b111;
            if (inputType < 3) {
                int button = static_cast<int>(inputType) + 1;
                bool push = (data & (1 << 7)) != 0;
                bool player2 = (data & (1 << 6)) != 0;
                outActions.push_back(makeTcmAction(frame, button, push, player2));
            }
            else if (inputType <= 5) {
                // Restart / RestartFull / Death
            }
            else {
                throw std::runtime_error("Invalid input byte in TCM v1 replay");
            }
        }
    }

    void parseInputsV2(std::istream& f, std::vector<FrameAction>& outActions) {
        if (f.peek() == std::char_traits<char>::eof()) {
            return;
        }

        uint32_t firstFrame = 0;
        if (!readVarU32(f, firstFrame)) {
            throw std::runtime_error("Unexpected EOF while reading TCM v2 initial frame");
        }

        enum class BlobState { Action, FrameDelta, Tps, Seed };

        uint64_t currentFrame = firstFrame;
        uint64_t lastDelta = 0;
        BlobState nextBlob = BlobState::Action;

        uint8_t deltaBlobType = 0;
        bool deltaUseLast = false;
        uint64_t deltaLastSnapshot = 0;
        bool awaitingSeed = false;

        while (true) {
            switch (nextBlob) {
            case BlobState::Action: {
                uint8_t byte = 0;
                if (!readExact(f, &byte, 1)) return;

                uint8_t deltaData = (byte & 0b11100000) >> 5;
                deltaBlobType = (deltaData >> 1) & 0b11;
                deltaUseLast = (deltaData & 1) != 0;
                deltaLastSnapshot = lastDelta;

                uint8_t inputData = byte & 0b11;
                if (inputData > 0) {
                    int button = static_cast<int>(inputData);
                    bool push = (byte & (1 << 2)) != 0;
                    bool player2 = (byte & (1 << 3)) != 0;
                    bool swift = (byte & (1 << 4)) != 0;

                    outActions.push_back(makeTcmAction(currentFrame, button, push, player2));
                    if (swift) {
                        outActions.push_back(makeTcmAction(currentFrame, button, !push, player2));
                    }
                    nextBlob = BlobState::FrameDelta;
                }
                else {
                    uint8_t customType = (byte & 0b00001100) >> 2;
                    bool extra = (byte & (1 << 4)) != 0;

                    if (customType == 3) {
                        nextBlob = extra ? BlobState::FrameDelta : BlobState::Tps;
                    }
                    else {
                        if (extra) {
                            awaitingSeed = true;
                            nextBlob = BlobState::Seed;
                        }
                        else {
                            nextBlob = BlobState::FrameDelta;
                        }
                        currentFrame = 0;
                    }
                }
                break;
            }

            case BlobState::FrameDelta: {
                uint64_t dt = 0;
                if (deltaBlobType == 0) {
                    dt = deltaUseLast ? deltaLastSnapshot : 0;
                }
                else {
                    uint64_t val = 0;
                    if (deltaBlobType == 1) {
                        uint8_t b = 0;
                        if (!readExact(f, &b, 1)) return;
                        val = b;
                    }
                    else if (deltaBlobType == 2) {
                        uint8_t b[2] = {};
                        if (!readExact(f, b, 2)) return;
                        val = readU16LE(b);
                    }
                    else {
                        uint8_t b[4] = {};
                        if (!readExact(f, b, 4)) return;
                        val = readU32LE(b);
                    }

                    dt = (deltaUseLast ? deltaLastSnapshot : 0) + val;
                    if (dt != 0) {
                        lastDelta = dt;
                    }
                }

                currentFrame += dt;
                nextBlob = BlobState::Action;
                break;
            }

            case BlobState::Tps: {
                uint8_t tpsBuf[4] = {};
                if (!readExact(f, tpsBuf, 4)) {
                    throw std::runtime_error("Unexpected EOF while reading TCM v2 TPS event");
                }
                nextBlob = BlobState::FrameDelta;
                break;
            }

            case BlobState::Seed: {
                if (!awaitingSeed) {
                    throw std::runtime_error("Unexpected seed block in TCM v2 replay");
                }
                awaitingSeed = false;
                uint8_t seedBuf[8] = {};
                if (!readExact(f, seedBuf, 8)) {
                    throw std::runtime_error("Unexpected EOF while reading TCM v2 seed");
                }
                nextBlob = BlobState::FrameDelta;
                break;
            }
            }
        }
    }
}

namespace TcmParser {
    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    ) {
        std::ifstream f(path.string(), std::ios::binary);
        if (!f) throw std::runtime_error("Cannot open .tcm file");

        uint8_t header[kHeaderSize] = {};
        if (!readExact(f, header, kHeaderSize) || std::memcmp(header, kTcbotHeader, kHeaderSize) != 0) {
            throw std::runtime_error("Invalid TCM file header");
        }

        uint8_t meta[kMetaSize] = {};
        if (!readExact(f, meta, kMetaSize)) {
            throw std::runtime_error("Unexpected EOF while reading TCM metadata");
        }

        uint8_t version = meta[0];
        if (version == 1) {
            float tps = readF32LE(meta + 4);
            if (std::isfinite(tps) && tps > 0.f) {
                parsedFps = static_cast<double>(tps);
                updateFps = true;
            }
            parseInputsV1(f, outActions);
        }
        else if (version == 2) {
            uint8_t flags = meta[2];
            float tpsOrDt = readF32LE(meta + 4);
            bool isTps = (flags & (1 << 1)) != 0;
            if (std::isfinite(tpsOrDt) && tpsOrDt > 0.f) {
                float tps = isTps ? tpsOrDt : (1.0f / tpsOrDt);
                if (std::isfinite(tps) && tps > 0.f) {
                    parsedFps = static_cast<double>(tps);
                    updateFps = true;
                }
            }
            parseInputsV2(f, outActions);
        }
        else {
            throw std::runtime_error("Unsupported TCM version: " + std::to_string(version));
        }
    }
}