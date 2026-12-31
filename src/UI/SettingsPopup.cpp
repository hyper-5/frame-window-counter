#include "SettingsPopup.hpp"
#include "../Data/State.hpp"
#include "../Math/Calculator.hpp"
#include "../Common.hpp"
#include "../Audio/SoundManager.hpp"
#include "LabelDetailPopup.hpp"
#include <algorithm>
#include <cmath>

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
    constexpr float kTimelineSpeedMin = 0.2f, kTimelineSpeedMax = 5.0f;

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

    m_labelScrollLayer = nullptr;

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
	m_timelineSpeedSlider = nullptr;
	m_timelineSpeedInput = nullptr;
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
            lbl->setLimitLabelWidth(134.f, 0.30f, 0.18f);
            lbl->setPosition({ 158.f, y });
            m_tabContent->addChild(lbl);

            auto slider = Slider::create(this, menu_selector(SettingsPopup::onDisplaySliderChanged), 0.52f);
            slider->setPosition({ 248.f, y });
            slider->setValue(toNorm(targetVar, minV, maxV));
            slider->updateBar();
            m_tabContent->addChild(slider);
            outSlider = slider;

            auto input = TextInput::create(68.f, "0.0");
            input->setPosition({ 378.f, y });
            input->setScale(0.50f);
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

    addRow("Circle Size:", 217.0f, g_markerCircleScale, kCircleMin, kCircleMax, 0.05f, "{:.2f}", m_circleScaleSlider, m_circleScaleInput);
    addRow("Marker Num Size:", 200.5f, g_markerTextScale, kMarkerTextMin, kMarkerTextMax, 0.05f, "{:.2f}", m_markerTextSlider, m_markerTextInput);
    addRow("HUD Text Size:", 184.0f, g_hudTextScale, kHudTextMin, kHudTextMax, 0.05f, "{:.2f}", m_hudTextSlider, m_hudTextInput);
    addRow("HUD Line Spacing:", 167.5f, g_hudLineSpacing, kHudSpaceMin, kHudSpaceMax, 2.0f, "{:.1f}", m_hudSpacingSlider, m_hudSpacingInput);
    addRow("Precision Size:", 151.0f, g_precTextScale, kPrecTextMin, kPrecTextMax, 0.05f, "{:.2f}", m_precTextSlider, m_precTextInput);
    addRow("Prec. Spacing:", 134.5f, g_precLineSpacing, kPrecSpaceMin, kPrecSpaceMax, 2.0f, "{:.1f}", m_precSpacingSlider, m_precSpacingInput);
    addRow("Timings Size:", 118.0f, g_timingsTextScale, kTimingsTextMin, kTimingsTextMax, 0.05f, "{:.2f}", m_timingsTextSlider, m_timingsTextInput);
    addRow("Note Size:", 101.5f, g_noteTextScale, kNoteTextMin, kNoteTextMax, 0.05f, "{:.2f}", m_noteTextSlider, m_noteTextInput);
    addRow("Timeline Speed:", 85.0f, g_timelineSpeed, kTimelineSpeedMin, kTimelineSpeedMax, 0.05f, "{:.2f}", m_timelineSpeedSlider, m_timelineSpeedInput);

    // 底部第 1 排：Auto-Save | Interval (s) | Play Audio
    auto autoSaveLbl = geode::Label::create("Auto-Save:", "bigFont.fnt");
    autoSaveLbl->setAnchorPoint({ 1.f, 0.5f });
    autoSaveLbl->setLimitLabelWidth(84.f, 0.30f, 0.18f);
    autoSaveLbl->setPosition({ 102.f, 66.f });
    m_tabContent->addChild(autoSaveLbl);

    m_autoSaveToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleAutoSave), 0.50f
    );
    m_autoSaveToggle->toggle(g_autoSaveEnabled);
    m_autoSaveToggle->setPosition({ 120.f, 66.f });
    menu->addChild(m_autoSaveToggle);

    auto intervalLbl = geode::Label::create("Interval (s):", "bigFont.fnt");
    intervalLbl->setAnchorPoint({ 1.f, 0.5f });
    intervalLbl->setLimitLabelWidth(96.f, 0.30f, 0.18f);
    intervalLbl->setPosition({ 238.f, 66.f });
    m_tabContent->addChild(intervalLbl);

    m_autoSaveIntervalInput = TextInput::create(62.f, "180");
    m_autoSaveIntervalInput->setPosition({ 264.f, 66.f });
    m_autoSaveIntervalInput->setScale(0.50f);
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
    audioLbl->setLimitLabelWidth(84.f, 0.30f, 0.18f);
    audioLbl->setPosition({ 386.f, 66.f });
    m_tabContent->addChild(audioLbl);

    m_playAudioToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onTogglePlayAudio), 0.50f
    );
    m_playAudioToggle->toggle(g_playAudio);
    m_playAudioToggle->setPosition({ 404.f, 66.f });
    menu->addChild(m_playAudioToggle);

    // 底部第 2 排：Input Timeline | Count Labels | Show Timings
    auto timelineLbl = geode::Label::create("Input Timeline:", "bigFont.fnt");
    timelineLbl->setAnchorPoint({ 1.f, 0.5f });
    timelineLbl->setLimitLabelWidth(96.f, 0.30f, 0.18f);
    timelineLbl->setPosition({ 122.f, 46.5f });
    m_tabContent->addChild(timelineLbl);

    m_timelineToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleInputTimeline), 0.50f
    );
    m_timelineToggle->toggle(g_showInputTimeline);
    m_timelineToggle->setPosition({ 140.f, 46.5f });
    menu->addChild(m_timelineToggle);

    auto hudLabelsLbl = geode::Label::create("Count Labels:", "bigFont.fnt");
    hudLabelsLbl->setAnchorPoint({ 1.f, 0.5f });
    hudLabelsLbl->setLimitLabelWidth(96.f, 0.30f, 0.18f);
    hudLabelsLbl->setPosition({ 262.f, 46.5f });
    m_tabContent->addChild(hudLabelsLbl);

    m_hudLabelsToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleHudLabels), 0.50f
    );
    m_hudLabelsToggle->toggle(g_showHudLabels);
    m_hudLabelsToggle->setPosition({ 280.f, 46.5f });
    menu->addChild(m_hudLabelsToggle);

    auto timingsLbl = geode::Label::create("Show Timings:", "bigFont.fnt");
    timingsLbl->setAnchorPoint({ 1.f, 0.5f });
    timingsLbl->setLimitLabelWidth(92.f, 0.30f, 0.18f);
    timingsLbl->setPosition({ 386.f, 46.5f });
    m_tabContent->addChild(timingsLbl);

    m_showTimingsToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleShowTimings), 0.50f
    );
    m_showTimingsToggle->toggle(g_showTimings);
    m_showTimingsToggle->setPosition({ 404.f, 46.5f });
    menu->addChild(m_showTimingsToggle);

    // 底部第 3 排：Show Notes | Reset Visuals
    auto notesLbl = geode::Label::create("Show Notes:", "bigFont.fnt");
    notesLbl->setAnchorPoint({ 1.f, 0.5f });
    notesLbl->setLimitLabelWidth(96.f, 0.30f, 0.18f);
    notesLbl->setPosition({ 122.f, 26.5f });
    m_tabContent->addChild(notesLbl);

    m_showNotesToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(SettingsPopup::onToggleShowNotes), 0.50f
    );
    m_showNotesToggle->toggle(g_showNotes);
    m_showNotesToggle->setPosition({ 140.f, 26.5f });
    menu->addChild(m_showNotesToggle);

    auto resetSpr = ButtonSprite::create("Reset Visuals", "goldFont.fnt", "GJ_button_05.png", 0.8f);
    resetSpr->setScale(0.52f);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(SettingsPopup::onResetVisuals));
    resetBtn->setPosition({ 312.f, 26.5f });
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
    syncOne(m_timelineSpeedSlider, m_timelineSpeedInput, g_timelineSpeed, kTimelineSpeedMin, kTimelineSpeedMax, "{:.2f}");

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
        if (m_timelineSpeedSlider) { m_timelineSpeedSlider->setValue(toNorm(g_timelineSpeed, kTimelineSpeedMin, kTimelineSpeedMax)); m_timelineSpeedSlider->updateBar(); }
        if (m_timelineSpeedInput)  m_timelineSpeedInput->setString(fmt::format("{:.2f}", g_timelineSpeed));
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

namespace {
    // 限制仅在 ScrollLayer 视口内响应点击，防止滚出视口的行误触
    class LabelClippedMenu : public CCMenu {
    public:
        CCNode* m_clipTarget = nullptr;

        static LabelClippedMenu* create(CCNode* clipTarget) {
            auto ret = new LabelClippedMenu();
            if (ret && ret->init()) {
                ret->m_clipTarget = clipTarget;
                ret->autorelease();
                return ret;
            }
            CC_SAFE_DELETE(ret);
            return nullptr;
        }

        bool ccTouchBegan(CCTouch* touch, CCEvent* event) override {
            if (m_clipTarget) {
                CCPoint localPt = m_clipTarget->convertTouchToNodeSpace(touch);
                CCRect bounds = { 0, 0, m_clipTarget->getContentSize().width, m_clipTarget->getContentSize().height };
                if (!bounds.containsPoint(localPt)) return false;
            }
            return CCMenu::ccTouchBegan(touch, event);
        }
    };

    CCNode* createArrowIcon(bool up, bool enabled) {
        auto container = CCNode::create();
        container->ignoreAnchorPointForPosition(false);
        container->setAnchorPoint({ 0.5f, 0.5f });
        container->setContentSize({ 16.f, 16.f });

        auto draw = CCDrawNode::create();
        draw->setPosition({ 8.f, 8.f });
        ccColor4F fill = enabled
            ? ccColor4F{ 1.f, 1.f, 1.f, 0.95f }
        : ccColor4F{ 0.55f, 0.55f, 0.55f, 0.4f };

        CCPoint verts[3];
        if (up) {
            verts[0] = CCPoint{ 0.f, 4.2f };
            verts[1] = CCPoint{ -4.6f, -3.2f };
            verts[2] = CCPoint{ 4.6f, -3.2f };
        }
        else {
            verts[0] = CCPoint{ 0.f, -4.2f };
            verts[1] = CCPoint{ -4.6f, 3.2f };
            verts[2] = CCPoint{ 4.6f, 3.2f };
        }
        draw->drawPolygon(verts, 3, fill, 0.f, { 0.f, 0.f, 0.f, 0.f });
        container->addChild(draw);
        return container;
    }

    std::vector<int> getSortedLabelIds() {
        std::vector<int> ids;
        ids.reserve(g_labelPresets.size());
        for (const auto& [k, p] : g_labelPresets) {
            ids.push_back(p.id);
        }
        std::sort(ids.begin(), ids.end());
        return ids;
    }

    bool reindexLabelPresets() {
        std::vector<LabelPreset> list;
        list.reserve(g_labelPresets.size());
        for (const auto& [k, p] : g_labelPresets) {
            list.push_back(p);
        }
        std::sort(list.begin(), list.end(), [](const LabelPreset& a, const LabelPreset& b) {
            return a.id < b.id;
            });

        bool changed = false;
        std::map<std::string, LabelPreset> rebuilt;
        for (size_t i = 0; i < list.size(); ++i) {
            int newId = static_cast<int>(i);
            std::string newKey = std::to_string(newId);
            auto it = g_labelPresets.find(newKey);
            if (list[i].id != newId || it == g_labelPresets.end() || it->second.id != newId) {
                changed = true;
            }
            list[i].id = newId;
            rebuilt[newKey] = list[i];
        }

        if (changed || rebuilt.size() != g_labelPresets.size()) {
            g_labelPresets = std::move(rebuilt);
            return true;
        }
        return false;
    }
}

// Tab 2: Labels
void SettingsPopup::buildLabelsTab() {
    float centerX = m_mainLayer->getContentSize().width / 2.f;

    m_labelScrollLayer = ScrollLayer::create({ 404.f, 164.f });
    m_labelScrollLayer->ignoreAnchorPointForPosition(false);
    m_labelScrollLayer->setAnchorPoint({ 0.f, 0.f });
    m_labelScrollLayer->setPosition({ centerX - 202.f, 54.f });
    m_tabContent->addChild(m_labelScrollLayer, 1);

    auto bottomMenu = CCMenu::create();
    bottomMenu->setPosition({ 0.f, 0.f });
    m_tabContent->addChild(bottomMenu, 2);

    auto addSpr = ButtonSprite::create("+ Add Label", "goldFont.fnt", "GJ_button_01.png", 0.8f);
    addSpr->setScale(0.56f);
    auto addBtn = CCMenuItemSpriteExtra::create(addSpr, this, menu_selector(SettingsPopup::onLabelAdd));
    addBtn->setPosition({ centerX - 92.f, 32.f });
    bottomMenu->addChild(addBtn);

    auto resetSpr = ButtonSprite::create("Reset All Labels", "goldFont.fnt", "GJ_button_05.png", 0.8f);
    resetSpr->setScale(0.56f);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(SettingsPopup::onLabelResetAll));
    resetBtn->setPosition({ centerX + 92.f, 32.f });
    bottomMenu->addChild(resetBtn);

    if (reindexLabelPresets()) {
        saveSettings();
        triggerHUDRefresh();
    }
    rebuildLabelList(false);
}

void SettingsPopup::rebuildLabelList(bool preserveScroll) {
    if (!m_labelScrollLayer || !m_labelScrollLayer->m_contentLayer) return;

    auto* content = m_labelScrollLayer->m_contentLayer;
    float savedY = content->getPositionY();
    content->removeAllChildrenWithCleanup(true);

    auto ids = getSortedLabelIds();
    float viewH = m_labelScrollLayer->getContentHeight();
    constexpr float rowH = 34.f;
    float contentH = std::max(viewH, static_cast<float>(ids.size()) * rowH);
    content->setContentSize({ 404.f, contentH });

    if (ids.empty()) {
        auto emptyLbl = geode::Label::create("No labels yet. Click '+ Add Label' to create one.", "bigFont.fnt");
        emptyLbl->setScale(0.32f);
        emptyLbl->setColor({ 180, 180, 180 });
        emptyLbl->setPosition({ 202.f, viewH / 2.f });
        content->addChild(emptyLbl);
        m_labelScrollLayer->moveToTop();
        return;
    }

    float curY = contentH - rowH / 2.f;

    for (size_t i = 0; i < ids.size(); ++i) {
        int id = ids[i];
        std::string idStr = std::to_string(id);
        auto it = g_labelPresets.find(idStr);
        if (it == g_labelPresets.end()) continue;
        const auto& preset = it->second;

        auto cell = CCNode::create();
        cell->ignoreAnchorPointForPosition(false);
        cell->setAnchorPoint({ 0.5f, 0.5f });
        cell->setContentSize({ 396.f, 32.f });
        cell->setPosition({ 202.f, curY });
        curY -= rowH;

        auto bg = CCScale9Sprite::create("square02_small.png");
        bg->setContentSize({ 396.f, 30.f });
        bg->setOpacity(105);
        bg->setPosition({ 198.f, 16.f });
        cell->addChild(bg, 0);

        ccColor3B labelCol = {
            static_cast<GLubyte>(std::clamp(preset.color.r, 0.f, 1.f) * 255.f),
            static_cast<GLubyte>(std::clamp(preset.color.g, 0.f, 1.f) * 255.f),
            static_cast<GLubyte>(std::clamp(preset.color.b, 0.f, 1.f) * 255.f)
        };

        // 1. ID
        auto idLbl = geode::Label::create(std::to_string(id), "bigFont.fnt");
        idLbl->setLimitLabelWidth(24.f, 0.36f, 0.2f);
        idLbl->setPosition({ 18.f, 16.f });
        idLbl->setColor(labelCol);
        cell->addChild(idLbl, 1);

        // 2. Frame Window: min-max（或 I/F: min-max），颜色与标签一致
        std::string rangeText;
        if (preset.useIF) {
            std::string minS = preset.minIFStr.empty() ? "1" : preset.minIFStr;
            std::string maxS = preset.maxIFStr.empty() ? "999999" : preset.maxIFStr;
            rangeText = fmt::format("I/F: {}-{}", minS, maxS);
        }
        else {
            std::string minS = preset.minWindowStr.empty() ? "0" : preset.minWindowStr;
            std::string maxS = preset.maxWindowStr.empty() ? "999999" : preset.maxWindowStr;
            rangeText = fmt::format("Frame Window: {}-{}", minS, maxS);
        }

        auto rangeLbl = geode::Label::create(rangeText, "bigFont.fnt");
        rangeLbl->setAnchorPoint({ 0.f, 0.5f });
        rangeLbl->setLimitLabelWidth(188.f, 0.33f, 0.16f);
        rangeLbl->setPosition({ 36.f, 16.f });
        rangeLbl->setColor(labelCol);
        cell->addChild(rangeLbl, 1);

        auto menu = LabelClippedMenu::create(m_labelScrollLayer);
        menu->setPosition({ 0.f, 0.f });
        cell->addChild(menu, 2);

        // 3. 上移 / 下移按钮
        bool canUp = (i > 0);
        auto upBtn = CCMenuItemSpriteExtra::create(
            createArrowIcon(true, canUp),
            this,
            menu_selector(SettingsPopup::onLabelMoveUp)
        );
        upBtn->setTag(id);
        upBtn->setEnabled(canUp);
        upBtn->setPosition({ 242.f, 16.f });
        menu->addChild(upBtn);

        bool canDown = (i + 1 < ids.size());
        auto downBtn = CCMenuItemSpriteExtra::create(
            createArrowIcon(false, canDown),
            this,
            menu_selector(SettingsPopup::onLabelMoveDown)
        );
        downBtn->setTag(id);
        downBtn->setEnabled(canDown);
        downBtn->setPosition({ 266.f, 16.f });
        menu->addChild(downBtn);

        // 4. 铅笔自定义按钮（进入详细设置）
        auto customBtn = CCMenuItemSpriteExtra::create(
            createPencilIconNode(),
            this,
            menu_selector(SettingsPopup::onLabelCustomize)
        );
        customBtn->setTag(id);
        customBtn->setPosition({ 298.f, 16.f });
        menu->addChild(customBtn);

        // 5. Show in HUD 开关
        auto hudToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(SettingsPopup::onLabelToggleHud),
            0.56f
        );
        hudToggle->setTag(id);
        hudToggle->toggle(preset.showInHud);
        hudToggle->setPosition({ 334.f, 16.f });
        menu->addChild(hudToggle);

        // 6. 删除按钮
        auto delSpr = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
        delSpr->setScale(0.5f);
        auto delBtn = CCMenuItemSpriteExtra::create(
            delSpr,
            this,
            menu_selector(SettingsPopup::onLabelDelete)
        );
        delBtn->setTag(id);
        delBtn->setPosition({ 370.f, 16.f });
        menu->addChild(delBtn);

        content->addChild(cell);
    }

    if (preserveScroll) {
        float minY = std::min(0.f, viewH - contentH);
        content->setPositionY(std::clamp(savedY, minY, 0.f));
    }
    else {
        m_labelScrollLayer->moveToTop();
    }
}

void SettingsPopup::onLabelMoveUp(CCObject* sender) {
    auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
    if (!btn) return;
    int id = btn->getTag();

    auto ids = getSortedLabelIds();
    auto it = std::find(ids.begin(), ids.end(), id);
    if (it == ids.end() || it == ids.begin()) return;

    int prevId = *(it - 1);
    std::string curKey = std::to_string(id);
    std::string prevKey = std::to_string(prevId);
    if (!g_labelPresets.contains(curKey) || !g_labelPresets.contains(prevKey)) return;

    LabelPreset curPreset = g_labelPresets[curKey];
    LabelPreset prevPreset = g_labelPresets[prevKey];
    curPreset.id = prevId;
    prevPreset.id = id;
    g_labelPresets[prevKey] = curPreset;
    g_labelPresets[curKey] = prevPreset;

    saveSettings();
    triggerHUDRefresh();
    rebuildLabelList(true);
}

void SettingsPopup::onLabelMoveDown(CCObject* sender) {
    auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
    if (!btn) return;
    int id = btn->getTag();

    auto ids = getSortedLabelIds();
    auto it = std::find(ids.begin(), ids.end(), id);
    if (it == ids.end() || (it + 1) == ids.end()) return;

    int nextId = *(it + 1);
    std::string curKey = std::to_string(id);
    std::string nextKey = std::to_string(nextId);
    if (!g_labelPresets.contains(curKey) || !g_labelPresets.contains(nextKey)) return;

    LabelPreset curPreset = g_labelPresets[curKey];
    LabelPreset nextPreset = g_labelPresets[nextKey];
    curPreset.id = nextId;
    nextPreset.id = id;
    g_labelPresets[nextKey] = curPreset;
    g_labelPresets[curKey] = nextPreset;

    saveSettings();
    triggerHUDRefresh();
    rebuildLabelList(true);
}

void SettingsPopup::onLabelCustomize(CCObject* sender) {
    auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
    if (!btn) return;
    int id = btn->getTag();

    Ref<SettingsPopup> safeThis = this;
    if (auto popup = LabelDetailPopup::create(id, [safeThis]() {
        if (safeThis && safeThis->getParent() && safeThis->m_currentTab == SettingsTab::Labels) {
            safeThis->rebuildLabelList(true);
        }
        })) {
        popup->showInstant();
    }
}

void SettingsPopup::onLabelToggleHud(CCObject* sender) {
    auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender);
    if (!toggle) return;
    std::string idStr = std::to_string(toggle->getTag());
    if (!g_labelPresets.contains(idStr)) return;

    g_labelPresets[idStr].showInHud = !toggle->isToggled();
    saveSettings();
    triggerHUDRefresh();
}

void SettingsPopup::onLabelDelete(CCObject* sender) {
    auto btn = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
    if (!btn) return;
    std::string idStr = std::to_string(btn->getTag());
    if (!g_labelPresets.contains(idStr)) return;

    g_labelPresets.erase(idStr);
    reindexLabelPresets();
    saveSettings();
    triggerHUDRefresh();
    rebuildLabelList(true);
}

void SettingsPopup::onLabelAdd(CCObject*) {
    int newId = -1;
    for (int i = 0; i <= 99; ++i) {
        if (!g_labelPresets.contains(std::to_string(i))) {
            newId = i;
            break;
        }
    }
    if (newId < 0) {
        auto alert = FLAlertLayer::create("Limit Reached", "Maximum of 100 labels reached.", "OK");
        alert->show(); stopAlertAnimation(alert);
        return;
    }

    LabelPreset p;
    p.id = newId;
    p.useIF = false;
    p.minWindowStr = std::to_string(newId);
    p.maxWindowStr = std::to_string(newId);
    p.minIFStr = "";
    p.maxIFStr = "";
    p.text = std::to_string(newId);
    p.audioPath = "";
    p.color = { 1.f, 1.f, 1.f, 1.f };
    p.showInHud = true;
    p.updateBounds();

    g_labelPresets[std::to_string(newId)] = p;
    saveSettings();
    triggerHUDRefresh();
    rebuildLabelList(true);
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
                safeThis->rebuildLabelList(false);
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