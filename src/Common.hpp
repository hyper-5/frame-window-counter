#pragma once
#include <Geode/Geode.hpp>

using namespace geode::prelude;

// 割线法最大迭代次数
#define MAXITERATION1 10
// 二分法最大迭代次数
#define MAXITERATION2 60
// 搜索区间最大右边界值
#define MAXRIGHT 1000000000000000.0
// 搜索区间最小左边界值
#define MINLEFT 0.001
// 自动保存时间间隔 (秒)
#define AUTOSAVETIME 180

// 默认模型与计算常数
constexpr double DEFAULT_MACRO_FPS = 240.0;        // 默认 TPS
constexpr double DEFAULT_RESPAWN_TIME = 0.5;       // 默认复活时间 (秒)
constexpr double DEFAULT_TARGET_TIME = 86400.0;    // 默认目标求解时间 24小时 (秒)
constexpr double DEFAULT_K_T = 0.0016520833717346; // Nerve
constexpr double DEFAULT_K_U = 0.0002727763242154; // Fatigue
constexpr double DEFAULT_K_C = 0.2784421686721826; // CPS

// 默认显示外观常数
constexpr float DEFAULT_MARKER_CIRCLE_SCALE = 1.0f; // 圆圈缩放
constexpr float DEFAULT_MARKER_TEXT_SCALE = 0.5f; // 圆圈左侧数字缩放
constexpr float DEFAULT_HUD_TEXT_SCALE = 0.5f; // 左上角计数文字缩放
constexpr float DEFAULT_HUD_LINE_SPACING = 18.0f;// 左上角计数行间距
constexpr float DEFAULT_PREC_TEXT_SCALE = 0.3f; // 左下角 Precision 文字缩放
constexpr float DEFAULT_PREC_LINE_SPACING = 12.0f; // 左下角 Precision 行间距

constexpr bool DEFAULT_SHOW_INPUT_TIMELINE = true; // 默认开启实时输入时间轴图表
constexpr bool DEFAULT_SHOW_HUD_LABELS = true; // 默认显示左上角计数标签
constexpr bool DEFAULT_AUTO_SAVE_ENABLED = true; // 默认开启自动保存
constexpr int DEFAULT_AUTO_SAVE_INTERVAL = AUTOSAVETIME; // 默认自动保存间隔 (秒)
constexpr bool DEFAULT_PLAY_AUDIO = true; // 默认开启音频播放
constexpr float DEFAULT_TIMINGS_TEXT_SCALE = 0.4f;  // 右上角 Timings 文字缩放
constexpr float DEFAULT_NOTE_TEXT_SCALE = 0.45f;    // 右上角 Note 文字缩放
constexpr bool DEFAULT_SHOW_TIMINGS = true;         // 默认开启 Show Timings
constexpr bool DEFAULT_SHOW_NOTES = true;           // 默认开启 Show Notes
constexpr float DEFAULT_TIMELINE_SPEED = 1.0f; // 时间轴滚动速度倍率

inline void stopAlertAnimation(FLAlertLayer* alert) {
    if (!alert) return;
    if (alert->m_mainLayer) {
        alert->m_mainLayer->stopAllActions();
        alert->m_mainLayer->setScale(1.0f);
    }
}

inline void closeAllModPopups() {
#if defined(GEODE_IS_MOBILE)
    auto scene = cocos2d::CCDirector::sharedDirector()->getRunningScene();
    if (!scene) return;

    auto children = scene->getChildren();
    if (!children) return;

    std::string modID = Mod::get()->getID();

    for (int i = children->count() - 1; i >= 0; i--) {
        auto child = static_cast<cocos2d::CCNode*>(children->objectAtIndex(i));
        if (!child) continue;

        // 1. 判断是否是由 Popup 派生的弹窗
        bool isPopup = (typeinfo_cast<Popup*>(child) != nullptr);

        // 2. 判断节点的 ID 是否以本 Mod ID 开头
        std::string childID = child->getID();
        bool isModNode = !childID.empty() && (childID.rfind(modID, 0) == 0);

        if (isPopup || isModNode) {
            child->removeFromParentAndCleanup(true);
        }
    }
#endif
}

struct ParsedRichText {
    std::string plainText;
    std::vector<cocos2d::ccColor3B> colors;
};

inline bool parseHexByte(char hi, char lo, GLubyte& out) {
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
        };
    int h = hexVal(hi), l = hexVal(lo);
    if (h < 0 || l < 0) return false;
    out = static_cast<GLubyte>((h << 4) | l);
    return true;
}

inline ParsedRichText parseRichText(std::string const& rich) {
    ParsedRichText res;
    cocos2d::ccColor3B curColor = { 255, 255, 255 };
    for (size_t i = 0; i < rich.size(); ) {
        if (i + 8 < rich.size() && rich[i] == '<' && rich[i + 1] == '#' && rich[i + 8] == '>') {
            GLubyte r, g, b;
            if (parseHexByte(rich[i + 2], rich[i + 3], r) &&
                parseHexByte(rich[i + 4], rich[i + 5], g) &&
                parseHexByte(rich[i + 6], rich[i + 7], b)) {
                curColor = { r, g, b };
                i += 9;
                continue;
            }
        }
        res.plainText.push_back(rich[i]);
        res.colors.push_back(curColor);
        ++i;
    }
    return res;
}

inline void applyRichTextToLabel(
    cocos2d::CCLabelBMFont* lbl,
    std::string const& rich,
    cocos2d::CCTextAlignment align = cocos2d::kCCTextAlignmentLeft
) {
    if (!lbl) return;
    auto parsed = parseRichText(rich);
    lbl->setString(parsed.plainText.c_str());
    lbl->setAlignment(align);
    for (size_t i = 0; i < parsed.colors.size(); ++i) {
        if (auto* ch = static_cast<cocos2d::CCSprite*>(lbl->getChildByTag(static_cast<int>(i)))) {
            ch->setColor(parsed.colors[i]);
        }
    }
}

inline cocos2d::CCNode* createPencilIconNode(bool highlighted = false) {
    auto container = cocos2d::CCNode::create();
    container->ignoreAnchorPointForPosition(false);
    container->setAnchorPoint({ 0.5f, 0.5f });
    container->setContentSize({ 20.f, 20.f });

    auto draw = cocos2d::CCDrawNode::create();
    draw->setPosition({ 10.f, 10.f });
    draw->setRotation(-45.f);

    const cocos2d::ccColor4F black = { 0.f, 0.f, 0.f, 1.f };
    const cocos2d::ccColor4F bodyColor = highlighted
        ? cocos2d::ccColor4F{ 0.28f, 0.92f, 1.f, 1.f }   // 已自定义：亮青色
    : cocos2d::ccColor4F{ 1.f, 0.78f, 0.16f, 1.f };  // 默认：金黄色
    const cocos2d::ccColor4F woodColor = { 0.95f, 0.80f, 0.58f, 1.f };
    const cocos2d::ccColor4F metalColor = { 0.82f, 0.84f, 0.88f, 1.f };
    const cocos2d::ccColor4F eraserColor = { 0.96f, 0.50f, 0.60f, 1.f };
    const cocos2d::ccColor4F tipColor = { 0.18f, 0.18f, 0.20f, 1.f };

    cocos2d::CCPoint body[4] = { { -3.5f, -2.4f }, { 4.5f, -2.4f }, { 4.5f, 2.4f }, { -3.5f, 2.4f } };
    cocos2d::CCPoint metal[4] = { {  4.5f, -2.4f }, { 6.0f, -2.4f }, { 6.0f, 2.4f }, {  4.5f, 2.4f } };
    cocos2d::CCPoint eraser[4] = { {  6.0f, -2.4f }, { 8.0f, -2.4f }, { 8.0f, 2.4f }, {  6.0f, 2.4f } };
    cocos2d::CCPoint wood[4] = { { -6.0f, -1.1f }, { -3.5f, -2.4f }, { -3.5f, 2.4f }, { -6.0f, 1.1f } };
    cocos2d::CCPoint tip[3] = { { -8.2f,  0.f  }, { -6.0f, -1.1f }, { -6.0f, 1.1f } };

    draw->drawPolygon(body, 4, bodyColor, 0.8f, black);
    draw->drawPolygon(metal, 4, metalColor, 0.8f, black);
    draw->drawPolygon(eraser, 4, eraserColor, 0.8f, black);
    draw->drawPolygon(wood, 4, woodColor, 0.8f, black);
    draw->drawPolygon(tip, 3, tipColor, 0.7f, black);

    container->addChild(draw);
    return container;
}