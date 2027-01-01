#include "SlcParser.hpp"
#include <slc/slc.hpp>
#include <fstream>
#include <stdexcept>
#include <variant>

namespace SlcParser {
    void parseFile(
        const std::filesystem::path& path,
        double& parsedFps,
        bool& updateFps,
        std::vector<FrameAction>& outActions
    ) {
        std::ifstream file(path.string(), std::ios::binary);
        if (!file) throw std::runtime_error("Cannot open .slc file");

        auto readRes = slc::Replay<>::read(file);
        if (!readRes) throw std::runtime_error("Failed to parse slc file");

        auto replay = readRes.value();
        parsedFps = replay.m_meta.m_tps;
        updateFps = true;

        for (const auto& atomVariant : replay.m_atoms.m_atoms) {
            if (const auto* actionAtom = std::get_if<slc::ActionAtom>(&atomVariant)) {
                for (const auto& action : actionAtom->m_actions) {
                    if (!action.isPlayer()) continue;
                    FrameAction act;
                    act.frame = static_cast<int>(action.m_frame);
                    act.shouldDraw = false;
                    act.frameWindow = 1.0;
                    act.isWindowEmpty = true;
                    act.isPlayer2 = action.m_player2;
                    act.ifCount = 1;
                    act.isHold = action.m_holding;
                    outActions.push_back(act);
                }
            }
        }
    }
}