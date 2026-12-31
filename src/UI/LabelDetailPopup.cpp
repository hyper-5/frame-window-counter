#include "LabelDetailPopup.hpp"
#include "../Data/State.hpp"
#include "../Common.hpp"
#include "../Audio/SoundManager.hpp"
#if defined(GEODE_IS_MOBILE)
#include "Mobile/MobileAudioPickerPopup.hpp"
#endif
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>
#include <optional>

using namespace geode::prelude;

namespace {
    constexpr const char* kLabelAsciiFilter =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
}

LabelDetailPopup* LabelDetailPopup::create(int labelId, std::function<void()> onModified) {
    auto ret = new LabelDetailPopup();
    if (ret && ret->init(labelId, std::move(onModified))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool LabelDetailPopup::init(int labelId, std::function<void()> onModified) {
    std::string idStr = std::to_string(labelId);
    if (!g_labelPresets.contains(idStr)) return false;
    if (!Popup::init(410.f, 225.f)) return false;

    m_labelId = labelId;
    m_onModified = std::move(onModified);

    const auto& p = g_labelPresets[idStr];
    m_useIF = p.useIF;
    m_showInHud = p.showInHud;
    m_currentColor = p.color;
    m_minWinStr = p.minWindowStr;
    m_maxWinStr = p.maxWindowStr;
    m_minIFStr = p.minIFStr;
    m_maxIFStr = p.maxIFStr;

    this->setTitle(fmt::format("Label {} Settings", m_labelId));
    this->setID("LabelDetailPopup"_spr);

    auto size = m_mainLayer->getContentSize();
    float centerX = size.width / 2.f;

    auto panelBg = CCScale9Sprite::create("square02b_001.png");
    panelBg->setColor({ 0, 0, 0 });
    panelBg->setOpacity(75);
    panelBg->setContentSize({ 382.f, 158.f });
    panelBg->setPosition({ centerX, 98.f });
    m_mainLayer->addChild(panelBg, 0);

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(menu, 2);

    // 第一行：I/F 开关 | Show HUD 开关 | Color 取色器
    auto ifLbl = geode::Label::create("I/F:", "bigFont.fnt");
    ifLbl->setScale(0.36f);
    ifLbl->setPosition({ 58.f, 156.f });
    m_mainLayer->addChild(ifLbl, 1);

    m_ifToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(LabelDetailPopup::onIFToggle), 0.6f
    );
    m_ifToggle->toggle(m_useIF);
    m_ifToggle->setPosition({ 92.f, 156.f });
    menu->addChild(m_ifToggle);

    auto hudLbl = geode::Label::create("Show HUD:", "bigFont.fnt");
    hudLbl->setScale(0.36f);
    hudLbl->setPosition({ 184.f, 156.f });
    m_mainLayer->addChild(hudLbl, 1);

    m_hudToggle = CCMenuItemToggler::createWithStandardSprites(
        this, menu_selector(LabelDetailPopup::onHudToggle), 0.6f
    );
    m_hudToggle->toggle(m_showInHud);
    m_hudToggle->setPosition({ 246.f, 156.f });
    menu->addChild(m_hudToggle);

    auto colorLbl = geode::Label::create("Color:", "bigFont.fnt");
    colorLbl->setScale(0.36f);
    colorLbl->setPosition({ 318.f, 156.f });
    m_mainLayer->addChild(colorLbl, 1);

    m_colorSprite = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
    m_colorSprite->setColor({
        static_cast<GLubyte>(m_currentColor.r * 255),
        static_cast<GLubyte>(m_currentColor.g * 255),
        static_cast<GLubyte>(m_currentColor.b * 255)
        });
    m_colorSprite->setOpacity(static_cast<GLubyte>(m_currentColor.a * 255));

    auto colorWrapper = CCNode::create();
    colorWrapper->setContentSize(m_colorSprite->getContentSize());
    m_colorSprite->setPosition(colorWrapper->getContentSize() / 2.f);
    colorWrapper->addChild(m_colorSprite);
    colorWrapper->setScale(0.6f);

    auto colorBtn = CCMenuItemSpriteExtra::create(colorWrapper, this, menu_selector(LabelDetailPopup::onColorBtn));
    colorBtn->setPosition({ 362.f, 156.f });
    menu->addChild(colorBtn);

    // 第二行：Min / Max
    m_minLbl = geode::Label::create(m_useIF ? "Min I/F:" : "Min Win:", "bigFont.fnt");
    m_minLbl->setAnchorPoint({ 1.f, 0.5f });
    m_minLbl->setScale(0.35f);
    m_minLbl->setPosition({ 100.f, 118.f });
    m_mainLayer->addChild(m_minLbl, 1);

    m_minInput = TextInput::create(86.f, "0");
    m_minInput->setPosition({ 150.f, 118.f });
    m_minInput->setScale(0.8f);
    m_minInput->setFilter("0123456789./");
    m_minInput->setNumericMode(true);
    m_minInput->setString(m_useIF ? m_minIFStr : m_minWinStr);
    m_minInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks) return;
        if (m_useIF) m_minIFStr = text;
        else m_minWinStr = text;
        this->savePreset();
        });
    m_mainLayer->addChild(m_minInput, 1);

    m_maxLbl = geode::Label::create(m_useIF ? "Max I/F:" : "Max Win:", "bigFont.fnt");
    m_maxLbl->setAnchorPoint({ 1.f, 0.5f });
    m_maxLbl->setScale(0.35f);
    m_maxLbl->setPosition({ 278.f, 118.f });
    m_mainLayer->addChild(m_maxLbl, 1);

    m_maxInput = TextInput::create(86.f, "999999");
    m_maxInput->setPosition({ 328.f, 118.f });
    m_maxInput->setScale(0.8f);
    m_maxInput->setFilter("0123456789./");
    m_maxInput->setNumericMode(true);
    m_maxInput->setString(m_useIF ? m_maxIFStr : m_maxWinStr);
    m_maxInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks) return;
        if (m_useIF) m_maxIFStr = text;
        else m_maxWinStr = text;
        this->savePreset();
        });
    m_mainLayer->addChild(m_maxInput, 1);

    // 第三行：HUD Text
    auto txtLbl = geode::Label::create("HUD Text:", "bigFont.fnt");
    txtLbl->setAnchorPoint({ 1.f, 0.5f });
    txtLbl->setScale(0.35f);
    txtLbl->setPosition({ 100.f, 80.f });
    m_mainLayer->addChild(txtLbl, 1);

    m_textInput = TextInput::create(280.f, "HUD Display Text");
    m_textInput->setPosition({ 246.f, 80.f });
    m_textInput->setScale(0.85f);
    m_textInput->setFilter(kLabelAsciiFilter);
    m_textInput->setString(p.text);
    m_textInput->setCallback([this](std::string const&) {
        if (!m_suppressCallbacks) this->savePreset();
        });
    m_mainLayer->addChild(m_textInput, 1);

    // 第四行：Audio Path + 试听按钮 + Browse
    auto audioLbl = geode::Label::create("Audio:", "bigFont.fnt");
    audioLbl->setAnchorPoint({ 1.f, 0.5f });
    audioLbl->setScale(0.35f);
    audioLbl->setPosition({ 100.f, 42.f });
    m_mainLayer->addChild(audioLbl, 1);

    m_audioInput = TextInput::create(175.f, "Audio Path");
    m_audioInput->setPosition({ 183.f, 42.f });
    m_audioInput->setScale(0.85f);
    m_audioInput->setFilter(kLabelAsciiFilter);
    m_audioInput->setString(p.audioPath);
    m_audioInput->setCallback([this](std::string const&) {
        if (!m_suppressCallbacks) this->savePreset();
        });
    m_mainLayer->addChild(m_audioInput, 1);

    auto previewSpr = CCSprite::createWithSpriteFrameName("GJ_playMusicBtn_001.png");
    previewSpr->setScale(0.58f);
    auto previewBtn = CCMenuItemSpriteExtra::create(
        previewSpr,
        this,
        menu_selector(LabelDetailPopup::onPreviewAudio)
    );
    previewBtn->setPosition({ 276.f, 42.f });
    menu->addChild(previewBtn);

    auto browseSpr = ButtonSprite::create("Browse");
    browseSpr->setScale(0.56f);
    auto browseBtn = CCMenuItemSpriteExtra::create(
        browseSpr,
        this,
        menu_selector(LabelDetailPopup::onBrowseAudio)
    );
    browseBtn->setPosition({ 342.f, 42.f });
    menu->addChild(browseBtn);

    return true;
}

void LabelDetailPopup::savePreset() {
    std::string idStr = std::to_string(m_labelId);
    LabelPreset p;
    p.id = m_labelId;
    p.useIF = m_useIF;
    p.minWindowStr = m_minWinStr;
    p.maxWindowStr = m_maxWinStr;
    p.minIFStr = m_minIFStr;
    p.maxIFStr = m_maxIFStr;
    p.text = m_textInput ? m_textInput->getString() : "";
    p.audioPath = m_audioInput ? m_audioInput->getString() : "";
    p.color = m_currentColor;
    p.showInHud = m_showInHud;
    p.updateBounds();

    g_labelPresets[idStr] = p;
    saveSettings();
    triggerHUDRefresh();
    if (m_onModified) m_onModified();
}

void LabelDetailPopup::onIFToggle(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        if (m_useIF) {
            if (m_minInput) m_minIFStr = m_minInput->getString();
            if (m_maxInput) m_maxIFStr = m_maxInput->getString();
        }
        else {
            if (m_minInput) m_minWinStr = m_minInput->getString();
            if (m_maxInput) m_maxWinStr = m_maxInput->getString();
        }

        m_useIF = !toggle->isToggled();

        m_suppressCallbacks = true;
        if (m_useIF) {
            if (m_minLbl) m_minLbl->setString("Min I/F:");
            if (m_maxLbl) m_maxLbl->setString("Max I/F:");
            if (m_minInput) m_minInput->setString(m_minIFStr.empty() ? "1" : m_minIFStr);
            if (m_maxInput) m_maxInput->setString(m_maxIFStr.empty() ? "999999" : m_maxIFStr);
        }
        else {
            if (m_minLbl) m_minLbl->setString("Min Win:");
            if (m_maxLbl) m_maxLbl->setString("Max Win:");
            if (m_minInput) m_minInput->setString(m_minWinStr.empty() ? "0" : m_minWinStr);
            if (m_maxInput) m_maxInput->setString(m_maxWinStr.empty() ? "999999" : m_maxWinStr);
        }
        m_suppressCallbacks = false;

        savePreset();
    }
}

void LabelDetailPopup::onHudToggle(CCObject* sender) {
    if (auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender)) {
        m_showInHud = !toggle->isToggled();
        savePreset();
    }
}

void LabelDetailPopup::onColorBtn(CCObject*) {
    Ref<LabelDetailPopup> safeThis = this;
    auto popup = geode::ColorPickPopup::create({
        static_cast<GLubyte>(m_currentColor.r * 255),
        static_cast<GLubyte>(m_currentColor.g * 255),
        static_cast<GLubyte>(m_currentColor.b * 255),
        static_cast<GLubyte>(m_currentColor.a * 255)
        });
    popup->setCallback([safeThis](ccColor4B color) {
        if (!safeThis || !safeThis->getParent()) return;
        safeThis->m_currentColor = {
            color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f
        };
        if (safeThis->m_colorSprite) {
            safeThis->m_colorSprite->setColor({ color.r, color.g, color.b });
            safeThis->m_colorSprite->setOpacity(color.a);
        }
        safeThis->savePreset();
        });
    popup->show();
}

void LabelDetailPopup::onBrowseAudio(CCObject*) {
#if defined(GEODE_IS_ANDROID) || defined(GEODE_IS_IOS)
    Ref<LabelDetailPopup> safeThis = this;
    auto popup = MobileAudioPickerPopup::create([safeThis](std::string const& selectedPath) {
        if (safeThis && safeThis->getParent() && safeThis->m_audioInput) {
            safeThis->m_audioInput->setString(selectedPath);
            safeThis->savePreset();
        }
        });
    if (popup) popup->showInstant();
#else
    file::FilePickOptions options;
    options.filters.push_back({ "Audio Files", { "*.ogg", "*.mp3", "*.wav" } });

    Ref<LabelDetailPopup> safeThis = this;
    async::spawn(
        file::pick(file::PickMode::OpenFile, options),
        [safeThis](Result<std::optional<asp::fs::Path>> result) {
            if (!result.isOk()) return;
            auto opt = result.unwrap();
            if (!opt.has_value()) return;
            if (safeThis && safeThis->getParent() && safeThis->m_audioInput) {
                safeThis->m_audioInput->setString(opt.value().string());
                safeThis->savePreset();
            }
        }
    );
#endif
}

void LabelDetailPopup::onPreviewAudio(CCObject*) {
    if (!m_audioInput) return;
    std::string path = m_audioInput->getString();
    if (path.empty()) return;

    SoundManager::stopAll();
    SoundManager::playSound(path, true);
}

void LabelDetailPopup::showInstant() {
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