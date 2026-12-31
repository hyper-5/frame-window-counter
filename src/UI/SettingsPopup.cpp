#include "SettingsPopup.hpp"
#include "../Data/State.hpp"
#include "../Math/Calculator.hpp"
#include "../Common.hpp"
#include "../Audio/SoundManager.hpp"
#if defined(GEODE_IS_ANDROID) || defined(GEODE_IS_IOS)
#include "MobileAudioPickerPopup.hpp"
#endif
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>
#include <algorithm>
#include <cmath>
#include <optional>

using namespace geode::prelude;

SettingsTab SettingsPopup::s_lastTab = SettingsTab::Display;

namespace {
    constexpr float kCircleMin = 0.2f, kCircleMax = 3.0f;
    constexpr float kMarkerTextMin = 0.1f, kMarkerTextMax = 2.0f;
    constexpr float kHudTextMin = 0.1f, kHudTextMax = 1.5f;
    constexpr float kHudSpaceMin = 6.0f, kHudSpaceMax = 50.0f;
    constexpr float kPrecTextMin = 0.1f, kPrecTextMax = 1.2f;
    constexpr float kPrecSpaceMin = 4.0f, kPrecSpaceMax = 40.0f;
    constexpr float kTimingsTextMin = 0.1f, kTimingsTextMax = 1.5f;
    constexpr float kNoteTextMin = 0.1f, kNoteTextMax = 1.5f;

    float toNorm(float val, float minV, float maxV) {
        return std::clamp((val - minV) / (maxV - minV), 0.f, 1.f);
    }

    float fromNorm(float norm, float minV, float maxV) {
        return minV + std::clamp(norm, 0.f, 1.f) * (maxV - minV);
    }

    constexpr const char* kAsciiFilter =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
}

SettingsPopup* SettingsPopup::create() {
    return create(s_lastTab);
}

SettingsPopup* SettingsPopup::create(SettingsTab initialTab) {
    auto ret = new SettingsPopup();
    if (ret && ret->init(initialTab)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool SettingsPopup::init(SettingsTab initialTab) {
    if (!Popup::init(450.f, 295.f)) return false;
    this->setTitle("Mod Settings");
    this->setID("SettingsPopup"_spr);

    auto size = m_mainLayer->getContentSize();
    float centerX = size.width / 2.f;

    // 内容区半透明底板
    auto panelBg = CCScale9Sprite::create("square02b_001.png");
    panelBg->setColor({ 0, 0, 0 });
    panelBg->setOpacity(75);
    panelBg->setContentSize({ 420.f, 212.f });
    panelBg->setPosition({ centerX, 120.f });
    m_mainLayer->addChild(panelBg, 0);

    // 顶部 Tab 菜单容器
    m_tabMenu = CCMenu::create();
    m_tabMenu->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(m_tabMenu, 2);

    // Tab 内容容器
    m_tabContent = CCNode::create();
    m_tabContent->setContentSize(size);
    m_tabContent->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(m_tabContent, 1);

    m_currentTab = initialTab;
    s_lastTab = initialTab;
    rebuildTabBar();
    switchTab(initialTab);

    this->scheduleUpdate();
    return true;
}

void SettingsPopup::clearTabPointers() {
    m_circleScaleSlider = nullptr;
    m_circleScaleInput = nullptr;
    m_markerTextSlider = nullptr;
    m_markerTextInput = nullptr;
    m_hudTextSlider = nullptr;
    m_hudTextInput = nullptr;
    m_hudSpacingSlider = nullptr;
    m_hudSpacingInput = nullptr;
    m_precTextSlider = nullptr;
    m_precTextInput = nullptr;
    m_precSpacingSlider = nullptr;
    m_precSpacingInput = nullptr;
    m_timelineToggle = nullptr;
    m_hudLabelsToggle = nullptr;
    m_autoSaveToggle = nullptr;
    m_autoSaveIntervalInput = nullptr;
    m_playAudioToggle = nullptr;

    m_labelIdInput = nullptr;
    m_labelMinInput = nullptr;
    m_labelMaxInput = nullptr;
    m_labelTextInput = nullptr;
    m_labelAudioInput = nullptr;
    m_labelMinLbl = nullptr;
    m_labelMaxLbl = nullptr;
    m_labelIfToggle = nullptr;
    m_labelHudToggle = nullptr;
    m_labelColorSprite = nullptr;

    m_calcBtnLabel = nullptr;

    m_tpsInput = nullptr;
    m_respawnInput = nullptr;
    m_targetTimeInput = nullptr;
    m_nerveInput = nullptr;
    m_fatigueInput = nullptr;
    m_cpsInput = nullptr;

    m_timingsTextSlider = nullptr;
    m_timingsTextInput = nullptr;
    m_noteTextSlider = nullptr;
    m_noteTextInput = nullptr;
    m_showTimingsToggle = nullptr;
    m_showNotesToggle = nullptr;
}

void SettingsPopup::rebuildTabBar() {
    if (!m_tabMenu) return;
    m_tabMenu->removeAllChildren();

    struct TabDef {
        SettingsTab id;
        const char* name;
    };
    const TabDef tabs[] = {
        { SettingsTab::Display,   "Display"   },
        { SettingsTab::Labels,    "Labels"    },
        { SettingsTab::Precision, "Precision" },
        { SettingsTab::LStarCalc, "L* Calc"   },
    };

    float centerX = m_mainLayer->getContentSize().width / 2.f;
    constexpr float btnW = 98.f;
    constexpr float btnH = 22.f;
    constexpr float gap = 7.f;
    constexpr int count = 4;
    float totalW = count * btnW + (count - 1) * gap;
    float startX = centerX - totalW / 2.f + btnW / 2.f;
    float tabY = 242.f;

    for (int i = 0; i < count; ++i) {
        bool active = (tabs[i].id == m_currentTab);

        auto container = CCNode::create();
        container->setContentSize({ btnW, btnH });

        auto bg = CCScale9Sprite::create(active ? "GJ_button_01.png" : "GJ_button_04.png");
        bg->setContentSize({ btnW, btnH });
        bg->setPosition({ btnW / 2.f, btnH / 2.f });
        if (!active) {
            bg->setOpacity(190);
        }
        container->addChild(bg);

        auto lbl = geode::Label::create(tabs[i].name, "bigFont.fnt");
        lbl->setLimitLabelWidth(btnW - 10.f, 0.36f, 0.2f);
        lbl->setPosition({ btnW / 2.f, btnH / 2.f + 1.f });
        lbl->setColor(active ? ccColor3B{ 255, 255, 255 } : ccColor3B{ 210, 210, 210 });
        container->addChild(lbl);

        auto btn = CCMenuItemSpriteExtra::create(
            container,
            this,
            menu_selector(SettingsPopup::onTabClicked)
        );
        btn->setTag(static_cast<int>(tabs[i].id));
        btn->setPosition({ startX + i * (btnW + gap), tabY });
        m_tabMenu->addChild(btn);
    }
}

void SettingsPopup::onTabClicked(CCObject* sender) {
    auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
    if (!btn) return;
    auto target = static_cast<SettingsTab>(btn->getTag());
    if (target == m_currentTab) return;
    switchTab(target);
}

void SettingsPopup::switchTab(SettingsTab tab) {
    // 离开 L* Calc 页时确保输入已落盘
    if (m_currentTab == SettingsTab::LStarCalc && m_tpsInput) {
        saveCalcInputs();
    }

    m_currentTab = tab;
    s_lastTab = tab;

    clearTabPointers();
    if (m_tabContent) {
        m_tabContent->removeAllChildrenWithCleanup(true);
    }

    rebuildTabBar();

    switch (tab) {
    case SettingsTab::Display:   buildDisplayTab();   break;
    case SettingsTab::Labels:    buildLabelsTab();    break;
    case SettingsTab::Precision: buildPrecisionTab(); break;
    case SettingsTab::LStarCalc: buildCalcTab();      break;
    }
}

// Tab 1: Display（圆圈 / 标记数字 / HUD 文字与行距 / Precision 文字）
void SettingsPopup::buildDisplayTab() {
    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_tabContent->addChild(menu);

    auto addRow = [&](const char* title, float y, float& targetVar, float minV, float maxV,
        float hardMin, const char* fmtStr, Slider*& outSlider, TextInput*& outInput) {
            auto lbl = geode::Label::create(title, "bigFont.fnt");
            lbl->setAnchorPoint({ 1.f, 0.5f });
            lbl->setLimitLabelWidth(134.f, 0.31f, 0.18f);
            lbl->setPosition({ 158.f, y });
            m_tabContent->addChild(lbl);

            auto slider = Slider::create(this, menu_selector(SettingsPopup::onDisplaySliderChanged), 0.55f);
            slider->setPosition({ 248.f, y });
            slider->setValue(toNorm(targetVar, minV, maxV));
            slider->updateBar();
            m_tabContent->addChild(slider);
            outSlider = slider;

            auto input = TextInput::create(68.f, "0.0");
            input->setPosition({ 378.f, y });
            input->setScale(0.56f);
            input->setFilter("0123456789.");
            input->setNumericMode(true);
            input->setString(fmt::format(fmt::runtime(fmtStr), targetVar));
            input->setCallback([this, &targetVar, minV, maxV, hardMin, slider](std::string const& text) {
                if (m_suppressCallbacks || text.empty()) return;
                try {
                    float val = std::stof(text);
                    if (!std::isfinite(val) || val < hardMin) return;
                    targetVar = val;
                    if (slider) {
                        slider->setValue(toNorm(val, minV, maxV));
                        slider->updateBar();
                    }
                    saveVisualSettings();
                    triggerVisualRefresh();
                }
                catch (...) {}
                });
            m_tabContent->addChild(input);
            outInput = input;
        };

    addRow("Circle Size:", 215.0f, g_markerCircleScale, kCircleMin, kCircleMax, 0.05f, "{:.2f}", m_circleScaleSlider, m_circleScaleInput);
    addRow("Marker Num Size:", 197.5f, g_markerTextScale, kMarkerTextMin, kMarkerTextMax, 0.05f, "{:.2f}", m_markerTextSlider, m_markerTextInput);
    addRow("HUD Text Size:", 180.0f, g_hudTextScale, kHudTextMin, kHudTextMax, 0.05f, "{:.2f}", m_hudTextSlider, m_hudTextInput);
    addRow("HUD Line Spacing:", 162.5f, g_hudLineSpacing, kHudSpaceMin, kHudSpaceMax, 2.0f, "{:.1f}", m_hudSpacingSlider, m_hudSpacingInput);
    addRow("Precision Size:", 145.0f, g_precTextScale, kPrecTextMin, kPrecTextMax, 0.05f, "{:.2f}", m_precTextSlider, m_precTextInput);
    addRow("Prec. Spacing:", 127.5f, g_precLineSpacing, kPrecSpaceMin, kPrecSpaceMax, 2.0f, "{:.1f}", m_precSpacingSlider, m_precSpacingInput);
    addRow("Timings Size:", 110.0f, g_timingsTextScale, kTimingsTextMin, kTimingsTextMax, 0.05f, "{:.2f}", m_timingsTextSlider, m_timingsTextInput);
    addRow("Note Size:", 92.5f, g_noteTextScale, kNoteTextMin, kNoteTextMax, 0.05f, "{:.2f}", m_noteTextSlider, m_noteTextInput);

    // 底部第 1 排：Auto-Save | Interval (s) | Play Audio
    auto autoSaveLbl = geode::Label::create("Auto-Save:", "bigFont.fnt");
    autoSaveLbl->setAnchorPoint({ 1.f, 0.5f });
    autoSaveLbl->setLimitLabelWidth(84.f, 0.31f, 0.18f);
    autoSaveLbl->setPosition({ 102.f, 73.f });
    m_tabContent->addChild(autoSaveLbl);

    m_autoSaveToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleAutoSave), 0.52f
    );
    m_autoSaveToggle->toggle(g_autoSaveEnabled);
    m_autoSaveToggle->setPosition({ 120.f, 73.f });
    menu->addChild(m_autoSaveToggle);

    auto intervalLbl = geode::Label::create("Interval (s):", "bigFont.fnt");
    intervalLbl->setAnchorPoint({ 1.f, 0.5f });
    intervalLbl->setLimitLabelWidth(96.f, 0.31f, 0.18f);
    intervalLbl->setPosition({ 238.f, 73.f });
    m_tabContent->addChild(intervalLbl);

    m_autoSaveIntervalInput = TextInput::create(62.f, "180");
    m_autoSaveIntervalInput->setPosition({ 264.f, 73.f });
    m_autoSaveIntervalInput->setScale(0.56f);
    m_autoSaveIntervalInput->setFilter("0123456789");
    m_autoSaveIntervalInput->setNumericMode(true);
    m_autoSaveIntervalInput->setString(std::to_string(g_autoSaveInterval));
    m_autoSaveIntervalInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks || text.empty()) return;
        try {
            int val = std::stoi(text);
            if (val < 1) return;
            g_autoSaveInterval = std::clamp(val, 1, 86400);
            saveSettings();
        }
        catch (...) {}
        });
    m_tabContent->addChild(m_autoSaveIntervalInput);

    auto audioLbl = geode::Label::create("Play Audio:", "bigFont.fnt");
    audioLbl->setAnchorPoint({ 1.f, 0.5f });
    audioLbl->setLimitLabelWidth(84.f, 0.31f, 0.18f);
    audioLbl->setPosition({ 386.f, 73.f });
    m_tabContent->addChild(audioLbl);

    m_playAudioToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onTogglePlayAudio), 0.52f
    );
    m_playAudioToggle->toggle(g_playAudio);
    m_playAudioToggle->setPosition({ 404.f, 73.f });
    menu->addChild(m_playAudioToggle);

    // 底部第 2 排：Input Timeline | Count Labels | Show Timings
    auto timelineLbl = geode::Label::create("Input Timeline:", "bigFont.fnt");
    timelineLbl->setAnchorPoint({ 1.f, 0.5f });
    timelineLbl->setLimitLabelWidth(96.f, 0.31f, 0.18f);
    timelineLbl->setPosition({ 122.f, 52.f });
    m_tabContent->addChild(timelineLbl);

    m_timelineToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleInputTimeline), 0.52f
    );
    m_timelineToggle->toggle(g_showInputTimeline);
    m_timelineToggle->setPosition({ 140.f, 52.f });
    menu->addChild(m_timelineToggle);

    auto hudLabelsLbl = geode::Label::create("Count Labels:", "bigFont.fnt");
    hudLabelsLbl->setAnchorPoint({ 1.f, 0.5f });
    hudLabelsLbl->setLimitLabelWidth(96.f, 0.31f, 0.18f);
    hudLabelsLbl->setPosition({ 262.f, 52.f });
    m_tabContent->addChild(hudLabelsLbl);

    m_hudLabelsToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleHudLabels), 0.52f
    );
    m_hudLabelsToggle->toggle(g_showHudLabels);
    m_hudLabelsToggle->setPosition({ 280.f, 52.f });
    menu->addChild(m_hudLabelsToggle);

    auto timingsLbl = geode::Label::create("Show Timings:", "bigFont.fnt");
    timingsLbl->setAnchorPoint({ 1.f, 0.5f });
    timingsLbl->setLimitLabelWidth(92.f, 0.31f, 0.18f);
    timingsLbl->setPosition({ 386.f, 52.f });
    m_tabContent->addChild(timingsLbl);

    m_showTimingsToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleShowTimings), 0.52f
    );
    m_showTimingsToggle->toggle(g_showTimings);
    m_showTimingsToggle->setPosition({ 404.f, 52.f });
    menu->addChild(m_showTimingsToggle);

    // 底部第 3 排：Show Notes | Reset Visuals
    auto notesLbl = geode::Label::create("Show Notes:", "bigFont.fnt");
    notesLbl->setAnchorPoint({ 1.f, 0.5f });
    notesLbl->setLimitLabelWidth(96.f, 0.31f, 0.18f);
    notesLbl->setPosition({ 122.f, 29.f });
    m_tabContent->addChild(notesLbl);

    m_showNotesToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleShowNotes), 0.52f
    );
    m_showNotesToggle->toggle(g_showNotes);
    m_showNotesToggle->setPosition({ 140.f, 29.f });
    menu->addChild(m_showNotesToggle);

    auto resetSpr = ButtonSprite::create("Reset Visuals", "goldFont.fnt", "GJ_button_05.png", 0.8f);
    resetSpr->setScale(0.56f);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(SettingsPopup::onResetVisuals));
    resetBtn->setPosition({ 312.f, 29.f });
    menu->addChild(resetBtn);
}

void SettingsPopup::onDisplaySliderChanged(CCObject*) {
    m_suppressCallbacks = true;

    auto syncOne = [](Slider* slider, TextInput* input, float& targetVar, float minV, float maxV, const char* fmtStr) {
        if (!slider) return;
        float val = fromNorm(slider->getValue(), minV, maxV);
        if (std::abs(val - targetVar) > 1e-4f) {
            targetVar = val;
            if (input) input->setString(fmt::format(fmt::runtime(fmtStr), val));
        }
        };

    syncOne(m_circleScaleSlider, m_circleScaleInput, g_markerCircleScale, kCircleMin, kCircleMax, "{:.2f}");
    syncOne(m_markerTextSlider, m_markerTextInput, g_markerTextScale, kMarkerTextMin, kMarkerTextMax, "{:.2f}");
    syncOne(m_hudTextSlider, m_hudTextInput, g_hudTextScale, kHudTextMin, kHudTextMax, "{:.2f}");
    syncOne(m_hudSpacingSlider, m_hudSpacingInput, g_hudLineSpacing, kHudSpaceMin, kHudSpaceMax, "{:.1f}");
    syncOne(m_precTextSlider, m_precTextInput, g_precTextScale, kPrecTextMin, kPrecTextMax, "{:.2f}");
    syncOne(m_precSpacingSlider, m_precSpacingInput, g_precLineSpacing, kPrecSpaceMin, kPrecSpaceMax, "{:.1f}");
    syncOne(m_timingsTextSlider, m_timingsTextInput, g_timingsTextScale, kTimingsTextMin, kTimingsTextMax, "{:.2f}");
    syncOne(m_noteTextSlider, m_noteTextInput, g_noteTextScale, kNoteTextMin, kNoteTextMax, "{:.2f}");

    m_suppressCallbacks = false;

    saveVisualSettings();
    triggerVisualRefresh();
}

void SettingsPopup::onResetVisuals(CCObject*) {
    resetVisualSettingsToDefault();
    if (m_currentTab == SettingsTab::Display) {
        m_suppressCallbacks = true;
        if (m_circleScaleSlider) { m_circleScaleSlider->setValue(toNorm(g_markerCircleScale, kCircleMin, kCircleMax)); m_circleScaleSlider->updateBar(); }
        if (m_circleScaleInput)  m_circleScaleInput->setString(fmt::format("{:.2f}", g_markerCircleScale));
        if (m_markerTextSlider) { m_markerTextSlider->setValue(toNorm(g_markerTextScale, kMarkerTextMin, kMarkerTextMax)); m_markerTextSlider->updateBar(); }
        if (m_markerTextInput)   m_markerTextInput->setString(fmt::format("{:.2f}", g_markerTextScale));
        if (m_hudTextSlider) { m_hudTextSlider->setValue(toNorm(g_hudTextScale, kHudTextMin, kHudTextMax)); m_hudTextSlider->updateBar(); }
        if (m_hudTextInput)      m_hudTextInput->setString(fmt::format("{:.2f}", g_hudTextScale));
        if (m_hudSpacingSlider) { m_hudSpacingSlider->setValue(toNorm(g_hudLineSpacing, kHudSpaceMin, kHudSpaceMax)); m_hudSpacingSlider->updateBar(); }
        if (m_hudSpacingInput)   m_hudSpacingInput->setString(fmt::format("{:.1f}", g_hudLineSpacing));
        if (m_precTextSlider) { m_precTextSlider->setValue(toNorm(g_precTextScale, kPrecTextMin, kPrecTextMax)); m_precTextSlider->updateBar(); }
        if (m_precTextInput)     m_precTextInput->setString(fmt::format("{:.2f}", g_precTextScale));
        if (m_precSpacingSlider) { m_precSpacingSlider->setValue(toNorm(g_precLineSpacing, kPrecSpaceMin, kPrecSpaceMax)); m_precSpacingSlider->updateBar(); }
        if (m_precSpacingInput)  m_precSpacingInput->setString(fmt::format("{:.1f}", g_precLineSpacing));
        if (m_timelineToggle)  m_timelineToggle->toggle(g_showInputTimeline);
        if (m_hudLabelsToggle) m_hudLabelsToggle->toggle(g_showHudLabels);
        if (m_timingsTextSlider) { m_timingsTextSlider->setValue(toNorm(g_timingsTextScale, kTimingsTextMin, kTimingsTextMax)); m_timingsTextSlider->updateBar(); }
        if (m_timingsTextInput)  m_timingsTextInput->setString(fmt::format("{:.2f}", g_timingsTextScale));
        if (m_noteTextSlider) { m_noteTextSlider->setValue(toNorm(g_noteTextScale, kNoteTextMin, kNoteTextMax)); m_noteTextSlider->updateBar(); }
        if (m_noteTextInput)     m_noteTextInput->setString(fmt::format("{:.2f}", g_noteTextScale));
        if (m_showTimingsToggle) m_showTimingsToggle->toggle(g_showTimings);
        if (m_showNotesToggle)   m_showNotesToggle->toggle(g_showNotes);
        m_suppressCallbacks = false;
    }
}

void SettingsPopup::onToggleInputTimeline(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        g_showInputTimeline = !toggle->isToggled();
        saveVisualSettings();
        triggerVisualRefresh();
    }
}

void SettingsPopup::onToggleHudLabels(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        g_showHudLabels = !toggle->isToggled();
        saveVisualSettings();
        triggerVisualRefresh();
    }
}

void SettingsPopup::onToggleShowTimings(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        g_showTimings = !toggle->isToggled();
        saveVisualSettings();
        triggerVisualRefresh();
    }
}

void SettingsPopup::onToggleShowNotes(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        g_showNotes = !toggle->isToggled();
        saveVisualSettings();
        triggerVisualRefresh();
    }
}

void SettingsPopup::onToggleAutoSave(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        g_autoSaveEnabled = !toggle->isToggled();
        if (g_autoSaveEnabled) {
            // 重新开启时重置计时起点，避免立刻触发一次预期外的保存
            g_lastAutoSaveTime = std::chrono::steady_clock::now();
        }
        saveSettings();
    }
}

void SettingsPopup::onTogglePlayAudio(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        g_playAudio = !toggle->isToggled();
        if (!g_playAudio) {
            SoundManager::stopAll();
        }
        saveSettings();
    }
}

// Tab 2: Labels
void SettingsPopup::buildLabelsTab() {
    float centerX = m_mainLayer->getContentSize().width / 2.f;
    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_tabContent->addChild(menu);

    // 第一行：ID (< [input] >) | I/F 开关 | Show HUD 开关
    auto idLbl = geode::Label::create("ID:", "bigFont.fnt");
    idLbl->setScale(0.38f);
    idLbl->setPosition({ 48.f, 198.f });
    m_tabContent->addChild(idLbl);

    auto prevSpr = CCSprite::createWithSpriteFrameName("edit_leftBtn_001.png");
    prevSpr->setScale(0.42f);
    auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(SettingsPopup::onLabelPrevId));
    prevBtn->setPosition({ 76.f, 198.f });
    menu->addChild(prevBtn);

    m_labelIdInput = TextInput::create(52.f, "0");
    m_labelIdInput->setPosition({ 112.f, 198.f });
    m_labelIdInput->setScale(0.8f);
    m_labelIdInput->setFilter("0123456789");
    m_labelIdInput->setNumericMode(true);
    m_labelIdInput->setString(std::to_string(m_lastLabelId));
    m_labelIdInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks || text.empty()) return;
        try { m_lastLabelId = std::clamp(std::stoi(text), 0, 99); }
        catch (...) {}
        this->loadLabelPreset();
        });
    m_tabContent->addChild(m_labelIdInput);

    auto nextSpr = CCSprite::createWithSpriteFrameName("edit_rightBtn_001.png");
    nextSpr->setScale(0.42f);
    auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(SettingsPopup::onLabelNextId));
    nextBtn->setPosition({ 148.f, 198.f });
    menu->addChild(nextBtn);

    auto ifLbl = geode::Label::create("I/F:", "bigFont.fnt");
    ifLbl->setScale(0.36f);
    ifLbl->setPosition({ 200.f, 198.f });
    m_tabContent->addChild(ifLbl);

    m_labelIfToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onLabelIFToggle), 0.62f
    );
    m_labelIfToggle->setPosition({ 232.f, 198.f });
    menu->addChild(m_labelIfToggle);

    auto hudLbl = geode::Label::create("Show HUD:", "bigFont.fnt");
    hudLbl->setScale(0.36f);
    hudLbl->setPosition({ 328.f, 198.f });
    m_tabContent->addChild(hudLbl);

    m_labelHudToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onLabelHudToggle), 0.62f
    );
    m_labelHudToggle->setPosition({ 392.f, 198.f });
    menu->addChild(m_labelHudToggle);

    // 第二行：Min / Max 与 Color
    m_labelMinLbl = geode::Label::create("Min Win:", "bigFont.fnt");
    m_labelMinLbl->setAnchorPoint({ 1.f, 0.5f });
    m_labelMinLbl->setScale(0.35f);
    m_labelMinLbl->setPosition({ 94.f, 158.f });
    m_tabContent->addChild(m_labelMinLbl);

    m_labelMinInput = TextInput::create(70.f, "0");
    m_labelMinInput->setPosition({ 134.f, 158.f });
    m_labelMinInput->setScale(0.8f);
    m_labelMinInput->setFilter("0123456789./");
    m_labelMinInput->setNumericMode(true);
    m_labelMinInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks) return;
        if (m_labelCurrentUseIF) m_labelMinIFStr = text;
        else m_labelMinWinStr = text;
        this->saveLabelPreset();
        });
    m_tabContent->addChild(m_labelMinInput);

    m_labelMaxLbl = geode::Label::create("Max Win:", "bigFont.fnt");
    m_labelMaxLbl->setAnchorPoint({ 1.f, 0.5f });
    m_labelMaxLbl->setScale(0.35f);
    m_labelMaxLbl->setPosition({ 242.f, 158.f });
    m_tabContent->addChild(m_labelMaxLbl);

    m_labelMaxInput = TextInput::create(74.f, "999999");
    m_labelMaxInput->setPosition({ 284.f, 158.f });
    m_labelMaxInput->setScale(0.8f);
    m_labelMaxInput->setFilter("0123456789./");
    m_labelMaxInput->setNumericMode(true);
    m_labelMaxInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks) return;
        if (m_labelCurrentUseIF) m_labelMaxIFStr = text;
        else m_labelMaxWinStr = text;
        this->saveLabelPreset();
        });
    m_tabContent->addChild(m_labelMaxInput);

    auto colorLbl = geode::Label::create("Color:", "bigFont.fnt");
    colorLbl->setScale(0.35f);
    colorLbl->setPosition({ 358.f, 158.f });
    m_tabContent->addChild(colorLbl);

    m_labelColorSprite = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
    auto colorWrapper = CCNode::create();
    colorWrapper->setContentSize(m_labelColorSprite->getContentSize());
    m_labelColorSprite->setPosition(colorWrapper->getContentSize() / 2.f);
    colorWrapper->addChild(m_labelColorSprite);
    colorWrapper->setScale(0.6f);

    auto colorBtn = CCMenuItemSpriteExtra::create(colorWrapper, this, menu_selector(SettingsPopup::onLabelColorBtn));
    colorBtn->setPosition({ 402.f, 158.f });
    menu->addChild(colorBtn);

    // 第三行：HUD Text
    auto txtLbl = geode::Label::create("HUD Text:", "bigFont.fnt");
    txtLbl->setAnchorPoint({ 1.f, 0.5f });
    txtLbl->setScale(0.35f);
    txtLbl->setPosition({ 102.f, 118.f });
    m_tabContent->addChild(txtLbl);

    m_labelTextInput = TextInput::create(300.f, "HUD Display Text");
    m_labelTextInput->setPosition({ 262.f, 118.f });
    m_labelTextInput->setScale(0.85f);
    m_labelTextInput->setFilter(kAsciiFilter);
    m_labelTextInput->setCallback([this](std::string const&) {
        if (!m_suppressCallbacks) this->saveLabelPreset();
        });
    m_tabContent->addChild(m_labelTextInput);

    // 第四行：Audio Path + Browse
    auto audioLbl = geode::Label::create("Audio:", "bigFont.fnt");
    audioLbl->setAnchorPoint({ 1.f, 0.5f });
    audioLbl->setScale(0.35f);
    audioLbl->setPosition({ 102.f, 78.f });
    m_tabContent->addChild(audioLbl);

    m_labelAudioInput = TextInput::create(220.f, "Audio Path");
    m_labelAudioInput->setPosition({ 220.f, 78.f });
    m_labelAudioInput->setScale(0.85f);
    m_labelAudioInput->setFilter(kAsciiFilter);
    m_labelAudioInput->setCallback([this](std::string const&) {
        if (!m_suppressCallbacks) this->saveLabelPreset();
        });
    m_tabContent->addChild(m_labelAudioInput);

    auto browseSpr = ButtonSprite::create("Browse");
    browseSpr->setScale(0.62f);
    auto browseBtn = CCMenuItemSpriteExtra::create(browseSpr, this, menu_selector(SettingsPopup::onLabelBrowseAudio));
    browseBtn->setPosition({ 374.f, 78.f });
    menu->addChild(browseBtn);

    // 第五行：Reset All
    auto resetSpr = ButtonSprite::create("Reset All Labels", "goldFont.fnt", "GJ_button_05.png", 0.8f);
    resetSpr->setScale(0.58f);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(SettingsPopup::onLabelResetAll));
    resetBtn->setPosition({ centerX, 34.f });
    menu->addChild(resetBtn);

    loadLabelPreset();
}

void SettingsPopup::onLabelPrevId(CCObject*) {
    m_lastLabelId = std::max(0, m_lastLabelId - 1);
    m_suppressCallbacks = true;
    if (m_labelIdInput) m_labelIdInput->setString(std::to_string(m_lastLabelId));
    m_suppressCallbacks = false;
    loadLabelPreset();
}

void SettingsPopup::onLabelNextId(CCObject*) {
    m_lastLabelId = std::min(99, m_lastLabelId + 1);
    m_suppressCallbacks = true;
    if (m_labelIdInput) m_labelIdInput->setString(std::to_string(m_lastLabelId));
    m_suppressCallbacks = false;
    loadLabelPreset();
}

void SettingsPopup::loadLabelPreset() {
    std::string idStr = m_labelIdInput ? m_labelIdInput->getString() : std::to_string(m_lastLabelId);
    if (idStr.empty()) return;

    m_suppressCallbacks = true;
    if (g_labelPresets.contains(idStr)) {
        auto& p = g_labelPresets[idStr];
        m_labelCurrentUseIF = p.useIF;
        if (m_labelIfToggle) m_labelIfToggle->toggle(m_labelCurrentUseIF);

        m_labelMinWinStr = p.minWindowStr;
        m_labelMaxWinStr = p.maxWindowStr;
        m_labelMinIFStr = p.minIFStr;
        m_labelMaxIFStr = p.maxIFStr;

        if (m_labelCurrentUseIF) {
            if (m_labelMinLbl) m_labelMinLbl->setString("Min I/F:");
            if (m_labelMaxLbl) m_labelMaxLbl->setString("Max I/F:");
            if (m_labelMinInput) m_labelMinInput->setString(p.minIFStr);
            if (m_labelMaxInput) m_labelMaxInput->setString(p.maxIFStr);
        }
        else {
            if (m_labelMinLbl) m_labelMinLbl->setString("Min Win:");
            if (m_labelMaxLbl) m_labelMaxLbl->setString("Max Win:");
            if (m_labelMinInput) m_labelMinInput->setString(p.minWindowStr);
            if (m_labelMaxInput) m_labelMaxInput->setString(p.maxWindowStr);
        }

        if (m_labelTextInput) m_labelTextInput->setString(p.text);
        if (m_labelAudioInput) m_labelAudioInput->setString(p.audioPath);

        m_labelCurrentColor = p.color;
        if (m_labelColorSprite) {
            m_labelColorSprite->setColor({
                static_cast<GLubyte>(p.color.r * 255),
                static_cast<GLubyte>(p.color.g * 255),
                static_cast<GLubyte>(p.color.b * 255)
                });
            m_labelColorSprite->setOpacity(static_cast<GLubyte>(p.color.a * 255));
        }

        m_labelCurrentShowInHud = p.showInHud;
        if (m_labelHudToggle) m_labelHudToggle->toggle(m_labelCurrentShowInHud);
    }
    else {
        m_labelCurrentUseIF = false;
        if (m_labelIfToggle) m_labelIfToggle->toggle(false);

        m_labelMinWinStr = idStr;
        m_labelMaxWinStr = idStr;
        m_labelMinIFStr = "";
        m_labelMaxIFStr = "";

        if (m_labelMinLbl) m_labelMinLbl->setString("Min Win:");
        if (m_labelMaxLbl) m_labelMaxLbl->setString("Max Win:");
        if (m_labelMinInput) m_labelMinInput->setString(idStr);
        if (m_labelMaxInput) m_labelMaxInput->setString(idStr);
        if (m_labelTextInput) m_labelTextInput->setString(idStr);
        if (m_labelAudioInput) m_labelAudioInput->setString("");

        m_labelCurrentColor = { 1.f, 1.f, 1.f, 1.f };
        if (m_labelColorSprite) {
            m_labelColorSprite->setColor({ 255, 255, 255 });
            m_labelColorSprite->setOpacity(255);
        }

        m_labelCurrentShowInHud = false;
        if (m_labelHudToggle) m_labelHudToggle->toggle(false);
    }
    m_suppressCallbacks = false;
}

void SettingsPopup::saveLabelPreset() {
    std::string idStr = m_labelIdInput ? m_labelIdInput->getString() : "";
    if (idStr.empty()) return;

    LabelPreset p;
    try { p.id = std::stoi(idStr); }
    catch (...) { p.id = 0; }

    p.useIF = m_labelCurrentUseIF;
    p.minWindowStr = m_labelMinWinStr;
    p.maxWindowStr = m_labelMaxWinStr;
    p.minIFStr = m_labelMinIFStr;
    p.maxIFStr = m_labelMaxIFStr;
    p.text = m_labelTextInput ? m_labelTextInput->getString() : "";
    p.audioPath = m_labelAudioInput ? m_labelAudioInput->getString() : "";
    p.color = m_labelCurrentColor;
    p.showInHud = m_labelCurrentShowInHud;
    p.updateBounds();

    g_labelPresets[idStr] = p;
    saveSettings();
    triggerHUDRefresh();
}

void SettingsPopup::onLabelIFToggle(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        if (m_labelCurrentUseIF) {
            if (m_labelMinInput) m_labelMinIFStr = m_labelMinInput->getString();
            if (m_labelMaxInput) m_labelMaxIFStr = m_labelMaxInput->getString();
        }
        else {
            if (m_labelMinInput) m_labelMinWinStr = m_labelMinInput->getString();
            if (m_labelMaxInput) m_labelMaxWinStr = m_labelMaxInput->getString();
        }

        m_labelCurrentUseIF = !toggle->isToggled();

        m_suppressCallbacks = true;
        if (m_labelCurrentUseIF) {
            if (m_labelMinLbl) m_labelMinLbl->setString("Min I/F:");
            if (m_labelMaxLbl) m_labelMaxLbl->setString("Max I/F:");
            if (m_labelMinInput) m_labelMinInput->setString(m_labelMinIFStr.empty() ? "1" : m_labelMinIFStr);
            if (m_labelMaxInput) m_labelMaxInput->setString(m_labelMaxIFStr.empty() ? "999999" : m_labelMaxIFStr);
        }
        else {
            if (m_labelMinLbl) m_labelMinLbl->setString("Min Win:");
            if (m_labelMaxLbl) m_labelMaxLbl->setString("Max Win:");
            if (m_labelMinInput) m_labelMinInput->setString(m_labelMinWinStr.empty() ? "0" : m_labelMinWinStr);
            if (m_labelMaxInput) m_labelMaxInput->setString(m_labelMaxWinStr.empty() ? "999999" : m_labelMaxWinStr);
        }
        m_suppressCallbacks = false;

        saveLabelPreset();
    }
}

void SettingsPopup::onLabelHudToggle(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        m_labelCurrentShowInHud = !toggle->isToggled();
        saveLabelPreset();
    }
}

void SettingsPopup::onLabelColorBtn(CCObject*) {
    Ref<SettingsPopup> safeThis = this;
    auto popup = geode::ColorPickPopup::create({
        static_cast<GLubyte>(m_labelCurrentColor.r * 255),
        static_cast<GLubyte>(m_labelCurrentColor.g * 255),
        static_cast<GLubyte>(m_labelCurrentColor.b * 255),
        static_cast<GLubyte>(m_labelCurrentColor.a * 255)
        });
    popup->setCallback([safeThis](ccColor4B color) {
        if (!safeThis || !safeThis->getParent() || safeThis->m_currentTab != SettingsTab::Labels) return;
        safeThis->m_labelCurrentColor = {
            color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f
        };
        if (safeThis->m_labelColorSprite) {
            safeThis->m_labelColorSprite->setColor({ color.r, color.g, color.b });
            safeThis->m_labelColorSprite->setOpacity(color.a);
        }
        safeThis->saveLabelPreset();
        });
    popup->show();
}

void SettingsPopup::onLabelBrowseAudio(CCObject*) {
#if defined(GEODE_IS_ANDROID) || defined(GEODE_IS_IOS)
    Ref<SettingsPopup> safeThis = this;
    auto popup = MobileAudioPickerPopup::create([safeThis](std::string const& selectedPath) {
        if (safeThis && safeThis->getParent() &&
            safeThis->m_currentTab == SettingsTab::Labels && safeThis->m_labelAudioInput) {
            safeThis->m_labelAudioInput->setString(selectedPath);
            safeThis->saveLabelPreset();
        }
        });
    if (popup) popup->showInstant();
#else
    file::FilePickOptions options;
    options.filters.push_back({ "Audio Files", { "*.ogg", "*.mp3", "*.wav" } });

    Ref<SettingsPopup> safeThis = this;
    async::spawn(
        file::pick(file::PickMode::OpenFile, options),
        [safeThis](Result<std::optional<asp::fs::Path>> result) {
            if (!result.isOk()) return;
            auto opt = result.unwrap();
            if (!opt.has_value()) return;
            if (safeThis && safeThis->getParent() &&
                safeThis->m_currentTab == SettingsTab::Labels && safeThis->m_labelAudioInput) {
                safeThis->m_labelAudioInput->setString(opt.value().string());
                safeThis->saveLabelPreset();
            }
        }
    );
#endif
}

void SettingsPopup::onLabelResetAll(CCObject*) {
    Ref<SettingsPopup> safeThis = this;
    auto alert = geode::createQuickPopup(
        "Reset All Labels",
        "Are you sure you want to clear <cr>ALL label presets</c>?",
        "Cancel", "Reset",
        [safeThis](auto, bool btn2) {
            if (!btn2) return;
            g_labelPresets.clear();
            saveSettings();
            triggerHUDRefresh();
            if (safeThis && safeThis->getParent() && safeThis->m_currentTab == SettingsTab::Labels) {
                safeThis->loadLabelPreset();
            }
            auto ok = FLAlertLayer::create("Success", "All label presets have been cleared.", "OK");
            ok->show(); stopAlertAnimation(ok);
        }
    );
    stopAlertAnimation(alert);
}

// Tab 3: Precision
void SettingsPopup::buildPrecisionTab() {
    float centerX = m_mainLayer->getContentSize().width / 2.f;
    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_tabContent->addChild(menu);

    auto addToggle = [&](const char* name, bool state, SEL_MenuHandler selector, float labelX, float toggleX, float y) {
        auto lbl = geode::Label::create(name, "bigFont.fnt");
        lbl->setAnchorPoint({ 0.f, 0.5f });
        lbl->setLimitLabelWidth(toggleX - labelX - 24.f, 0.36f, 0.2f);
        lbl->setPosition({ labelX, y });
        m_tabContent->addChild(lbl);

        auto toggle = CCMenuItemToggler::createWithStandardSprites(this, selector, 0.62f);
        toggle->toggle(state);
        toggle->setPosition({ toggleX, y });
        menu->addChild(toggle);
        };

    addToggle("Base L*", g_showBase, menu_selector(SettingsPopup::onTBase), 40.f, 190.f, 204.f);
    addToggle("Nerve L*", g_showN, menu_selector(SettingsPopup::onTN), 40.f, 190.f, 176.f);
    addToggle("Fatigue L*", g_showF, menu_selector(SettingsPopup::onTF), 40.f, 190.f, 148.f);
    addToggle("CPS L*", g_showC, menu_selector(SettingsPopup::onTC), 40.f, 190.f, 120.f);
    addToggle("Percentage", g_showPercent, menu_selector(SettingsPopup::onTPercent), 40.f, 190.f, 92.f);

    addToggle("Nerve+Fatigue", g_showNF, menu_selector(SettingsPopup::onTNF), 230.f, 405.f, 204.f);
    addToggle("Nerve+CPS", g_showNC, menu_selector(SettingsPopup::onTNC), 230.f, 405.f, 176.f);
    addToggle("Fatigue+CPS", g_showFC, menu_selector(SettingsPopup::onTFC), 230.f, 405.f, 148.f);
    addToggle("Nerve+Fatigue+CPS", g_showNFC, menu_selector(SettingsPopup::onTNFC), 230.f, 405.f, 120.f);

    m_calcBtnLabel = geode::Label::create("Start Calculation", "bigFont.fnt");
    m_calcBtnLabel->setLimitLabelWidth(185.f, 0.42f, 0.25f);

    auto btnContainer = CCNode::create();
    btnContainer->setContentSize({ 200.f, 32.f });

    auto bg = CCScale9Sprite::create("GJ_button_01.png");
    bg->setContentSize({ 200.f, 32.f });
    bg->setPosition(btnContainer->getContentSize() / 2.f);
    btnContainer->addChild(bg);

    m_calcBtnLabel->setPosition(btnContainer->getContentSize() / 2.f);
    btnContainer->addChild(m_calcBtnLabel);

    auto calcBtn = CCMenuItemSpriteExtra::create(btnContainer, this, menu_selector(SettingsPopup::onToggleCalc));
    calcBtn->setPosition({ centerX, 38.f });
    menu->addChild(calcBtn);
}

void SettingsPopup::onTBase(CCObject*) { g_showBase = !g_showBase; saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTN(CCObject*) { g_showN = !g_showN;    saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTF(CCObject*) { g_showF = !g_showF;    saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTC(CCObject*) { g_showC = !g_showC;    saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTNF(CCObject*) { g_showNF = !g_showNF;   saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTNC(CCObject*) { g_showNC = !g_showNC;   saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTFC(CCObject*) { g_showFC = !g_showFC;   saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTNFC(CCObject*) { g_showNFC = !g_showNFC;  saveSettings(); triggerVisualRefresh(); }
void SettingsPopup::onTPercent(CCObject*) { g_showPercent = !g_showPercent; saveSettings(); triggerVisualRefresh(); }

void SettingsPopup::onToggleCalc(CCObject*) {
    if (g_isCalculating.load()) stopGlobalRecalc();
    else startGlobalRecalc();
}

// Tab 4: L* Calc
void SettingsPopup::buildCalcTab() {
    float centerX = m_mainLayer->getContentSize().width / 2.f;
    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_tabContent->addChild(menu);

    auto createRow = [&](const char* labelText, TextInput*& inputRef, float y) {
        auto lbl = geode::Label::create(labelText, "bigFont.fnt");
        lbl->setAnchorPoint({ 1.f, 0.5f });
        lbl->setLimitLabelWidth(138.f, 0.33f, 0.2f);
        lbl->setPosition({ 166.f, y });
        m_tabContent->addChild(lbl);

        inputRef = TextInput::create(230.f, "0.0", "bigFont.fnt");
        inputRef->setScale(0.62f);
        inputRef->setFilter("0123456789.");
        inputRef->setNumericMode(true);
        inputRef->setPosition({ 296.f, y });
        m_tabContent->addChild(inputRef);
        };

    float startY = 204.f;
    float stepY = 26.f;

    createRow("Windows FPS:", m_tpsInput, startY);
    createRow("Respawn (s):", m_respawnInput, startY - stepY * 1);
    createRow("Target (s):", m_targetTimeInput, startY - stepY * 2);
    createRow("Nerve (K_T):", m_nerveInput, startY - stepY * 3);
    createRow("Fatigue (K_U):", m_fatigueInput, startY - stepY * 4);
    createRow("CPS (K_C):", m_cpsInput, startY - stepY * 5);

    syncCalcInputsFromState();

    auto resetSpr = ButtonSprite::create("Reset Defaults", "goldFont.fnt", "GJ_button_05.png", 0.8f);
    resetSpr->setScale(0.64f);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(SettingsPopup::onResetCalcDefaults));
    resetBtn->setPosition({ centerX, 34.f });
    menu->addChild(resetBtn);
}

void SettingsPopup::syncCalcInputsFromState() {
    if (m_tpsInput)        m_tpsInput->setString(fmt::format("{:.2f}", g_macroFps));
    if (m_respawnInput)    m_respawnInput->setString(fmt::format("{:.2f}", g_respawnTime));
    if (m_targetTimeInput) m_targetTimeInput->setString(fmt::format("{:.1f}", g_targetTime));
    if (m_nerveInput)      m_nerveInput->setString(fmt::format("{:.16f}", g_kT));
    if (m_fatigueInput)    m_fatigueInput->setString(fmt::format("{:.16f}", g_kU));
    if (m_cpsInput)        m_cpsInput->setString(fmt::format("{:.16f}", g_kC));
}

void SettingsPopup::saveCalcInputs() {
    auto parseVal = [](TextInput* input, double defaultVal) -> double {
        if (!input) return defaultVal;
        try {
            std::string str = input->getString();
            if (str.empty()) return defaultVal;
            return std::stod(str);
        }
        catch (...) { return defaultVal; }
        };

    double newFps = parseVal(m_tpsInput, DEFAULT_MACRO_FPS);
    double newRespawn = parseVal(m_respawnInput, DEFAULT_RESPAWN_TIME);
    double newTarget = parseVal(m_targetTimeInput, DEFAULT_TARGET_TIME);
    double newKt = parseVal(m_nerveInput, DEFAULT_K_T);
    double newKu = parseVal(m_fatigueInput, DEFAULT_K_U);
    double newKc = parseVal(m_cpsInput, DEFAULT_K_C);

    if (newFps != g_macroFps || newRespawn != g_respawnTime || newTarget != g_targetTime ||
        newKt != g_kT || newKu != g_kU || newKc != g_kC) {
        g_isLStarDirty = true;
    }

    g_macroFps = newFps;
    g_respawnTime = newRespawn;
    g_targetTime = newTarget;
    g_kT = newKt;
    g_kU = newKu;
    g_kC = newKc;

    saveSettings();
}

void SettingsPopup::onResetCalcDefaults(CCObject*) {
    resetCalcSettingsToDefault();
    syncCalcInputsFromState();
    auto alert = FLAlertLayer::create("Settings Reset", "All calculation settings restored to default.", "OK");
    alert->show();
    stopAlertAnimation(alert);
}

// 生命周期与刷新
void SettingsPopup::update(float dt) {
    if (m_currentTab == SettingsTab::Precision && m_calcBtnLabel) {
        if (g_isCalculating.load()) {
            m_calcBtnLabel->setString(fmt::format("Stop ({:.1f}%)", g_calcProgress.load()).c_str());
            m_calcBtnLabel->setColor({ 255, 100, 100 });
        }
        else {
            m_calcBtnLabel->setString("Start Calculation");
            m_calcBtnLabel->setColor({ 255, 255, 255 });
        }
    }
}

void SettingsPopup::onClose(CCObject* sender) {
    if (m_currentTab == SettingsTab::LStarCalc && m_tpsInput) {
        saveCalcInputs();
    }
    Popup::onClose(sender);
}

void SettingsPopup::showInstant() {
    this->show();
    if (this->m_mainLayer) {
        this->m_mainLayer->stopAllActions();
        this->m_mainLayer->setScale(1.0f);
    }
    if (this->m_bgSprite) {
        this->m_bgSprite->stopAllActions();
        this->m_bgSprite->setOpacity(150);
    }
}

void SettingsPopup::instantClose() {
    if (m_currentTab == SettingsTab::LStarCalc && m_tpsInput) {
        saveCalcInputs();
    }
    this->removeFromParentAndCleanup(true);
}