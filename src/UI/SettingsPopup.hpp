#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/ScrollLayer.hpp>

enum class SettingsTab {
    Display = 0,
    Labels,
    Precision,
    LStarCalc
};

class SettingsPopup : public geode::Popup {
protected:
    SettingsTab m_currentTab = SettingsTab::Display;
    static SettingsTab s_lastTab;

    cocos2d::CCMenu* m_tabMenu = nullptr;
    cocos2d::CCNode* m_tabContent = nullptr;
    bool m_suppressCallbacks = false;

    // --- Display Tab ---
    Slider* m_circleScaleSlider = nullptr;
    geode::TextInput* m_circleScaleInput = nullptr;

    Slider* m_markerTextSlider = nullptr;
    geode::TextInput* m_markerTextInput = nullptr;

    Slider* m_hudTextSlider = nullptr;
    geode::TextInput* m_hudTextInput = nullptr;

    Slider* m_hudSpacingSlider = nullptr;
    geode::TextInput* m_hudSpacingInput = nullptr;

    Slider* m_precTextSlider = nullptr;
    geode::TextInput* m_precTextInput = nullptr;

    Slider* m_precSpacingSlider = nullptr;
    geode::TextInput* m_precSpacingInput = nullptr;

    CCMenuItemToggler* m_timelineToggle = nullptr;

    CCMenuItemToggler* m_hudLabelsToggle = nullptr;

    CCMenuItemToggler* m_autoSaveToggle = nullptr;
    geode::TextInput* m_autoSaveIntervalInput = nullptr;

    CCMenuItemToggler* m_playAudioToggle = nullptr;

    Slider* m_timingsTextSlider = nullptr;
    geode::TextInput* m_timingsTextInput = nullptr;
    Slider* m_noteTextSlider = nullptr;
    geode::TextInput* m_noteTextInput = nullptr;
    CCMenuItemToggler* m_showTimingsToggle = nullptr;
    CCMenuItemToggler* m_showNotesToggle = nullptr;
    Slider* m_timelineSpeedSlider = nullptr;
    geode::TextInput* m_timelineSpeedInput = nullptr;

    // --- Labels Tab ---
    geode::ScrollLayer* m_labelScrollLayer = nullptr;

    // --- Precision Tab ---
    geode::Label* m_calcBtnLabel = nullptr;

    // --- L* Calc Tab ---
    geode::TextInput* m_tpsInput = nullptr;
    geode::TextInput* m_respawnInput = nullptr;
    geode::TextInput* m_targetTimeInput = nullptr;
    geode::TextInput* m_nerveInput = nullptr;
    geode::TextInput* m_fatigueInput = nullptr;
    geode::TextInput* m_cpsInput = nullptr;

    bool init(SettingsTab initialTab);
    void clearTabPointers();
    void rebuildTabBar();
    void switchTab(SettingsTab tab);
    void onTabClicked(cocos2d::CCObject* sender);

    // 各 Tab 构建函数
    void buildDisplayTab();
    void buildLabelsTab();
    void buildPrecisionTab();
    void buildCalcTab();

    // Display Tab 回调
    void onDisplaySliderChanged(cocos2d::CCObject* sender);
    void onResetVisuals(cocos2d::CCObject* sender);
    void onToggleInputTimeline(CCObject* sender);
    void onToggleHudLabels(cocos2d::CCObject* sender);
    void onToggleAutoSave(cocos2d::CCObject* sender);
    void onTogglePlayAudio(cocos2d::CCObject* sender);
    void onToggleShowTimings(cocos2d::CCObject* sender);
    void onToggleShowNotes(cocos2d::CCObject* sender);

    // Labels Tab 回调
    void rebuildLabelList(bool preserveScroll = false);
    void onLabelMoveUp(cocos2d::CCObject* sender);
    void onLabelMoveDown(cocos2d::CCObject* sender);
    void onLabelCustomize(cocos2d::CCObject* sender);
    void onLabelToggleHud(cocos2d::CCObject* sender);
    void onLabelDelete(cocos2d::CCObject* sender);
    void onLabelAdd(cocos2d::CCObject* sender);
    void onLabelResetAll(cocos2d::CCObject* sender);

    // Precision Tab 回调
    void onTBase(cocos2d::CCObject*);
    void onTN(cocos2d::CCObject*);
    void onTF(cocos2d::CCObject*);
    void onTC(cocos2d::CCObject*);
    void onTNF(cocos2d::CCObject*);
    void onTNC(cocos2d::CCObject*);
    void onTFC(cocos2d::CCObject*);
    void onTNFC(cocos2d::CCObject*);
    void onTPercent(CCObject*);
    void onToggleCalc(cocos2d::CCObject*);

    // L* Calc Tab 回调
    void syncCalcInputsFromState();
    void saveCalcInputs();
    void onResetCalcDefaults(cocos2d::CCObject*);

    void update(float dt) override;

public:
    static SettingsPopup* create();
    static SettingsPopup* create(SettingsTab initialTab);
    void onClose(cocos2d::CCObject* sender) override;
    void showInstant();
    void instantClose();
};