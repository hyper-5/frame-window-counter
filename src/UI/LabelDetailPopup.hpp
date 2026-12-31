#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/Label.hpp>
#include <Geode/ui/TextInput.hpp>
#include <functional>
#include <string>

class LabelDetailPopup : public geode::Popup {
protected:
    int m_labelId = 0;
    std::function<void()> m_onModified;
    bool m_suppressCallbacks = false;

    geode::TextInput* m_minInput = nullptr;
    geode::TextInput* m_maxInput = nullptr;
    geode::TextInput* m_textInput = nullptr;
    geode::TextInput* m_audioInput = nullptr;
    geode::Label* m_minLbl = nullptr;
    geode::Label* m_maxLbl = nullptr;
    CCMenuItemToggler* m_ifToggle = nullptr;
    CCMenuItemToggler* m_hudToggle = nullptr;
    cocos2d::CCSprite* m_colorSprite = nullptr;

    cocos2d::ccColor4F m_currentColor = { 1.f, 1.f, 1.f, 1.f };
    bool m_useIF = false;
    bool m_showInHud = false;
    std::string m_minWinStr;
    std::string m_maxWinStr;
    std::string m_minIFStr;
    std::string m_maxIFStr;

    bool init(int labelId, std::function<void()> onModified);
    void savePreset();
    void onIFToggle(cocos2d::CCObject* sender);
    void onHudToggle(cocos2d::CCObject* sender);
    void onColorBtn(cocos2d::CCObject* sender);
    void onBrowseAudio(cocos2d::CCObject* sender);
    void onPreviewAudio(cocos2d::CCObject* sender);

public:
    static LabelDetailPopup* create(
        int labelId,
        std::function<void()> onModified = nullptr
    );
    void showInstant();
};