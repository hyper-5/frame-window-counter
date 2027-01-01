#include "FileIO.hpp"
#include "Parsers/FwcParser.hpp"
#include "Parsers/JsonParser.hpp"
#include "Parsers/SlcParser.hpp"
#include "Parsers/GdrParser.hpp"
#include "Parsers/CmlParser.hpp"
#include "Parsers/EchoParser.hpp"
#include "Parsers/TcmParser.hpp"
#include "Parsers/Re4Parser.hpp"
#include "../Data/State.hpp"
#include "../Common.hpp"
#if defined(GEODE_IS_MOBILE)
#include "../UI/Mobile/MobileExportPopup.hpp"
#include "../UI/Mobile/MobileImportPopup.hpp"
#endif
#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>
#include <asp/fs/std.hpp>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <cstdint>
#include <unordered_map>

using namespace geode::prelude;

namespace FileIO {

    std::string getDefaultExportName() {
        GJGameLevel* level = nullptr;
        if (auto pl = PlayLayer::get()) {
            level = pl->m_level;
        }
        else if (auto ed = LevelEditorLayer::get()) {
            level = ed->m_level;
        }

        if (!level || level->m_levelName.empty()) {
            return "frames";
        }

        std::string cleanName;
        cleanName.reserve(level->m_levelName.size());
        for (unsigned char c : level->m_levelName) {
            if (std::isalnum(c) || c == ' ' || c == '-' || c == '_') {
                cleanName += static_cast<char>(c);
            }
        }

        while (!cleanName.empty() && cleanName.front() == ' ') cleanName.erase(cleanName.begin());
        while (!cleanName.empty() && cleanName.back() == ' ') cleanName.pop_back();

        return cleanName.empty() ? "frames" : cleanName;
    }

    static void doExportToFile(
        const std::filesystem::path& path,
        const std::vector<FrameAction>& exportList,
        double fps,
        bool isJson
    ) {
        try {
            if (isJson) {
                JsonParser::writeFile(path, exportList, fps);
            }
            else {
                FwcParser::writeFile(path, exportList, fps);
            }

            std::string fileName = path.filename().string();
            geode::queueInMainThread([fileName]() {
                auto alert = FLAlertLayer::create(
                    "Success",
                    fmt::format("Successfully exported file:\n{}", fileName).c_str(),
                    "OK"
                );
                alert->show();
                stopAlertAnimation(alert);
                });
        }
        catch (const std::exception& e) {
            std::string errMsg = e.what();
            geode::queueInMainThread([errMsg]() {
                auto alert = FLAlertLayer::create("Error", errMsg.c_str(), "OK");
                alert->show();
                stopAlertAnimation(alert);
                });
        }
    }

    static void doImportFromFile(
        const std::filesystem::path& path,
        std::function<void()> onSuccessCallback
    ) {
        try {
            std::vector<FrameAction> newActions;
            double parsedFps = 240.0;
            bool updateFps = false;

            std::string ext = path.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
                });

            if (ext == ".fwc") {
                FwcParser::parseFile(path, parsedFps, updateFps, newActions);
            }
            else if (ext == ".json") {
                JsonParser::parseFile(path, parsedFps, updateFps, newActions);
            }
            else if (ext == ".slc") {
                SlcParser::parseFile(path, parsedFps, updateFps, newActions);
            }
            else if (ext == ".gdr2" || ext == ".gdr") {
                GdrParser::parseFile(path, ext == ".gdr2", parsedFps, updateFps, newActions);
            }
            else if (ext == ".cml") {
                auto res = CmlParser::parse(path);
                newActions = std::move(res.actions);
                for (auto& act : newActions) {
                    act.isWindowEmpty = true;
                }
                if (res.hasFps && res.fps > 0.0) {
                    parsedFps = res.fps;
                    updateFps = true;
                }
            }
            else if (ext == ".echo") {
                EchoParser::parseFile(path, parsedFps, updateFps, newActions);
            }
            else if (ext == ".tcm") {
                TcmParser::parseFile(path, parsedFps, updateFps, newActions);
            }
            else if (ext == ".re4") {
                Re4Parser::parseFile(path, parsedFps, updateFps, newActions);
            }
            else {
                throw std::runtime_error("Unsupported file format: " + ext);
            }

            geode::queueInMainThread([newActions = std::move(newActions), parsedFps, updateFps, onSuccessCallback]() mutable {
                if (newActions.empty()) {
                    auto alert = FLAlertLayer::create("Error", "No valid frames found or empty file.", "OK");
                    alert->show();
                    stopAlertAnimation(alert);
                    return;
                }
                if (updateFps && parsedFps > 0.0) {
                    g_macroFps = parsedFps;
                    saveSettings();
                }

                g_frameActions.clear();
                std::unordered_map<uint64_t, int> nextIdx;
                nextIdx.reserve(newActions.size());
                int addedCount = 0;
                for (auto& act : newActions) {
                    uint64_t pairKey = (static_cast<uint64_t>(static_cast<uint32_t>(act.frame)) << 1)
                        | (act.isPlayer2 ? 1ULL : 0ULL);
                    int idx = nextIdx[pairKey]++;
                    std::string finalKey = std::to_string(act.frame)
                        + (act.isPlayer2 ? "_1_" : "_0_")
                        + std::to_string(idx);
                    g_frameActions.emplace(std::move(finalKey), std::move(act));
                    addedCount++;
                }

                saveFrames();
                auto alert = FLAlertLayer::create(
                    "Success",
                    fmt::format("Loaded {} operations.", addedCount).c_str(),
                    "OK"
                );
                alert->show();
                stopAlertAnimation(alert);
                if (onSuccessCallback) onSuccessCallback();
                });
        }
        catch (const std::exception& e) {
            std::string errMsg = e.what();
            geode::queueInMainThread([errMsg]() {
                auto alert = FLAlertLayer::create("Error", fmt::format("Failed: {}", errMsg).c_str(), "OK");
                alert->show();
                stopAlertAnimation(alert);
                });
        }
    }

    void exportToFile(const std::filesystem::path& path, bool isJson) {
        std::vector<FrameAction> exportList;
        exportList.reserve(g_frameActions.size());
        for (const auto& [k, v] : g_frameActions) exportList.push_back(v);

        std::stable_sort(exportList.begin(), exportList.end(), [](const FrameAction& a, const FrameAction& b) {
            return a.frame < b.frame;
            });

        double fps = g_macroFps;
        async::runtime().spawnBlocking<void>([path, exportList = std::move(exportList), fps, isJson]() {
            doExportToFile(path, exportList, fps, isJson);
            });
    }

    void importFromFile(const std::filesystem::path& path, std::function<void()> onSuccessCallback) {
        async::runtime().spawnBlocking<void>([path, onSuccessCallback]() {
            doImportFromFile(path, onSuccessCallback);
            });
    }

    void exportFWC() {
#if defined(GEODE_IS_MOBILE)
        if (auto popup = MobileExportPopup::create()) {
            popup->showInstant();
        }
#else
        std::vector<FrameAction> exportList;
        exportList.reserve(g_frameActions.size());
        for (const auto& [k, v] : g_frameActions) exportList.push_back(v);

        std::stable_sort(exportList.begin(), exportList.end(), [](const FrameAction& a, const FrameAction& b) {
            return a.frame < b.frame;
            });

        double fps = g_macroFps;

        file::FilePickOptions options;
        options.defaultPath = getDefaultExportName() + ".fwc";
        options.filters.push_back({ "Frame Window Counter (*.fwc)", { "*.fwc" } });
        options.filters.push_back({ "NANDL Calculator JSON (*.json)", { "*.json" } });

        async::spawn(
            file::pick(file::PickMode::SaveFile, options),
            [exportList = std::move(exportList), fps](Result<std::optional<asp::fs::Path>> pickResult) mutable {
                if (!pickResult.isOk()) return;
                auto optPath = pickResult.unwrap();
                if (!optPath.has_value()) return;

                std::filesystem::path path = optPath.value().toStdPath().unwrapOrDefault();
                std::string ext = path.extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
                    return static_cast<char>(std::tolower(c));
                    });
                bool isJson = (ext == ".json");

                async::runtime().spawnBlocking<void>([path, exportList = std::move(exportList), fps, isJson]() {
                    doExportToFile(path, exportList, fps, isJson);
                    });
            }
        );
#endif
    }

    void importReplay(std::function<void()> onSuccessCallback) {
        loadModData();

#if defined(GEODE_IS_MOBILE)
        if (auto popup = MobileImportPopup::create(onSuccessCallback)) {
            popup->showInstant();
        }
#else
        file::FilePickOptions options;
        options.filters.push_back({
            "Supported Formats",
            { "*.fwc", "*.json", "*.gdr", "*.gdr2", "*.slc", "*.cml", "*.echo", "*.tcm","*.re4" }
            });
        options.filters.push_back({ "Frame Window Counter (*.fwc)", { "*.fwc" } });
        options.filters.push_back({ "NANDL Calculator JSON (*.json)", { "*.json" } });
        options.filters.push_back({ "GD Replay / Silicate (*.gdr, *.gdr2, *.slc)", { "*.gdr", "*.gdr2", "*.slc" } });
        options.filters.push_back({ "xdBot / Echo / tcBot / GDH (*.cml, *.echo, *.tcm, *.re4)", { "*.cml", "*.echo", "*.tcm", "*.re4" } });

        async::spawn(
            file::pick(file::PickMode::OpenFile, options),
            [onSuccessCallback](Result<std::optional<asp::fs::Path>> pickResult) {
                if (!pickResult.isOk()) return;
                auto optPath = pickResult.unwrap();
                if (!optPath.has_value()) return;

                std::filesystem::path path = optPath.value().toStdPath().unwrapOrDefault();
                async::runtime().spawnBlocking<void>([path, onSuccessCallback]() {
                    doImportFromFile(path, onSuccessCallback);
                    });
            }
        );
#endif
    }
}