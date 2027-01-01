#include "FrameCustomPopup.hpp"
#include "../Data/State.hpp"
#include "../Common.hpp"
#include <Geode/ui/Label.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace {
    constexpr const char* kAsciiFilter =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~\n";

    std::string makeDefaultFrameName(const FrameAction& act) {
        std::string name = formatWindowVal(act.frameWindow);
        if (act.ifCount > 1) {
            name.append(static_cast<size_t>(act.ifCount - 1), '!');
        }
        return name;
    }
}

FrameCustomPopup* FrameCustomPopup::create(
    std::string const& actionKey,
    std::function<void()> onModified
) {
    auto ret = new FrameCustomPopup();
    if (ret && ret->init(actionKey, std::move(onModified))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool FrameCustomPopup::init(std::string const& actionKey, std::function<void()> onModified) {
    if (!g_frameActions.contains(actionKey)) return false;
    if (!Popup::init(370.f, 235.f)) return false;

    m_actionKey = actionKey;
    m_onModified = std::move(onModified);

    const auto& act = g_frameActions[m_actionKey];

    auto parsed = parseRichText(act.note);
    m_styledNote.clear();
    m_styledNote.reserve(parsed.plainText.size());
    for (size_t i = 0; i < parsed.plainText.size(); ++i) {
        m_styledNote.push_back({ parsed.plainText[i], parsed.colors[i] });
    }
    m_currentColor = m_styledNote.empty() ? ccColor3B{ 255, 255, 255 } : m_styledNote.back().color;

    this->setTitle(fmt::format("Customize Frame {}", act.frame));
    this->setID("FrameCustomPopup"_spr);

    auto size = m_mainLayer->getContentSize();
    float centerX = size.width / 2.f;

    auto panelBg = CCScale9Sprite::create("square02b_001.png");
    panelBg->setColor({ 0, 0, 0 });
    panelBg->setOpacity(75);
    panelBg->setContentSize({ 342.f, 166.f });
    panelBg->setPosition({ centerX, 102.f });
    m_mainLayer->addChild(panelBg, 0);

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(menu, 2);

    // 1. Custom Name
    auto nameLbl = geode::Label::create("Custom Name:", "bigFont.fnt");
    nameLbl->setAnchorPoint({ 0.f, 0.5f });
    nameLbl->setScale(0.35f);
    nameLbl->setPosition({ 30.f, 172.f });
    m_mainLayer->addChild(nameLbl, 1);

    std::string defaultName = makeDefaultFrameName(act);
    std::string defaultPlaceholder = fmt::format("Default: {}", defaultName);
    m_nameInput = TextInput::create(308.f, defaultPlaceholder);
    m_nameInput->setPosition({ centerX, 152.f });
    m_nameInput->setScale(0.9f);
    m_nameInput->setFilter(kAsciiFilter);
    m_nameInput->setString(act.customName.empty() ? defaultName : act.customName);
    m_nameInput->setCallback([this, defaultName](std::string const& text) {
        if (m_suppressCallbacks) return;
        if (auto it = g_frameActions.find(m_actionKey); it != g_frameActions.end()) {
            it->second.customName = (text.empty() || text == defaultName) ? "" : text;
            updateTickCache();
            if (m_onModified) m_onModified();
        }
        });
    m_mainLayer->addChild(m_nameInput, 1);

    // 2. Note 多行输入框（直接框内着色）
    auto noteLbl = geode::Label::create("Note:", "bigFont.fnt");
    noteLbl->setAnchorPoint({ 0.f, 0.5f });
    noteLbl->setScale(0.35f);
    noteLbl->setPosition({ 30.f, 128.f });
    m_mainLayer->addChild(noteLbl, 1);

    m_noteInput = TextInput::create(308.f, "Note displayed at top-right");
    m_noteInput->setMultiline(true);
    m_noteInput->setWrap(false);
    m_noteInput->setContentSize({ 308.f, 52.f });
    m_noteInput->setPosition({ centerX, 95.f });
    m_noteInput->setScale(0.9f);
    m_noteInput->setFilter(kAsciiFilter);
    m_noteInput->setString(parsed.plainText);
    m_noteInput->setCallback([this](std::string const& text) {
        if (m_suppressCallbacks) return;
        this->applyStyledNoteEdit(text);
        });
    m_mainLayer->addChild(m_noteInput, 1);

    // 3. Text Color 画笔取色器
    auto colorLbl = geode::Label::create("Text Color:", "bigFont.fnt");
    colorLbl->setAnchorPoint({ 1.f, 0.5f });
    colorLbl->setScale(0.38f);
    colorLbl->setPosition({ centerX - 10.f, 40.f });
    m_mainLayer->addChild(colorLbl, 1);

    m_colorSprite = CCSprite::createWithSpriteFrameName("GJ_colorBtn_001.png");
    auto colorWrapper = CCNode::create();
    colorWrapper->setContentSize(m_colorSprite->getContentSize());
    m_colorSprite->setPosition(colorWrapper->getContentSize() / 2.f);
    colorWrapper->addChild(m_colorSprite);
    colorWrapper->setScale(0.62f);

    auto colorBtn = CCMenuItemSpriteExtra::create(colorWrapper, this, menu_selector(FrameCustomPopup::onPickColor));
    colorBtn->setPosition({ centerX + 20.f, 40.f });
    menu->addChild(colorBtn);

    auto resetSpr = ButtonSprite::create("Reset", "goldFont.fnt", "GJ_button_05.png", 0.8f);
    resetSpr->setScale(0.52f);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(FrameCustomPopup::onResetColor));
    resetBtn->setPosition({ centerX + 86.f, 40.f });
    menu->addChild(resetBtn);

    syncColorSprite();
    m_noteOverlayDirty = true;
    syncNoteInputColors();
    return true;
}

std::string FrameCustomPopup::serializeStyledNote() const {
    std::string out;
    ccColor3B lastColor = { 255, 255, 255 };
    for (const auto& sc : m_styledNote) {
        if (sc.ch == '\n') {
            out.push_back('\n');
            continue;
        }
        auto c = sc.color;
        if (c.r != lastColor.r || c.g != lastColor.g || c.b != lastColor.b) {
            out += fmt::format("<#{:02X}{:02X}{:02X}>", c.r, c.g, c.b);
            lastColor = c;
        }
        out.push_back(sc.ch);
    }
    return out;
}

void FrameCustomPopup::applyStyledNoteEdit(std::string const& newText) {
    size_t oldLen = m_styledNote.size();
    size_t newLen = newText.size();

    size_t pref = 0;
    while (pref < oldLen && pref < newLen && m_styledNote[pref].ch == newText[pref]) {
        ++pref;
    }

    size_t suff = 0;
    while (suff < (oldLen - pref) && suff < (newLen - pref) &&
        m_styledNote[oldLen - 1 - suff].ch == newText[newLen - 1 - suff]) {
        ++suff;
    }

    std::vector<StyledChar> updated;
    updated.reserve(newLen);
    for (size_t i = 0; i < pref; ++i) updated.push_back(m_styledNote[i]);
    for (size_t i = pref; i < newLen - suff; ++i) updated.push_back({ newText[i], m_currentColor });
    for (size_t i = oldLen - suff; i < oldLen; ++i) updated.push_back(m_styledNote[i]);
    m_styledNote = std::move(updated);

    if (auto it = g_frameActions.find(m_actionKey); it != g_frameActions.end()) {
        it->second.note = serializeStyledNote();
        updateTickCache();
        if (m_onModified) m_onModified();
    }
    m_noteOverlayDirty = true;
    syncNoteInputColors();
}

namespace {
    void collectLabelsRecursive(CCNode* root, CCNode* ignoreNode, std::vector<geode::Label*>& out) {
        if (!root) return;
        auto* children = root->getChildren();
        if (!children) return;
        for (unsigned int i = 0; i < children->count(); ++i) {
            auto* child = static_cast<CCNode*>(children->objectAtIndex(i));
            if (!child || child == ignoreNode) continue;
            if (auto* lbl = typeinfo_cast<geode::Label*>(child)) {
                out.push_back(lbl);
            }
            collectLabelsRecursive(child, ignoreNode, out);
        }
    }

    void collectSpritesRecursive(CCNode* root, std::vector<CCSprite*>& out) {
        if (!root) return;
        auto* children = root->getChildren();
        if (!children) return;
        for (unsigned int i = 0; i < children->count(); ++i) {
            auto* child = static_cast<CCNode*>(children->objectAtIndex(i));
            if (!child) continue;
            if (auto* spr = typeinfo_cast<CCSprite*>(child)) {
                out.push_back(spr);
            }
            collectSpritesRecursive(child, out);
        }
    }
}

void FrameCustomPopup::syncNoteInputColors() {
    if (!m_noteInput) return;

    // 定位真正的输入文本 Label（跳过 placeholder）
    if (!m_textLabel || !m_textLabel->getParent()) {
        m_textLabel = nullptr;
        if (!m_styledNote.empty()) {
            std::vector<geode::Label*> labels;
            collectLabelsRecursive(m_noteInput, m_noteOverlay, labels);

            std::string curStr = m_noteInput->getString();
            for (auto* lbl : labels) {
                if (auto* proto = typeinfo_cast<CCLabelProtocol*>(lbl)) {
                    if (proto->getString() && curStr == proto->getString()) {
                        m_textLabel = lbl;
                        break;
                    }
                }
            }
            if (!m_textLabel) {
                for (auto* lbl : labels) {
                    std::string id = lbl->getID();
                    if (id.find("placeholder") != std::string::npos) continue;
                    if (lbl->isVisible() && lbl->getOpacity() > 0 && lbl->boundingBox().size.width > 0.f) {
                        m_textLabel = lbl;
                    }
                }
            }
            if (!m_textLabel && !labels.empty()) {
                m_textLabel = labels.back();
            }
        }
    }

    if (m_styledNote.empty()) {
        if (m_textLabel) {
            m_textLabel->setVisible(true);
            m_textLabel->setOpacity(255);
            if (auto* children = m_textLabel->getChildren()) {
                for (unsigned int i = 0; i < children->count(); ++i) {
                    if (auto* batch = typeinfo_cast<CCSpriteBatchNode*>(children->objectAtIndex(i))) {
                        batch->setVisible(true);
                    }
                }
            }
        }
        if (m_noteOverlay) m_noteOverlay->setVisible(false);
        m_noteOverlayDirty = false;
        return;
    }

    if (!m_textLabel) return;

    // 路径 1：真正的 Label 暴露逐字 CCSprite，直接逐字上色
    std::vector<CCSprite*> glyphs;
    collectSpritesRecursive(m_textLabel, glyphs);

    size_t nonNewline = 0, visibleOnly = 0;
    for (const auto& sc : m_styledNote) {
        if (sc.ch != '\n') ++nonNewline;
        if (sc.ch != '\n' && sc.ch != ' ' && sc.ch != '\r' && sc.ch != '\t') ++visibleOnly;
    }

    if (!glyphs.empty() && (glyphs.size() == nonNewline || glyphs.size() == visibleOnly)) {
        m_textLabel->setVisible(true);
        if (m_noteOverlay) m_noteOverlay->setVisible(false);
        bool skipSpaces = (glyphs.size() == visibleOnly && visibleOnly != nonNewline);
        size_t idx = 0;
        for (const auto& sc : m_styledNote) {
            if (sc.ch == '\n') continue;
            if (skipSpaces && (sc.ch == ' ' || sc.ch == '\r' || sc.ch == '\t')) continue;
            if (idx < glyphs.size()) glyphs[idx++]->setColor(sc.color);
        }
        m_noteOverlayDirty = false;
        return;
    }

    // 路径 2：底层无独立字形精灵，隐藏原文本并在同一父节点内按原 boundingBox 精确贴合
    CCRect bbox = m_textLabel->boundingBox();
    m_textLabel->setVisible(true);
    m_textLabel->setCascadeOpacityEnabled(false);
    m_textLabel->setOpacity(0);
    if (auto* children = m_textLabel->getChildren()) {
        for (unsigned int i = 0; i < children->count(); ++i) {
            if (auto* batch = typeinfo_cast<CCSpriteBatchNode*>(children->objectAtIndex(i))) {
                batch->setVisible(false);
            }
        }
    }

    CCNode* targetParent = m_textLabel->getParent() ? m_textLabel->getParent() : static_cast<CCNode*>(m_noteInput);
    if (m_noteOverlay && m_noteOverlay->getParent() != targetParent) {
        m_noteOverlay->removeFromParent();
        m_noteOverlay = nullptr;
        m_noteOverlayDirty = true;
    }

    if (!m_noteOverlay) {
        m_noteOverlay = CCLabelBMFont::create("", "bigFont.fnt");
        targetParent->addChild(m_noteOverlay, m_textLabel->getZOrder());
        m_noteOverlayDirty = true;
    }
    m_noteOverlay->setVisible(true);

    float maxW = m_textLabel->getMaxWidth();
    CCTextAlignment align = kCCTextAlignmentLeft;
    switch (m_textLabel->getAlignment()) {
    case geode::Label::Alignment::Center: align = kCCTextAlignmentCenter; break;
    case geode::Label::Alignment::Right:  align = kCCTextAlignmentRight;  break;
    default:                              align = kCCTextAlignmentLeft;   break;
    }

    if (m_noteOverlayDirty ||
        std::abs(maxW - m_lastOverlayMaxWidth) > 0.01f ||
        align != m_lastOverlayAlign) {
        m_noteOverlayDirty = false;
        m_lastOverlayMaxWidth = maxW;
        m_lastOverlayAlign = align;

        m_noteOverlay->setWidth(maxW);
        applyRichTextToLabel(m_noteOverlay, serializeStyledNote(), align);
    }

    m_noteOverlay->setAnchorPoint(m_textLabel->getAnchorPoint());
    m_noteOverlay->setPosition(m_textLabel->getPosition());
    m_noteOverlay->setScaleX(m_textLabel->getScaleX());
    m_noteOverlay->setScaleY(m_textLabel->getScaleY());
}

void FrameCustomPopup::visit() {
    this->syncNoteInputColors();
    Popup::visit();
}

void FrameCustomPopup::syncColorSprite() {
    if (!m_colorSprite) return;
    m_colorSprite->setColor(m_currentColor);
    m_colorSprite->setOpacity(255);
}

void FrameCustomPopup::onPickColor(CCObject*) {
    Ref<FrameCustomPopup> safeThis = this;
    auto popup = geode::ColorPickPopup::create({
        m_currentColor.r, m_currentColor.g, m_currentColor.b, 255
        });
    popup->setCallback([safeThis](ccColor4B color) {
        if (!safeThis || !safeThis->getParent()) return;
        safeThis->m_currentColor = { color.r, color.g, color.b };
        safeThis->syncColorSprite();
        });
    popup->show();
}

void FrameCustomPopup::onResetColor(CCObject*) {
    m_currentColor = { 255, 255, 255 };
    syncColorSprite();
}

void FrameCustomPopup::showInstant() {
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