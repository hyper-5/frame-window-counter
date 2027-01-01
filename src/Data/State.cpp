#include "State.hpp"
#include "../Common.hpp"
#include "../Math/Calculator.hpp"
#include <Geode/utils/async.hpp>
#include <asp/fs/fs.hpp>
#include <fstream>
#include <thread>
#include <algorithm>
#include <ctime>

using namespace geode::prelude;

// 全局状态与数据缓存定义
std::map<std::string, LabelPreset> g_labelPresets;          // 标签区间与音效预设
std::map<std::string, FrameAction> g_frameActions;          // 核心帧动作 Map
std::vector<FrameAction> g_tickActionsCache;                // 按帧排序的快速只读缓存（供 PlayLayer 遍历）
std::vector<FrameAction> g_validActions;                    // 参与 L* 求解的有效操作列表

bool g_modEnabled = true;                                   // Mod 总开关
bool g_showBase = true, g_showN = false, g_showF = false, g_showC = false;
bool g_showNF = false, g_showNC = false, g_showFC = false, g_showNFC = false;
bool g_showPercent = true;
bool g_forcePrecRedraw = true;                              // 强制重绘 Precision HUD 标记
int g_finalLStarDisplayMode = 0;                            // 编辑器顶部 L* 切换显示模式

// L* 计算参数
double g_macroFps = DEFAULT_MACRO_FPS;
double g_respawnTime = DEFAULT_RESPAWN_TIME;
double g_targetTime = DEFAULT_TARGET_TIME;
double g_kT = DEFAULT_K_T;
double g_kU = DEFAULT_K_U;
double g_kC = DEFAULT_K_C;

// 显示设置
float g_markerCircleScale = DEFAULT_MARKER_CIRCLE_SCALE;
float g_markerTextScale = DEFAULT_MARKER_TEXT_SCALE;
float g_hudTextScale = DEFAULT_HUD_TEXT_SCALE;
float g_hudLineSpacing = DEFAULT_HUD_LINE_SPACING;
float g_precTextScale = DEFAULT_PREC_TEXT_SCALE;
float g_precLineSpacing = DEFAULT_PREC_LINE_SPACING;
bool g_showInputTimeline = DEFAULT_SHOW_INPUT_TIMELINE;
bool g_showHudLabels = DEFAULT_SHOW_HUD_LABELS;
bool g_autoSaveEnabled = DEFAULT_AUTO_SAVE_ENABLED;
int g_autoSaveInterval = DEFAULT_AUTO_SAVE_INTERVAL;
bool g_playAudio = DEFAULT_PLAY_AUDIO;
float g_timingsTextScale = DEFAULT_TIMINGS_TEXT_SCALE;
float g_noteTextScale = DEFAULT_NOTE_TEXT_SCALE;
bool g_showTimings = DEFAULT_SHOW_TIMINGS;
bool g_showNotes = DEFAULT_SHOW_NOTES;
float g_timelineSpeed = DEFAULT_TIMELINE_SPEED;

std::atomic<uint64_t> g_actionsRevision{ 1 };

void saveVisualSettings() {
    Mod::get()->setSavedValue("visual-marker-circle-scale", static_cast<double>(g_markerCircleScale));
    Mod::get()->setSavedValue("visual-marker-text-scale", static_cast<double>(g_markerTextScale));
    Mod::get()->setSavedValue("visual-hud-text-scale", static_cast<double>(g_hudTextScale));
    Mod::get()->setSavedValue("visual-hud-line-spacing", static_cast<double>(g_hudLineSpacing));
    Mod::get()->setSavedValue("visual-prec-text-scale", static_cast<double>(g_precTextScale));
    Mod::get()->setSavedValue("visual-prec-line-spacing", static_cast<double>(g_precLineSpacing));
    Mod::get()->setSavedValue("visual-show-input-timeline", g_showInputTimeline);
    Mod::get()->setSavedValue("visual-show-hud-labels", g_showHudLabels);
    Mod::get()->setSavedValue("visual-timings-text-scale", static_cast<double>(g_timingsTextScale));
    Mod::get()->setSavedValue("visual-note-text-scale", static_cast<double>(g_noteTextScale));
    Mod::get()->setSavedValue("visual-show-timings", g_showTimings);
    Mod::get()->setSavedValue("visual-show-notes", g_showNotes);
    Mod::get()->setSavedValue("visual-timeline-speed", static_cast<double>(g_timelineSpeed));
}

void resetVisualSettingsToDefault() {
    g_markerCircleScale = DEFAULT_MARKER_CIRCLE_SCALE;
    g_markerTextScale = DEFAULT_MARKER_TEXT_SCALE;
    g_hudTextScale = DEFAULT_HUD_TEXT_SCALE;
    g_hudLineSpacing = DEFAULT_HUD_LINE_SPACING;
    g_precTextScale = DEFAULT_PREC_TEXT_SCALE;
    g_precLineSpacing = DEFAULT_PREC_LINE_SPACING;
    g_showInputTimeline = DEFAULT_SHOW_INPUT_TIMELINE;
    g_showHudLabels = DEFAULT_SHOW_HUD_LABELS;
    g_timingsTextScale = DEFAULT_TIMINGS_TEXT_SCALE;
    g_noteTextScale = DEFAULT_NOTE_TEXT_SCALE;
    g_showTimings = DEFAULT_SHOW_TIMINGS;
    g_showNotes = DEFAULT_SHOW_NOTES;
    g_timelineSpeed = DEFAULT_TIMELINE_SPEED;
    saveVisualSettings();
    triggerVisualRefresh();
}

// 多线程计算同步原子变量
std::atomic<int> g_calcId{ 0 };                             // 当前计算任务唯一 ID
std::atomic<bool> g_isCalculating{ false };                 // 是否正在计算中
std::atomic<float> g_calcProgress{ 0.0f };                  // 总体百分比计算进度
std::atomic<bool> g_isLStarDirty{ false };                  // 参数/动作改动标记（驱动 UI 变红）
std::chrono::steady_clock::time_point g_lastAutoSaveTime = std::chrono::steady_clock::now();

// 8 个不同模式的逐帧精度曲线结果数组
std::vector<double> g_vBase, g_vN, g_vF, g_vC, g_vNF, g_vNC, g_vFC, g_vNFC;

std::vector<double> g_vPercent;

void resetCalcSettingsToDefault() {
    if (g_macroFps != DEFAULT_MACRO_FPS || g_respawnTime != DEFAULT_RESPAWN_TIME ||
        g_targetTime != DEFAULT_TARGET_TIME || g_kT != DEFAULT_K_T ||
        g_kU != DEFAULT_K_U || g_kC != DEFAULT_K_C) {
        g_isLStarDirty = true;
    }
    g_macroFps = DEFAULT_MACRO_FPS;
    g_respawnTime = DEFAULT_RESPAWN_TIME;
    g_targetTime = DEFAULT_TARGET_TIME;
    g_kT = DEFAULT_K_T;
    g_kU = DEFAULT_K_U;
    g_kC = DEFAULT_K_C;
    saveSettings();
}

void loadModData() {
    static bool s_loaded = false;
    if (s_loaded) return;
    s_loaded = true;

    g_labelPresets = Mod::get()->getSavedValue<std::map<std::string, LabelPreset>>("label-presets-v2");
    g_macroFps = Mod::get()->getSavedValue<double>("macro-fps", DEFAULT_MACRO_FPS);
    g_respawnTime = Mod::get()->getSavedValue<double>("calc-respawn-time", DEFAULT_RESPAWN_TIME);
    g_targetTime = Mod::get()->getSavedValue<double>("calc-target-time", DEFAULT_TARGET_TIME);
    g_kT = Mod::get()->getSavedValue<double>("calc-kt", DEFAULT_K_T);
    g_kU = Mod::get()->getSavedValue<double>("calc-ku", DEFAULT_K_U);
    g_kC = Mod::get()->getSavedValue<double>("calc-kc", DEFAULT_K_C);

    g_modEnabled = Mod::get()->getSavedValue<bool>("mod-enabled", true);
    g_showBase = Mod::get()->getSavedValue<bool>("show-base", true);
    g_showN = Mod::get()->getSavedValue<bool>("show-n", false);
    g_showF = Mod::get()->getSavedValue<bool>("show-f", false);
    g_showC = Mod::get()->getSavedValue<bool>("show-c", false);
    g_showNF = Mod::get()->getSavedValue<bool>("show-nf", false);
    g_showNC = Mod::get()->getSavedValue<bool>("show-nc", false);
    g_showFC = Mod::get()->getSavedValue<bool>("show-fc", false);
    g_showNFC = Mod::get()->getSavedValue<bool>("show-nfc", false);

    g_showPercent = Mod::get()->getSavedValue<bool>("show-percent", true);

    g_markerCircleScale = static_cast<float>(Mod::get()->getSavedValue<double>("visual-marker-circle-scale", DEFAULT_MARKER_CIRCLE_SCALE));
    g_markerTextScale = static_cast<float>(Mod::get()->getSavedValue<double>("visual-marker-text-scale", DEFAULT_MARKER_TEXT_SCALE));
    g_hudTextScale = static_cast<float>(Mod::get()->getSavedValue<double>("visual-hud-text-scale", DEFAULT_HUD_TEXT_SCALE));
    g_hudLineSpacing = static_cast<float>(Mod::get()->getSavedValue<double>("visual-hud-line-spacing", DEFAULT_HUD_LINE_SPACING));
    g_precTextScale = static_cast<float>(Mod::get()->getSavedValue<double>("visual-prec-text-scale", DEFAULT_PREC_TEXT_SCALE));
    g_precLineSpacing = static_cast<float>(Mod::get()->getSavedValue<double>("visual-prec-line-spacing", DEFAULT_PREC_LINE_SPACING));
    g_showInputTimeline = Mod::get()->getSavedValue<bool>("visual-show-input-timeline", DEFAULT_SHOW_INPUT_TIMELINE);
    g_showHudLabels = Mod::get()->getSavedValue<bool>("visual-show-hud-labels", DEFAULT_SHOW_HUD_LABELS);
    g_autoSaveEnabled = Mod::get()->getSavedValue<bool>("auto-save-enabled", DEFAULT_AUTO_SAVE_ENABLED);
    g_autoSaveInterval = std::max(1, Mod::get()->getSavedValue<int>("auto-save-interval", DEFAULT_AUTO_SAVE_INTERVAL));
    g_playAudio = Mod::get()->getSavedValue<bool>("play-audio", DEFAULT_PLAY_AUDIO);
    g_timingsTextScale = static_cast<float>(Mod::get()->getSavedValue<double>("visual-timings-text-scale", DEFAULT_TIMINGS_TEXT_SCALE));
    g_noteTextScale = static_cast<float>(Mod::get()->getSavedValue<double>("visual-note-text-scale", DEFAULT_NOTE_TEXT_SCALE));
    g_showTimings = Mod::get()->getSavedValue<bool>("visual-show-timings", DEFAULT_SHOW_TIMINGS);
    g_showNotes = Mod::get()->getSavedValue<bool>("visual-show-notes", DEFAULT_SHOW_NOTES);
    g_timelineSpeed = static_cast<float>(Mod::get()->getSavedValue<double>("visual-timeline-speed", DEFAULT_TIMELINE_SPEED));

    if (!Mod::get()->getSavedValue<bool>("label-presets-migrated-v3", false)) {
        for (auto it = g_labelPresets.begin(); it != g_labelPresets.end(); ) {
            const auto& p = it->second;
            bool isDefaultWhite =
                std::abs(p.color.r - 1.f) < 1e-3f &&
                std::abs(p.color.g - 1.f) < 1e-3f &&
                std::abs(p.color.b - 1.f) < 1e-3f &&
                std::abs(p.color.a - 1.f) < 1e-3f;
            bool isUntouchedDummy =
                !p.showInHud &&
                !p.useIF &&
                p.minWindowStr.empty() &&
                p.maxWindowStr.empty() &&
                p.minIFStr.empty() &&
                p.maxIFStr.empty() &&
                p.audioPath.empty() &&
                p.text == std::to_string(p.id) &&
                isDefaultWhite;
            if (isUntouchedDummy) {
                it = g_labelPresets.erase(it);
            }
            else {
                ++it;
            }
        }
        Mod::get()->setSavedValue("label-presets-v2", g_labelPresets);
        Mod::get()->setSavedValue("label-presets-migrated-v3", true);
    }
}

void saveSettings() {
    Mod::get()->setSavedValue("label-presets-v2", g_labelPresets);
    Mod::get()->setSavedValue("macro-fps", g_macroFps);
    Mod::get()->setSavedValue("calc-respawn-time", g_respawnTime);
    Mod::get()->setSavedValue("calc-target-time", g_targetTime);
    Mod::get()->setSavedValue("calc-kt", g_kT);
    Mod::get()->setSavedValue("calc-ku", g_kU);
    Mod::get()->setSavedValue("calc-kc", g_kC);

    Mod::get()->setSavedValue("mod-enabled", g_modEnabled);
    Mod::get()->setSavedValue("show-base", g_showBase);
    Mod::get()->setSavedValue("show-n", g_showN);
    Mod::get()->setSavedValue("show-f", g_showF);
    Mod::get()->setSavedValue("show-c", g_showC);
    Mod::get()->setSavedValue("show-nf", g_showNF);
    Mod::get()->setSavedValue("show-nc", g_showNC);
    Mod::get()->setSavedValue("show-fc", g_showFC);
    Mod::get()->setSavedValue("show-nfc", g_showNFC);
    Mod::get()->setSavedValue("show-percent", g_showPercent);
    Mod::get()->setSavedValue("auto-save-enabled", g_autoSaveEnabled);
    Mod::get()->setSavedValue("auto-save-interval", g_autoSaveInterval);
    Mod::get()->setSavedValue("play-audio", g_playAudio);

    saveVisualSettings();
}

void updateTickCache() {
    g_tickActionsCache.clear();
    g_tickActionsCache.reserve(g_frameActions.size());
    for (const auto& [k, v] : g_frameActions) {
        g_tickActionsCache.push_back(v);
    }
    std::stable_sort(g_tickActionsCache.begin(), g_tickActionsCache.end(), [](const FrameAction& a, const FrameAction& b) {
        return a.frame < b.frame;
        });
    g_actionsRevision.fetch_add(1, std::memory_order_relaxed);
}

void saveFrames() {
    if (g_isCalculating.load()) {
        stopGlobalRecalc();
    }
    g_isLStarDirty = true;
    updateTickCache();
}

void doAutoSave(GJGameLevel* level) {
    if (!g_autoSaveEnabled || g_frameActions.empty()) return;

    // 更新自动保存时间戳
    g_lastAutoSaveTime = std::chrono::steady_clock::now();

    std::vector<FrameAction> exportList;
    exportList.reserve(g_frameActions.size());
    for (auto& [k, v] : g_frameActions) {
        exportList.push_back(v);
    }

    // 安全获取关卡名称
    std::string levelName = "UnknownLevel";
    if (level && level->m_levelName.c_str() && strlen(level->m_levelName.c_str()) > 0) {
        levelName = level->m_levelName.c_str();
    }
    double fps = g_macroFps;

    // 统一使用规范的存档目录 SaveDir
    auto baseDir = Mod::get()->getSaveDir();

    geode::async::runtime().spawnBlocking<void>([exportList = std::move(exportList), levelName, fps, baseDir]() mutable {
        try {
            std::stable_sort(exportList.begin(), exportList.end(), [](const FrameAction& a, const FrameAction& b) {
                return a.frame < b.frame;
                });

            auto t = std::time(nullptr);
            std::tm tm{};
#if defined(GEODE_IS_WINDOWS)
            localtime_s(&tm, &t);
#else
            localtime_r(&t, &tm);
#endif
            std::string timeStr = fmt::format("{:04d}-{:02d}-{:02d}_{:02d}-{:02d}-{:02d}",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);

            // 清洗文件名，强制强转为 unsigned char 避免非 ASCII 字符引发未定义行为
            std::string cleanLevelName = "";
            for (char c : levelName) {
                if (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_') {
                    cleanLevelName += c;
                }
            }
            if (cleanLevelName.empty()) cleanLevelName = "Level";

            auto saveDir = baseDir / "Autosaves";
            if (auto res = asp::fs::createDirAll(saveDir); !res) {
                geode::log::error("Failed to create autosave directory: {}", res.unwrapErr());
                return;
            }

            auto filepath = saveDir / fmt::format("{}_{}.fwc", cleanLevelName, timeStr);

            std::ofstream f(filepath.string(), std::ios::binary);
            if (!f.is_open()) {
                geode::log::error("Failed to open autosave file for writing: {}", filepath.string());
                return;
            }

            f.write("FWC4", 4);
            double fps = g_macroFps;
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
            f.close();
            geode::Loader::get()->queueInMainThread([]() {
                geode::Notification::create("Auto-saved FWC", geode::NotificationIcon::Success)->show();
                });
        }
        catch (const std::exception& e) {
            geode::log::error("Autosave exception: {}", e.what());
        }
        });
}

$on_mod(Loaded) {
    loadModData();
}