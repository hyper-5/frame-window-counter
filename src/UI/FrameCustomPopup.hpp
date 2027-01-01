#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/Label.hpp>
#include <functional>
#include <string>
#include <vector>

class FrameCustomPopup : public geode::Popup {
protected:
    struct StyledChar {
        char ch;
        cocos2d::ccColor3B color;
    };

    std::string m_actionKey;
    std::function<void()> m_onModified;

    geode::TextInput* m_nameInput = nullptr;
    geode::TextInput* m_noteInput = nullptr;
    cocos2d::CCLabelBMFont* m_noteOverlay = nullptr;
    bool m_noteOverlayDirty = true;
    cocos2d::CCSprite* m_colorSprite = nullptr;
    cocos2d::ccColor3B m_currentColor = { 255, 255, 255 };
    std::vector<StyledChar> m_styledNote;
    bool m_suppressCallbacks = false;
    geode::Ref<geode::Label> m_textLabel = nullptr;
    float m_lastOverlayMaxWidth = -1.f;
    cocos2d::CCTextAlignment m_lastOverlayAlign = cocos2d::kCCTextAlignmentLeft;

    bool init(std::string const& actionKey, std::function<void()> onModified);
    std::string serializeStyledNote() const;
    void applyStyledNoteEdit(std::string const& newText);
    void syncNoteInputColors();
    void visit() override;
    void syncColorSprite();
    void onPickColor(cocos2d::CCObject* sender);
    void onResetColor(cocos2d::CCObject* sender);

public:
    static FrameCustomPopup* create(
        std::string const& actionKey,
        std::function<void()> onModified = nullptr
    );
    void showInstant();
};