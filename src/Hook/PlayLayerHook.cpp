#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/binding/CheckpointObject.hpp>
#include <Geode/ui/Label.hpp>
#include "../Data/State.hpp"
#include "../Common.hpp"
#include "../Audio/SoundManager.hpp"
#include "../UI/FrameActionPopup.hpp"
#include <algorithm>
#include <vector>
#include <map>
#include <cmath>
#include <cstddef>
#include <limits>

using namespace geode::prelude;

struct ActiveMarker {
    Ref<CCNode> node;
    CCPoint worldPos;
};

class $modify(MyPlayLayer, PlayLayer) {
    struct Fields {
        int m_currentFrame = 0;                                 // 基于实际物理步计数的帧号，不受 timewarp 干扰
        int m_lastFrame = -1;                                   // 初始设为 -1，保证第 0 帧能够触发
        std::map<CheckpointObject*, int> m_checkpointMap;       // 记录每个检查点创建时的真实物理帧号
        bool m_inResetLevel = false;                            // 标记当前是否处于 PlayLayer::resetLevel() 执行期间
        bool m_loadedCheckpointInReset = false;                 // 标记本次 resetLevel() 是否实际加载了检查点
        int m_loadedCheckpointFrame = 0;                        // 本次 resetLevel() 加载的检查点帧号
        std::map<int, int> m_hudCounts;                         // 各预设 ID 对应的当前累计命中次数
        Ref<CCNode> m_hudNode = nullptr;                        // 左上角 HUD 容器节点
        Ref<CCNode> m_precNode = nullptr;                       // 左下角 Precision L* 容器节点
        int m_lastPrecIndex = -1;                               // 上一次渲染 L* 时所处的有效动作索引
        bool m_wasCalculating = false;                          // 记录上一帧是否处于后台计算中
        bool m_wasPrecDirty = false;                            // 记录上一次渲染时 g_isLStarDirty 的状态
        std::vector<ActiveMarker> m_activeMarkers;              // 记录标记节点及其原始世界坐标
        std::map<int, Ref<CCLabelBMFont>> m_countLabels;        // 缓存各预设的数字标签以支持高性能局部文本刷新

        // 1P 与 2P 分立的最近画圈帧号记录
        int m_lastSpawnFrame1P = -1;
        int m_lastSpawnFrame2P = -1;

        // 右上角帧备注显示组件与淡出起止物理帧
        Ref<CCLabelBMFont> m_noteLabel = nullptr;
        int m_noteStartFrame = -1;
        int m_noteEndFrame = -1;
        GLubyte m_noteBaseOpacity = 255;

        Ref<CCLabelBMFont> m_timingsLabel = nullptr;
        int m_timingsStartFrame = -1;
        int m_timingsEndFrame = -1;
        GLubyte m_timingsBaseOpacity = 255;

        // 实时输入时间轴组件
        Ref<CCNode> m_timelineNode = nullptr;
        Ref<CCDrawNode> m_timelineDraw = nullptr;
        Ref<CCNode> m_timelineInfoNode = nullptr;
        Ref<geode::Label> m_timelineFrameLabel = nullptr;
        Ref<geode::TextInput> m_timelineWinInput = nullptr;
        Ref<CCMenuItemToggler> m_timelineDrawToggle = nullptr;
        Ref<CCNode> m_timelineAddNode = nullptr;
        int m_lastTimelineFrame = -999999;
        uint64_t m_lastTimelineRevision = 0;
        std::string m_activeTimelineKey = "";
        bool m_suppressTimelineInput = false;

#if defined(GEODE_IS_MOBILE)
        bool m_isLevelEnd = false;                              // 标记关卡是否已触碰终点
#endif
    };

    bool init(GJGameLevel * level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        g_lastAutoSaveTime = std::chrono::steady_clock::now();
        loadModData();

        m_fields->m_currentFrame = 0;
        m_fields->m_lastFrame = -1;
        m_fields->m_checkpointMap.clear();
        m_fields->m_inResetLevel = false;
        m_fields->m_loadedCheckpointInReset = false;
        m_fields->m_loadedCheckpointFrame = 0;
        m_fields->m_lastPrecIndex = -1;
        m_fields->m_wasCalculating = false;
        m_fields->m_wasPrecDirty = false;
        m_fields->m_hudCounts.clear();
        m_fields->m_activeMarkers.clear();
        m_fields->m_countLabels.clear();
        m_fields->m_lastSpawnFrame1P = -1;
        m_fields->m_lastSpawnFrame2P = -1;
        m_fields->m_noteLabel = nullptr;
        m_fields->m_noteStartFrame = -1;
        m_fields->m_noteEndFrame = -1;
        m_fields->m_noteBaseOpacity = 255;
        m_fields->m_timingsLabel = nullptr;
        m_fields->m_timingsStartFrame = -1;
        m_fields->m_timingsEndFrame = -1;
        m_fields->m_timingsBaseOpacity = 255;

#if defined(GEODE_IS_MOBILE)
        m_fields->m_isLevelEnd = false;
        this->createMobileShortcutBtn();
#endif

        this->rebuildHUD();
        this->rebuildInputTimeline();
        this->updateInputTimeline(m_fields->m_currentFrame, true);
        this->schedule(schedule_selector(MyPlayLayer::onMyTick));

        return true;
    }

    CheckpointObject* createCheckpoint() {
        auto cp = PlayLayer::createCheckpoint();
        if (cp) {
            m_fields->m_checkpointMap[cp] = m_fields->m_currentFrame;
        }
        return cp;
    }

    void storeCheckpoint(CheckpointObject * cp) {
        if (cp && !m_fields->m_checkpointMap.contains(cp)) {
            m_fields->m_checkpointMap[cp] = m_fields->m_currentFrame;
        }
        PlayLayer::storeCheckpoint(cp);
    }

    void removeCheckpoint(bool p0) {
        PlayLayer::removeCheckpoint(p0);
    }

    void removeAllCheckpoints() {
        PlayLayer::removeAllCheckpoints();
        m_fields->m_checkpointMap.clear();
    }

    void togglePracticeMode(bool practiceMode) {
        PlayLayer::togglePracticeMode(practiceMode);
        if (!this->m_checkpointArray || this->m_checkpointArray->count() == 0) {
            m_fields->m_checkpointMap.clear();
        }
    }

    void resetLevelFromStart() {
        m_fields->m_checkpointMap.clear();
        PlayLayer::resetLevelFromStart();
    }

    void loadFromCheckpoint(CheckpointObject * p0) {
        PlayLayer::loadFromCheckpoint(p0);

        if (!p0) return;

        auto it = m_fields->m_checkpointMap.find(p0);
        if (it == m_fields->m_checkpointMap.end()) return;

        int frame = it->second;
        if (m_fields->m_inResetLevel) {
            m_fields->m_loadedCheckpointInReset = true;
            m_fields->m_loadedCheckpointFrame = frame;
        }
        else {
            m_fields->m_currentFrame = frame;
            m_fields->m_lastFrame = frame - 1;
            m_fields->m_lastPrecIndex = -1;
            g_forcePrecRedraw = true;
            m_fields->m_hudCounts.clear();
            m_fields->m_lastSpawnFrame1P = -1;
            m_fields->m_lastSpawnFrame2P = -1;
            this->clearFrameNote();
            this->clearFrameTimings();
        }
    }

#if defined(GEODE_IS_MOBILE)
    // 创建移动端快捷入口按钮
    void createMobileShortcutBtn() {
        if (!this->m_uiLayer) return;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        // 依次尝试获取合适的图标
        auto sprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn02_001.png");
        if (!sprite) {
            sprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        }
        if (!sprite) {
            sprite = CCSprite::createWithSpriteFrameName("GJ_menuBtn_001.png");
        }

        sprite->setScale(0.6f);
        sprite->setOpacity(180);

        auto btn = CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(MyPlayLayer::onOpenModMenu)
        );
        btn->setID("mobile-shortcut-btn"_spr);

        auto menu = CCMenu::create();
        menu->setID("mobile-shortcut-menu"_spr);
        menu->setZOrder(100);
        menu->setPosition(winSize.width - 32.f, 32.f);
        menu->addChild(btn);

        this->m_uiLayer->addChild(menu);
    }

    // 点击按钮打开/切换 Mod 窗口
    void onOpenModMenu(CCObject*) {
        // 如果关卡已经完成/正在播放通关动画，禁止再弹出 Mod
        if (m_fields->m_isLevelEnd) {
            return;
        }

        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (!scene) return;

        // 如果弹窗已打开，再次按下则关闭；否则打开主弹窗
        if (auto existing = scene->getChildByID("FrameActionPopup"_spr)) {
            existing->removeFromParentAndCleanup(true);
            return;
        }

        if (auto popup = FrameActionPopup::create()) {
            popup->setID("FrameActionPopup"_spr);
            popup->showInstant();
        }
    }

    // 切后台或手动暂停时关闭所有弹窗
    void pauseGame(bool p0) {
        closeAllModPopups();
        PlayLayer::pauseGame(p0);
    }

    // 触碰终点通关时关闭所有弹窗并加锁
    void levelComplete() {
        m_fields->m_isLevelEnd = true;
        closeAllModPopups();
        PlayLayer::levelComplete();
    }
#endif

    void onQuit() {
        this->unschedule(schedule_selector(MyPlayLayer::onMyTick));
        this->destroyInputTimeline();
        this->clearFrameNote();
        this->clearFrameTimings();
        SoundManager::stopAll();
        PlayLayer::onQuit();
    }

    void recalculateAndRefreshHUD() {
        if (!g_modEnabled || !g_showHudLabels) {
            if (m_fields->m_hudNode) {
                m_fields->m_hudNode->removeFromParent();
                m_fields->m_hudNode = nullptr;
                m_fields->m_countLabels.clear();
            }
            return;
        }

        m_fields->m_hudCounts.clear();
        for (const auto& action : g_tickActionsCache) {
            if (action.shouldDraw && action.frame <= m_fields->m_lastFrame) {
                double fw = action.frameWindow;
                double ifVal = static_cast<double>(action.ifCount);
                for (const auto& [idStr, preset] : g_labelPresets) {
                    double targetVal = preset.useIF ? ifVal : fw;
                    if (targetVal >= preset.minVal && targetVal <= preset.maxVal) {
                        m_fields->m_hudCounts[preset.id]++;
                    }
                }
            }
        }
        this->rebuildHUD();
    }

    void resetLevel() {
        m_fields->m_inResetLevel = true;
        m_fields->m_loadedCheckpointInReset = false;
        m_fields->m_loadedCheckpointFrame = 0;

        PlayLayer::resetLevel();

        m_fields->m_inResetLevel = false;
        SoundManager::stopAll();
        this->clearFrameNote();
        this->clearFrameTimings();

#if defined(GEODE_IS_MOBILE)
        m_fields->m_isLevelEnd = false; // 复活时重置通关锁
#endif

        int restoreFrame = 0;
        if (m_fields->m_loadedCheckpointInReset) {
            restoreFrame = m_fields->m_loadedCheckpointFrame;
        }
        else if (this->m_isPracticeMode &&
            this->m_checkpointArray &&
            this->m_checkpointArray->count() > 0) {
            if (auto* cp = static_cast<CheckpointObject*>(this->m_checkpointArray->lastObject())) {
                auto it = m_fields->m_checkpointMap.find(cp);
                if (it != m_fields->m_checkpointMap.end()) {
                    restoreFrame = it->second;
                }
            }
        }

        m_fields->m_currentFrame = restoreFrame;
        m_fields->m_lastFrame = restoreFrame - 1;
        m_fields->m_lastPrecIndex = -1;
        g_forcePrecRedraw = true;
        m_fields->m_hudCounts.clear();
        m_fields->m_lastSpawnFrame1P = -1;
        m_fields->m_lastSpawnFrame2P = -1;

        // 清空存活标记
        for (auto& marker : m_fields->m_activeMarkers) {
            if (marker.node) marker.node->removeFromParent();
        }
        m_fields->m_activeMarkers.clear();

        // 重新统计复活起点之前的 HUD 数据
        for (const auto& action : g_tickActionsCache) {
            if (action.shouldDraw && action.frame <= m_fields->m_lastFrame) {
                double fw = action.frameWindow;
                double ifVal = static_cast<double>(action.ifCount);
                for (const auto& [idStr, preset] : g_labelPresets) {
                    double targetVal = preset.useIF ? ifVal : fw;
                    if (targetVal >= preset.minVal && targetVal <= preset.maxVal) {
                        m_fields->m_hudCounts[preset.id]++;
                    }
                }
            }
        }

        this->updateHUDCounts();
        this->updatePrecisionHUD(m_fields->m_currentFrame);
        this->updateInputTimeline(m_fields->m_currentFrame, true);

        if (this->m_objectLayer) {
            auto children = this->m_objectLayer->getChildren();
            if (children) {
                for (int i = children->count() - 1; i >= 0; i--) {
                    auto child = static_cast<CCNode*>(children->objectAtIndex(i));
                    if (child->getID() == "frame-window-marker"_spr) {
                        child->removeFromParent();
                    }
                }
            }
        }
    }

    void updatePrecisionHUD(int currentFrame) {
        if (!g_modEnabled) {
            if (m_fields->m_precNode) {
                m_fields->m_precNode->removeFromParent();
                m_fields->m_precNode = nullptr;
            }
            return;
        }

        bool isCalc = g_isCalculating.load();

        if (isCalc) {
            m_fields->m_wasCalculating = true;
            if (!m_fields->m_precNode || g_forcePrecRedraw) {
                g_forcePrecRedraw = false;

                if (m_fields->m_precNode) m_fields->m_precNode->removeFromParent();
                m_fields->m_precNode = CCNode::create();
                m_fields->m_precNode->setPosition({ 5.f, 5.f });
                m_fields->m_precNode->setID("frame-window-prec"_spr);

                if (this->m_uiLayer) this->m_uiLayer->addChild(m_fields->m_precNode, 1);
                else this->addChild(m_fields->m_precNode, 1);

                auto lbl = CCLabelBMFont::create("Calculating L*... 0.0%", "bigFont.fnt");
                lbl->setAnchorPoint({ 0.f, 0.f });
                lbl->setPosition({ 0.f, 0.f });
                lbl->setScale(g_precTextScale * (0.35f / 0.3f));
                lbl->setColor({ 255, 200, 50 });
                lbl->setID("computing-label"_spr);
                m_fields->m_precNode->addChild(lbl);
            }
            else {
                if (auto lbl = static_cast<CCLabelBMFont*>(m_fields->m_precNode->getChildByID("computing-label"_spr))) {
                    lbl->setString(fmt::format("Calculating L*... {:.1f}%", g_calcProgress.load()).c_str());
                }
            }
            return;
        }

        if (m_fields->m_wasCalculating) {
            m_fields->m_wasCalculating = false;
            g_forcePrecRedraw = true;
            m_fields->m_lastPrecIndex = -1;
        }

        if (g_validActions.empty()) {
            if (m_fields->m_precNode) {
                m_fields->m_precNode->removeFromParent();
                m_fields->m_precNode = nullptr;
            }
            return;
        }

        int idx = -1;
        auto it = std::upper_bound(g_validActions.begin(), g_validActions.end(), currentFrame,
            [](int frame, const FrameAction& a) { return frame < a.frame; });
        if (it != g_validActions.begin()) {
            idx = static_cast<int>(std::distance(g_validActions.begin(), it) - 1);
        }

        bool isDirty = g_isLStarDirty.load();

        if (idx != m_fields->m_lastPrecIndex ||
            isDirty != m_fields->m_wasPrecDirty ||
            !m_fields->m_precNode ||
            g_forcePrecRedraw)
        {
            m_fields->m_lastPrecIndex = idx;
            m_fields->m_wasPrecDirty = isDirty;
            g_forcePrecRedraw = false;

            if (m_fields->m_precNode) m_fields->m_precNode->removeFromParent();
            m_fields->m_precNode = CCNode::create();
            m_fields->m_precNode->setPosition({ 5.f, 5.f });
            m_fields->m_precNode->setID("frame-window-prec"_spr);

            if (this->m_uiLayer) this->m_uiLayer->addChild(m_fields->m_precNode, 1);
            else this->addChild(m_fields->m_precNode, 1);

            const ccColor3B textColor = isDirty
                ? ccColor3B{ 255, 100, 100 }
            : ccColor3B{ 255, 255, 255 };

            float currentY = 0.f;
            auto addLabel = [&](bool show, const char* prefix, const std::vector<double>& arr) {
                if (!show) return;
                std::string text = prefix;
                if (idx >= 0 && idx < static_cast<int>(arr.size())) {
                    text += fmt::format("{:.2f}", arr[idx]);
                }
                else {
                    text += "0.00";
                }

                auto lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
                lbl->setAnchorPoint({ 0.f, 0.f });
                lbl->setPosition({ 0.f, currentY });
                lbl->setScale(g_precTextScale);
                lbl->setColor(textColor);
                m_fields->m_precNode->addChild(lbl);
                currentY += g_precLineSpacing;
                };

            addLabel(g_showNFC, "Nerve+Fatigue+CPS L*: ", g_vNFC);
            addLabel(g_showFC, "Fatigue+CPS L*: ", g_vFC);
            addLabel(g_showNC, "Nerve+CPS L*: ", g_vNC);
            addLabel(g_showNF, "Nerve+Fatigue L*: ", g_vNF);
            addLabel(g_showC, "CPS L*: ", g_vC);
            addLabel(g_showF, "Fatigue L*: ", g_vF);
            addLabel(g_showN, "Nerve L*: ", g_vN);
            addLabel(g_showBase, "L*: ", g_vBase);

            if (g_showPercent) {
                double pct = 0.0;
                if (idx >= 0 && idx < static_cast<int>(g_vPercent.size())) {
                    pct = g_vPercent[idx];
                }
                std::string text = fmt::format("{:.2f}%", pct);
                auto lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
                lbl->setAnchorPoint({ 0.f, 0.f });
                lbl->setPosition({ 0.f, currentY });
                lbl->setScale(g_precTextScale);
                lbl->setColor(textColor);
                m_fields->m_precNode->addChild(lbl);
                currentY += g_precLineSpacing;
            }
        }
    }

    void rebuildHUD() {
        if (m_fields->m_hudNode) {
            m_fields->m_hudNode->removeFromParent();
            m_fields->m_hudNode = nullptr;
        }
        m_fields->m_countLabels.clear();

        if (!g_modEnabled || !g_showHudLabels) return;

        m_fields->m_hudNode = CCNode::create();
        m_fields->m_hudNode->setPosition({ 5.f, CCDirector::get()->getWinSize().height - 5.f });
        m_fields->m_hudNode->setID("frame-window-hud"_spr);

        if (this->m_uiLayer) this->m_uiLayer->addChild(m_fields->m_hudNode, 9999);
        else this->addChild(m_fields->m_hudNode, 9999);

        struct HudItem {
            int id;
            CCLabelBMFont* textLbl;
            CCLabelBMFont* countLbl;
        };
        std::vector<HudItem> items;
        float maxTextWidth = 25.f * (g_hudTextScale / 0.5f);

        for (int i = 99; i >= 0; i--) {
            std::string idStr = std::to_string(i);
            if (!g_labelPresets.contains(idStr)) continue;
            auto& preset = g_labelPresets[idStr];
            if (!preset.showInHud) continue;

            int count = m_fields->m_hudCounts.contains(i) ? m_fields->m_hudCounts[i] : 0;
            auto textLabel = CCLabelBMFont::create((preset.text + ":").c_str(), "bigFont.fnt");
            textLabel->setAnchorPoint({ 0.f, 1.f });
            textLabel->setScale(g_hudTextScale);
            textLabel->setColor({
                static_cast<GLubyte>(preset.color.r * 255),
                static_cast<GLubyte>(preset.color.g * 255),
                static_cast<GLubyte>(preset.color.b * 255)
                });
            textLabel->setOpacity(static_cast<GLubyte>(preset.color.a * 255));

            float currentWidth = textLabel->getScaledContentSize().width;
            if (currentWidth > maxTextWidth) maxTextWidth = currentWidth;

            auto countLabel = CCLabelBMFont::create(std::to_string(count).c_str(), "bigFont.fnt");
            countLabel->setAnchorPoint({ 0.f, 1.f });
            countLabel->setScale(g_hudTextScale);
            countLabel->setColor({
                static_cast<GLubyte>(preset.color.r * 255),
                static_cast<GLubyte>(preset.color.g * 255),
                static_cast<GLubyte>(preset.color.b * 255)
                });
            countLabel->setOpacity(static_cast<GLubyte>(preset.color.a * 255));

            items.push_back({ i, textLabel, countLabel });
        }

        float currentY = -10.f;
        for (auto& item : items) {
            item.textLbl->setPosition({ 0.f, currentY });
            m_fields->m_hudNode->addChild(item.textLbl);

            item.countLbl->setPosition({ maxTextWidth + 3.f, currentY });
            m_fields->m_hudNode->addChild(item.countLbl);

            m_fields->m_countLabels[item.id] = item.countLbl;
            currentY -= g_hudLineSpacing;
        }
    }

    void updateHUDCounts() {
        if (!g_modEnabled || !g_showHudLabels) {
            if (m_fields->m_hudNode) {
                m_fields->m_hudNode->removeFromParent();
                m_fields->m_hudNode = nullptr;
                m_fields->m_countLabels.clear();
            }
            return;
        }

        if (!m_fields->m_hudNode) {
            this->rebuildHUD();
            return;
        }

        for (auto& [id, countLbl] : m_fields->m_countLabels) {
            if (countLbl) {
                int count = m_fields->m_hudCounts.contains(id) ? m_fields->m_hudCounts[id] : 0;
                countLbl->setString(std::to_string(count).c_str());
            }
        }
    }

    void playHUDCountAnimation(int presetId) {
        auto it = m_fields->m_countLabels.find(presetId);
        if (it == m_fields->m_countLabels.end() || !it->second) return;

        auto countLbl = it->second;

        std::string idStr = std::to_string(presetId);
        ccColor3B origColor = { 255, 255, 255 };
        if (g_labelPresets.contains(idStr)) {
            auto& p = g_labelPresets[idStr];
            origColor = {
                static_cast<GLubyte>(p.color.r * 255),
                static_cast<GLubyte>(p.color.g * 255),
                static_cast<GLubyte>(p.color.b * 255)
            };
        }

        // 清理残留的旧 Glow 节点
        const int TAG_GLOW_NODE = 20000 + presetId;
        if (m_fields->m_hudNode) {
            if (auto oldGlow = m_fields->m_hudNode->getChildByTag(TAG_GLOW_NODE)) {
                oldGlow->removeFromParentAndCleanup(true);
            }
        }

        constexpr int TAG_SCALE = 1001;
        constexpr int TAG_TINT = 1002;

        countLbl->stopActionByTag(TAG_SCALE);
        countLbl->stopActionByTag(TAG_TINT);

        // 动画时长与幅度配置
        constexpr float TIME_UP = 0.06f; // 放大并变白的时长
        constexpr float TIME_DOWN = 0.20f; // 缩回并恢复原色的时长
        const float baseScale = g_hudTextScale;
        const float peakScale = g_hudTextScale * 1.2f;

        // 缩放动画
        auto scaleUp = CCEaseSineOut::create(CCScaleTo::create(TIME_UP, peakScale));
        auto scaleDown = CCEaseSineOut::create(CCScaleTo::create(TIME_DOWN, baseScale));
        auto scaleSeq = CCSequence::create(scaleUp, scaleDown, nullptr);
        scaleSeq->setTag(TAG_SCALE);
        countLbl->runAction(scaleSeq);

        // 颜色渐变
        auto tintToWhite = CCEaseSineOut::create(CCTintTo::create(TIME_UP, 255, 255, 255));
        auto tintToOrig = CCEaseSineOut::create(CCTintTo::create(TIME_DOWN, origColor.r, origColor.g, origColor.b));
        auto tintSeq = CCSequence::create(tintToWhite, tintToOrig, nullptr);
        tintSeq->setTag(TAG_TINT);
        countLbl->runAction(tintSeq);
    }

    void updateAndCleanMarkers() {
        if (!this->m_objectLayer) return;

        CCSize winSize = CCDirector::get()->getWinSize();
        float layerScale = std::abs(this->m_objectLayer->getScaleY());

        constexpr float margin = 300.0f;
        float minX = -margin;
        float maxX = winSize.width + margin;
        float minY = -margin;
        float maxY = winSize.height + margin;

        for (auto it = m_fields->m_activeMarkers.begin(); it != m_fields->m_activeMarkers.end(); ) {
            auto& marker = *it;
            if (!marker.node || !marker.node->getParent()) {
                it = m_fields->m_activeMarkers.erase(it);
                continue;
            }

            // 将物体层的世界坐标转换为屏幕坐标
            CCPoint screenPos = this->m_objectLayer->convertToWorldSpace(marker.worldPos);
            marker.node->setPosition(screenPos);
            marker.node->setScale(layerScale); // 随摄像机缩放同步变化

            // 越界清理
            if (screenPos.x < minX || screenPos.x > maxX || screenPos.y < minY || screenPos.y > maxY) {
                marker.node->removeFromParent();
                it = m_fields->m_activeMarkers.erase(it);
            }
            else {
                ++it;
            }
        }
    }

    void layoutTopRightOverlays() {
        auto winSize = CCDirector::get()->getWinSize();
        float rightX = winSize.width - 8.f;
        float topY = winSize.height - 8.f;
        float maxWidth = winSize.width * 0.45f;
        float nextY = topY;

        // Timings 在最上方（仅当 Show Timings 开启且当前有 Timings 节点）
        if (g_showTimings && m_fields->m_timingsLabel) {
            auto* lbl = m_fields->m_timingsLabel.data();
            lbl->setScale(g_timingsTextScale);
            float scaledW = lbl->getScaledContentSize().width;
            if (scaledW > maxWidth && scaledW > 1e-3f) {
                lbl->setScale(g_timingsTextScale * (maxWidth / scaledW));
            }
            lbl->setPosition({ rightX, topY });
            nextY = topY - lbl->getScaledContentSize().height - 6.f;
        }

        // Note 紧跟在 Timings 下方；若未显示 Timings 则直接顶在右上角最上方
        if (g_showNotes && m_fields->m_noteLabel) {
            auto* lbl = m_fields->m_noteLabel.data();
            lbl->setScale(g_noteTextScale);
            float scaledW = lbl->getScaledContentSize().width;
            if (scaledW > maxWidth && scaledW > 1e-3f) {
                lbl->setScale(g_noteTextScale * (maxWidth / scaledW));
            }
            lbl->setPosition({ rightX, nextY });
        }
    }

    void clearFrameTimings() {
        if (m_fields->m_timingsLabel) {
            m_fields->m_timingsLabel->removeFromParent();
            m_fields->m_timingsLabel = nullptr;
        }
        m_fields->m_timingsStartFrame = -1;
        m_fields->m_timingsEndFrame = -1;
        m_fields->m_timingsBaseOpacity = 255;
    }

    void showFrameTimings(double frameWindow, ccColor4F color, int startFrame, int endFrame) {
        this->clearFrameTimings();
        if (!g_modEnabled || !g_showTimings) return;

        double fps = g_macroFps > 1e-6 ? g_macroFps : DEFAULT_MACRO_FPS;
        double msVal = (frameWindow * 1000.0) / fps;
        std::string line1 = fmt::format("{:.2f} ms", msVal);
        std::string line2 = (frameWindow > 1e-9)
            ? fmt::format("{:.2f} Hz", fps / frameWindow)
            : "-- Hz";
        std::string text = line1 + "\n" + line2;

        auto lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        lbl->setID("frame-window-timings"_spr);
        lbl->setAlignment(kCCTextAlignmentRight);
        lbl->setAnchorPoint({ 1.f, 1.f });
        lbl->setColor({
            static_cast<GLubyte>(std::clamp(color.r, 0.f, 1.f) * 255.f),
            static_cast<GLubyte>(std::clamp(color.g, 0.f, 1.f) * 255.f),
            static_cast<GLubyte>(std::clamp(color.b, 0.f, 1.f) * 255.f)
            });

        GLubyte baseOpacity = static_cast<GLubyte>(std::clamp(color.a, 0.f, 1.f) * 255.f);
        lbl->setOpacity(baseOpacity);

        if (this->m_uiLayer) this->m_uiLayer->addChild(lbl, 9999);
        else this->addChild(lbl, 9999);

        m_fields->m_timingsLabel = lbl;
        m_fields->m_timingsStartFrame = startFrame;
        m_fields->m_timingsEndFrame = std::max(startFrame + 1, endFrame);
        m_fields->m_timingsBaseOpacity = baseOpacity;

        this->layoutTopRightOverlays();
    }

    void updateFrameTimings(int currentFrame) {
        if (!g_modEnabled || !g_showTimings) {
            if (m_fields->m_timingsLabel) {
                this->clearFrameTimings();
                this->layoutTopRightOverlays();
            }
            return;
        }
        if (!m_fields->m_timingsLabel) return;

        if (currentFrame < m_fields->m_timingsStartFrame || currentFrame >= m_fields->m_timingsEndFrame) {
            this->clearFrameTimings();
            this->layoutTopRightOverlays();
            return;
        }

        float span = static_cast<float>(m_fields->m_timingsEndFrame - m_fields->m_timingsStartFrame);
        float progress = std::clamp(static_cast<float>(currentFrame - m_fields->m_timingsStartFrame) / span, 0.f, 1.f);
        float alphaFactor = 1.f - std::pow(progress, 1.5f);
        m_fields->m_timingsLabel->setOpacity(static_cast<GLubyte>(m_fields->m_timingsBaseOpacity * alphaFactor));
    }

    void clearFrameNote() {
        if (m_fields->m_noteLabel) {
            m_fields->m_noteLabel->removeFromParent();
            m_fields->m_noteLabel = nullptr;
        }
        m_fields->m_noteStartFrame = -1;
        m_fields->m_noteEndFrame = -1;
        m_fields->m_noteBaseOpacity = 255;
    }

    void showFrameNote(const std::string& text, ccColor4F /*color*/, int startFrame, int endFrame) {
        this->clearFrameNote();
        if (!g_modEnabled || !g_showNotes || text.empty()) return;

        auto lbl = CCLabelBMFont::create("", "bigFont.fnt");
        lbl->setID("frame-window-note"_spr);
        lbl->setAnchorPoint({ 1.f, 1.f });

        applyRichTextToLabel(lbl, text, kCCTextAlignmentRight);
        lbl->setOpacity(255);

        if (this->m_uiLayer) this->m_uiLayer->addChild(lbl, 9999);
        else this->addChild(lbl, 9999);

        m_fields->m_noteLabel = lbl;
        m_fields->m_noteStartFrame = startFrame;
        m_fields->m_noteEndFrame = std::max(startFrame + 1, endFrame);
        m_fields->m_noteBaseOpacity = 255;

        this->layoutTopRightOverlays();
    }

    void updateFrameNote(int currentFrame) {
        if (!g_modEnabled || !g_showNotes) {
            this->clearFrameNote();
            return;
        }
        if (!m_fields->m_noteLabel) return;

        if (currentFrame < m_fields->m_noteStartFrame || currentFrame >= m_fields->m_noteEndFrame) {
            this->clearFrameNote();
            return;
        }

        float span = static_cast<float>(m_fields->m_noteEndFrame - m_fields->m_noteStartFrame);
        float progress = std::clamp(static_cast<float>(currentFrame - m_fields->m_noteStartFrame) / span, 0.f, 1.f);
        float alphaFactor = 1.f - std::pow(progress, 1.5f);
        m_fields->m_noteLabel->setOpacity(static_cast<GLubyte>(m_fields->m_noteBaseOpacity * alphaFactor));
    }

    void onPhysicsStep() {
        if (!g_modEnabled) return;
        if (!this->m_player1 || this->m_player1->m_isDead) return;

        m_fields->m_currentFrame++;
        int currentFrame = m_fields->m_currentFrame;

        if (currentFrame < m_fields->m_lastFrame) {
            m_fields->m_lastFrame = currentFrame - 1;
            m_fields->m_lastPrecIndex = -1;
            g_forcePrecRedraw = true;
            m_fields->m_hudCounts.clear();
            m_fields->m_lastSpawnFrame1P = -1;
            m_fields->m_lastSpawnFrame2P = -1;
            SoundManager::stopAll();
            this->clearFrameNote();
            this->clearFrameTimings();

            for (auto& marker : m_fields->m_activeMarkers) {
                if (marker.node) marker.node->removeFromParent();
            }
            m_fields->m_activeMarkers.clear();

            for (const auto& action : g_tickActionsCache) {
                if (action.shouldDraw && action.frame <= m_fields->m_lastFrame) {
                    double fw = action.frameWindow;
                    double ifVal = static_cast<double>(action.ifCount);
                    for (const auto& [idStr, preset] : g_labelPresets) {
                        double targetVal = preset.useIF ? ifVal : fw;
                        if (targetVal >= preset.minVal && targetVal <= preset.maxVal) {
                            m_fields->m_hudCounts[preset.id]++;
                        }
                    }
                }
            }
            this->updateHUDCounts();
        }

        if (currentFrame > m_fields->m_lastFrame) {
            bool skipAudio = (currentFrame - m_fields->m_lastFrame > static_cast<int>(g_macroFps));
            bool needsHudUpdate = false;
            std::vector<int> updatedPresets;

            auto it = std::upper_bound(g_tickActionsCache.begin(), g_tickActionsCache.end(), m_fields->m_lastFrame,
                [](int frame, const FrameAction& a) { return frame < a.frame; });

            while (it != g_tickActionsCache.end() && it->frame <= currentFrame) {
                auto& action = *it;
                if (action.shouldDraw) {
                    double fw = action.frameWindow;
                    int ifVal = action.ifCount;
                    ccColor4F markerColor = { 1.f, 1.f, 1.f, 1.f };
                    int matchedLabelId = std::numeric_limits<int>::max();

                    // 优先使用自定义名称，否则回退至默认命名：frame window + (I/F - 1) 个 '!'
                    std::string markerText;
                    if (!action.customName.empty()) {
                        markerText = action.customName;
                    }
                    else {
                        markerText = formatWindowVal(fw);
                        if (ifVal > 1) {
                            markerText.append(static_cast<size_t>(ifVal - 1), '!');
                        }
                    }

                    // 匹配标签：选取落入范围内且 ID 最小的已启用标签颜色
                    for (auto& [idStr, preset] : g_labelPresets) {
                        double targetVal = preset.useIF ? static_cast<double>(ifVal) : fw;
                        if (targetVal >= preset.minVal && targetVal <= preset.maxVal) {
                            if (preset.showInHud) {
                                if (preset.id < matchedLabelId) {
                                    matchedLabelId = preset.id;
                                    markerColor = preset.color;
                                }
                                if (!skipAudio && !preset.audioPath.empty()) {
                                    SoundManager::playSound(preset.audioPath);
                                }
                            }
                            m_fields->m_hudCounts[preset.id]++;
                            if (preset.showInHud && g_showHudLabels) {
                                needsHudUpdate = true;
                                updatedPresets.push_back(preset.id);
                            }
                        }
                    }

                    bool shouldSpawnMarker = false;
                    if (!action.isPlayer2) {
                        if (action.frame != m_fields->m_lastSpawnFrame1P) {
                            shouldSpawnMarker = true;
                            m_fields->m_lastSpawnFrame1P = action.frame;
                        }
                    }
                    else {
                        if (action.frame != m_fields->m_lastSpawnFrame2P) {
                            shouldSpawnMarker = true;
                            m_fields->m_lastSpawnFrame2P = action.frame;
                        }
                    }

                    if (shouldSpawnMarker) {
                        CCPoint spawnPos = this->m_player1->getPosition();
                        if (action.isPlayer2 && this->m_player2) {
                            spawnPos = this->m_player2->getPosition();
                        }
                        this->spawnFrameWindowMarker(spawnPos, markerText, markerColor);
                    }

                    // 右上角 Timings 与 Note：共用当前帧到下一个激活帧的差值并同步淡出
                    if (!skipAudio && (g_showTimings || (g_showNotes && !action.note.empty()))) {
                        int nextFrame = -1;
                        for (auto nextIt = it + 1; nextIt != g_tickActionsCache.end(); ++nextIt) {
                            if (nextIt->shouldDraw && nextIt->frame > action.frame) {
                                nextFrame = nextIt->frame;
                                break;
                            }
                        }
                        if (nextFrame <= action.frame) {
                            double fps = g_macroFps > 1.0 ? g_macroFps : DEFAULT_MACRO_FPS;
                            nextFrame = action.frame + std::max(1, static_cast<int>(std::round(fps * 2.0)));
                        }

                        if (g_showTimings) {
                            this->showFrameTimings(fw, markerColor, action.frame, nextFrame);
                        }
                        if (g_showNotes && !action.note.empty()) {
                            this->showFrameNote(action.note, action.noteColor, action.frame, nextFrame);
                        }
                    }
                }
                it++;
            }

            m_fields->m_lastFrame = currentFrame;

            if (needsHudUpdate) {
                this->updateHUDCounts();
                if (!skipAudio) {
                    std::sort(updatedPresets.begin(), updatedPresets.end());
                    updatedPresets.erase(std::unique(updatedPresets.begin(), updatedPresets.end()), updatedPresets.end());
                    for (int id : updatedPresets) {
                        this->playHUDCountAnimation(id);
                    }
                }
            }
        }

        this->updateFrameNote(currentFrame);
        this->updateFrameTimings(m_fields->m_currentFrame);
    }

    void onMyTick(float dt) {
        if (!g_modEnabled) return;
        auto gm = GameManager::sharedState();
        this->updateInputTimeline(m_fields->m_currentFrame);
        this->updatePrecisionHUD(m_fields->m_currentFrame);
        this->updateFrameNote(m_fields->m_currentFrame);
        this->updateFrameTimings(m_fields->m_currentFrame);

        if (gm->getPlayLayer() && !gm->getPlayLayer()->m_isPaused) {
            if (this->m_player1 && !this->m_player1->m_isDead) {
                this->updateAndCleanMarkers();
            }
        }
    }

    void spawnFrameWindowMarker(CCPoint pos, const std::string & displayStr, ccColor4F color) {
        auto markerNode = CCNode::create();
        markerNode->setID("frame-window-marker"_spr);

        auto circle = CCDrawNode::create();
        circle->setID("marker-circle"_spr);
        CCPoint verts[64];
        float radius = 13.f;
        for (int i = 0; i < 64; i++) {
            float angle = i * (3.14159f * 2.f) / 64.f;
            verts[i] = CCPoint{ radius * cosf(angle), radius * sinf(angle) };
        }

        float a = color.a;
        float r = color.r * a;
        float g = color.g * a;
        float b = color.b * a;

        circle->drawPolygon(verts, 64, { 0.f, 0.f, 0.f, 0.f }, 4.f, { 0.f, 0.f, 0.f, color.a });
        circle->drawPolygon(verts, 64, { 0.f, 0.f, 0.f, 0.f }, 2.f, { r, g, b, a });
        circle->setScale(g_markerCircleScale);
        markerNode->addChild(circle, 0);

        auto label = CCLabelBMFont::create(displayStr.c_str(), "bigFont.fnt");
        label->setID("marker-label"_spr);
        label->setAnchorPoint({ 1.f, 0.5f });
        label->setPosition({ -(13.f * g_markerCircleScale + 5.f), 0.f });
        label->setScale(g_markerTextScale);
        label->setColor({
            static_cast<GLubyte>(color.r * 255),
            static_cast<GLubyte>(color.g * 255),
            static_cast<GLubyte>(color.b * 255)
            });
        label->setOpacity(static_cast<GLubyte>(color.a * 255));
        markerNode->addChild(label, 1);

        if (this->m_uiLayer) {
            this->m_uiLayer->addChild(markerNode);
        }
        else {
            this->addChild(markerNode, 9999);
        }

        if (this->m_objectLayer) {
            markerNode->setPosition(this->m_objectLayer->convertToWorldSpace(pos));
            markerNode->setScale(std::abs(this->m_objectLayer->getScaleY()));
        }
        else {
            markerNode->setPosition(pos);
        }

        m_fields->m_activeMarkers.push_back({ markerNode, pos });
    }

    void refreshActiveMarkers() {
        for (auto& marker : m_fields->m_activeMarkers) {
            if (!marker.node) continue;
            if (auto circle = marker.node->getChildByID("marker-circle"_spr)) {
                circle->setScale(g_markerCircleScale);
            }
            if (auto label = marker.node->getChildByID("marker-label"_spr)) {
                label->setScale(g_markerTextScale);
                label->setPosition({ -(13.f * g_markerCircleScale + 5.f), 0.f });
            }
        }
    }

    void refreshAllVisuals() {
        this->recalculateAndRefreshHUD();
        g_forcePrecRedraw = true;
        this->updatePrecisionHUD(m_fields->m_currentFrame);
        this->refreshActiveMarkers();
        this->rebuildInputTimeline();
        this->updateInputTimeline(m_fields->m_currentFrame, true);

        if (!g_modEnabled || !g_showTimings) this->clearFrameTimings();
        if (!g_modEnabled || !g_showNotes)   this->clearFrameNote();
        this->layoutTopRightOverlays();
    }

    std::string findActionKeyAtFrame(int frame) {
        std::string k0 = fmt::format("{}_0_0", frame);
        if (auto it = g_frameActions.find(k0); it != g_frameActions.end() && it->second.frame == frame) {
            return k0;
        }
        std::string k1 = fmt::format("{}_1_0", frame);
        if (auto it = g_frameActions.find(k1); it != g_frameActions.end() && it->second.frame == frame) {
            return k1;
        }
        for (const auto& [k, v] : g_frameActions) {
            if (v.frame == frame) return k;
        }
        return "";
    }

    void destroyInputTimeline() {
        if (m_fields->m_timelineWinInput) {
            m_fields->m_timelineWinInput->unfocus();
            m_fields->m_timelineWinInput = nullptr;
        }
        if (m_fields->m_timelineNode) {
            m_fields->m_timelineNode->removeFromParent();
            m_fields->m_timelineNode = nullptr;
        }
        m_fields->m_timelineDraw = nullptr;
        m_fields->m_timelineInfoNode = nullptr;
        m_fields->m_timelineFrameLabel = nullptr;
        m_fields->m_timelineDrawToggle = nullptr;
        m_fields->m_timelineAddNode = nullptr;
        m_fields->m_activeTimelineKey.clear();
        m_fields->m_lastTimelineFrame = -999999;
        m_fields->m_lastTimelineRevision = 0;
    }

    void rebuildInputTimeline() {
        this->destroyInputTimeline();

        if (!g_modEnabled || !g_showInputTimeline) return;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        m_fields->m_timelineNode = CCNode::create();
        m_fields->m_timelineNode->setID("frame-window-timeline"_spr);
        m_fields->m_timelineNode->setPosition({ winSize.width / 2.f, 58.f });

        if (this->m_uiLayer) this->m_uiLayer->addChild(m_fields->m_timelineNode, 90);
        else this->addChild(m_fields->m_timelineNode, 9998);

        // 浅黑半透明底板，确保在白色/亮色关卡背景上竖线和文字依然清晰
        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setColor({ 0, 0, 0 });
        bg->setOpacity(95);
        bg->setContentSize({ 296.f, 86.f });
        bg->setPosition({ 0.f, -4.f });
        m_fields->m_timelineNode->addChild(bg, 0);

        // 静态基线与顶部中央指针 "v"
        auto staticDraw = CCDrawNode::create();
        staticDraw->drawSegment({ -140.f, 0.f }, { 140.f, 0.f }, 0.8f, { 1.f, 1.f, 1.f, 0.9f });
        staticDraw->drawSegment({ -4.5f, 33.f }, { 0.f, 27.f }, 0.9f, { 1.f, 1.f, 1.f, 1.f });
        staticDraw->drawSegment({ 0.f, 27.f }, { 4.5f, 33.f }, 0.9f, { 1.f, 1.f, 1.f, 1.f });
        m_fields->m_timelineNode->addChild(staticDraw, 1);

        // 动态竖线绘制层
        m_fields->m_timelineDraw = CCDrawNode::create();
        m_fields->m_timelineNode->addChild(m_fields->m_timelineDraw, 2);

        // 命中输入帧时显示的下方信息区：Frame + Window 输入框
        m_fields->m_timelineInfoNode = CCNode::create();
        m_fields->m_timelineInfoNode->setPosition({ 0.f, 0.f });
        m_fields->m_timelineInfoNode->setVisible(false);
        m_fields->m_timelineNode->addChild(m_fields->m_timelineInfoNode, 3);

        m_fields->m_timelineFrameLabel = geode::Label::create("Frame: 0", "bigFont.fnt");
        m_fields->m_timelineFrameLabel->setAnchorPoint({ 0.5f, 0.5f });
        m_fields->m_timelineFrameLabel->setPosition({ 0.f, -13.f });
        m_fields->m_timelineFrameLabel->setScale(0.34f);
        m_fields->m_timelineInfoNode->addChild(m_fields->m_timelineFrameLabel);

        auto winLbl = geode::Label::create("Window:", "bigFont.fnt");
        winLbl->setAnchorPoint({ 1.f, 0.5f });
        winLbl->setPosition({ -8.f, -33.f });
        winLbl->setScale(0.32f);
        m_fields->m_timelineInfoNode->addChild(winLbl);

        m_fields->m_timelineWinInput = geode::TextInput::create(58.f, "1");
        m_fields->m_timelineWinInput->setPosition({ 17.f, -33.f });
        m_fields->m_timelineWinInput->setScale(0.68f);
        m_fields->m_timelineWinInput->setFilter("0123456789./");
        m_fields->m_timelineWinInput->setNumericMode(true);
        m_fields->m_timelineWinInput->setCallback([this](std::string const& text) {
            if (m_fields->m_suppressTimelineInput) return;
            if (m_fields->m_activeTimelineKey.empty()) return;

            auto it = g_frameActions.find(m_fields->m_activeTimelineKey);
            if (it == g_frameActions.end()) return;

            bool empty = text.empty();
            double fwVal = parseWindowExpr(text, 1.0);
            if (it->second.isWindowEmpty != empty || std::abs(it->second.frameWindow - fwVal) > 1e-6) {
                it->second.isWindowEmpty = empty;
                it->second.frameWindow = fwVal;
                saveFrames();
                m_fields->m_lastTimelineRevision = g_actionsRevision.load(std::memory_order_relaxed);
                this->recalculateAndRefreshHUD();
            }
            });
        m_fields->m_timelineInfoNode->addChild(m_fields->m_timelineWinInput);

        auto toggleMenu = CCMenu::create();
        toggleMenu->setPosition({ 0.f, 0.f });
        m_fields->m_timelineInfoNode->addChild(toggleMenu);

        m_fields->m_timelineDrawToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(MyPlayLayer::onToggleTimelineDraw),
            0.55f
        );
        m_fields->m_timelineDrawToggle->setPosition({ 52.f, -33.f });
        toggleMenu->addChild(m_fields->m_timelineDrawToggle);

        // 未命中输入帧时显示的快捷新增按钮
        m_fields->m_timelineAddNode = CCNode::create();
        m_fields->m_timelineAddNode->setPosition({ 0.f, 0.f });
        m_fields->m_timelineAddNode->setVisible(false);
        m_fields->m_timelineNode->addChild(m_fields->m_timelineAddNode, 3);

        auto addMenu = CCMenu::create();
        addMenu->setPosition({ 0.f, 0.f });
        m_fields->m_timelineAddNode->addChild(addMenu);

        auto addSpr = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
        addSpr->setScale(0.62f);
        auto addBtn = CCMenuItemSpriteExtra::create(
            addSpr,
            this,
            menu_selector(MyPlayLayer::onTimelineAddFrame)
        );
        addBtn->setPosition({ 0.f, -23.f });
        addMenu->addChild(addBtn);
    }

    void onToggleTimelineDraw(CCObject * sender) {
        if (m_fields->m_activeTimelineKey.empty()) return;
        auto toggle = typeinfo_cast<CCMenuItemToggler*>(sender);
        if (!toggle) return;

        auto it = g_frameActions.find(m_fields->m_activeTimelineKey);
        if (it == g_frameActions.end()) return;

        bool newDraw = !toggle->isToggled();
        if (it->second.shouldDraw != newDraw) {
            it->second.shouldDraw = newDraw;
            saveFrames();
            this->recalculateAndRefreshHUD();
            this->updateInputTimeline(m_fields->m_currentFrame, true, false);
        }
    }

    void onTimelineAddFrame(CCObject*) {
        int frame = m_fields->m_currentFrame;

        if (!this->findActionKeyAtFrame(frame).empty()) return;

        FrameAction act;
        act.frame = frame;
        act.shouldDraw = true;
        act.frameWindow = 1.0;
        act.isWindowEmpty = true;
        act.isPlayer2 = false;

        std::string baseStr = std::to_string(frame) + "_0";
        int idx = 0;
        std::string finalKey = baseStr + "_" + std::to_string(idx);
        while (g_frameActions.contains(finalKey)) {
            idx++;
            finalKey = baseStr + "_" + std::to_string(idx);
        }

        g_frameActions[finalKey] = act;
        saveFrames();
        this->recalculateAndRefreshHUD();
        this->updateInputTimeline(frame, true);

        if (auto scene = CCDirector::sharedDirector()->getRunningScene()) {
            if (auto popup = typeinfo_cast<FrameActionPopup*>(scene->getChildByID("FrameActionPopup"_spr))) {
                popup->jumpToFrame(frame);
            }
        }
    }

    void updateInputTimeline(int currentFrame, bool force = false, bool syncToggle = true) {
        if (!g_modEnabled || !g_showInputTimeline) {
            if (m_fields->m_timelineNode) {
                this->destroyInputTimeline();
            }
            return;
        }

        if (!m_fields->m_timelineNode) {
            this->rebuildInputTimeline();
            force = true;
        }
        if (!m_fields->m_timelineDraw || !m_fields->m_timelineInfoNode) return;

        uint64_t rev = g_actionsRevision.load(std::memory_order_relaxed);
        if (!force && currentFrame == m_fields->m_lastTimelineFrame && rev == m_fields->m_lastTimelineRevision) {
            return;
        }

        m_fields->m_lastTimelineFrame = currentFrame;
        m_fields->m_lastTimelineRevision = rev;

        // 恒定滚动速度，默认 1.0x 等同于 240 TPS 下左右各 0.5 秒
        constexpr float kHalfWidth = 136.f;
        constexpr float kLineHeight = 24.f;
        constexpr float kBasePxPerFrame = kHalfWidth / 120.f;
        float pxPerFrame = kBasePxPerFrame * std::max(0.05f, g_timelineSpeed);
        double visibleHalfFrames = static_cast<double>(kHalfWidth) / static_cast<double>(pxPerFrame);

        int minFrame = currentFrame - static_cast<int>(std::ceil(visibleHalfFrames));
        int maxFrame = currentFrame + static_cast<int>(std::ceil(visibleHalfFrames));

        m_fields->m_timelineDraw->clear();

        auto it = std::lower_bound(
            g_tickActionsCache.begin(),
            g_tickActionsCache.end(),
            minFrame,
            [](const FrameAction& a, int frame) { return a.frame < frame; }
        );

        bool hitCurrentFrame = false;
        while (it != g_tickActionsCache.end() && it->frame <= maxFrame) {
            float x = static_cast<float>(it->frame - currentFrame) * pxPerFrame;
            if (x >= -kHalfWidth && x <= kHalfWidth) {
                bool isCurrent = (it->frame == currentFrame);
                if (isCurrent) hitCurrentFrame = true;

                float alpha = it->shouldDraw ? 1.f : 0.28f;
                ccColor4F color = it->isHold
                    ? ccColor4F{ 1.f * alpha, 0.65f * alpha, 0.f, alpha }         // Hold: 橙色（未激活变暗半透明）
                : ccColor4F{ 1.f * alpha, 1.f * alpha, 1.f * alpha, alpha };  // Release: 白色（未激活变暗半透明）

                float thickness = isCurrent ? 1.25f : 0.75f;
                m_fields->m_timelineDraw->drawSegment({ x, 0.f }, { x, kLineHeight }, thickness, color);
            }
            ++it;
        }

        if (hitCurrentFrame) {
            std::string key = this->findActionKeyAtFrame(currentFrame);
            if (!key.empty()) {
                const auto& act = g_frameActions[key];
                bool keyChanged = (m_fields->m_activeTimelineKey != key);
                m_fields->m_activeTimelineKey = key;

                m_fields->m_timelineInfoNode->setVisible(true);
                if (m_fields->m_timelineAddNode) m_fields->m_timelineAddNode->setVisible(false);
                m_fields->m_timelineFrameLabel->setString(fmt::format("Frame: {}", act.frame).c_str());
                m_fields->m_timelineFrameLabel->setColor(
                    act.isHold ? ccColor3B{ 255, 165, 0 } : ccColor3B{ 255, 255, 255 }
                );

                if (syncToggle && m_fields->m_timelineDrawToggle &&
                    m_fields->m_timelineDrawToggle->isToggled() != act.shouldDraw) {
                    m_fields->m_timelineDrawToggle->toggle(act.shouldDraw);
                }

                std::string winStr = formatWindowInput(act);
                if (keyChanged || m_fields->m_timelineWinInput->getString() != winStr) {
                    m_fields->m_suppressTimelineInput = true;
                    m_fields->m_timelineWinInput->setString(winStr);
                    m_fields->m_suppressTimelineInput = false;
                }
                return;
            }
        }

        // 未停留在输入帧时隐藏信息区并取消输入焦点
        if (!m_fields->m_activeTimelineKey.empty() || m_fields->m_timelineInfoNode->isVisible()) {
            m_fields->m_activeTimelineKey.clear();
            m_fields->m_timelineInfoNode->setVisible(false);
            if (m_fields->m_timelineWinInput) {
                m_fields->m_timelineWinInput->unfocus();
            }
        }

        if (m_fields->m_timelineAddNode) m_fields->m_timelineAddNode->setVisible(true);
    }
};

class $modify(MyPlayerObject, PlayerObject) {
    void update(float dt) {
        PlayerObject::update(dt);

        auto pl = PlayLayer::get();
        if (pl && !pl->m_isPaused && this == pl->m_player1) {
            static_cast<MyPlayLayer*>(pl)->onPhysicsStep();
        }
    }
};

void triggerHUDRefresh() {
    if (auto pl = PlayLayer::get()) {
        static_cast<MyPlayLayer*>(pl)->recalculateAndRefreshHUD();
    }
}

void triggerVisualRefresh() {
    if (auto pl = PlayLayer::get()) {
        static_cast<MyPlayLayer*>(pl)->refreshAllVisuals();
    }
}

// 导出当前物理帧号供 CCDirectorHook 调用
int getCurrentPhysicsFrame() {
    if (auto pl = PlayLayer::get()) {
        return static_cast<MyPlayLayer*>(pl)->m_fields->m_currentFrame;
    }
    return 0;
}

void addFrameInputAtCurrentFrame() {
    if (!g_modEnabled) return;
    if (auto pl = PlayLayer::get()) {
        static_cast<MyPlayLayer*>(pl)->onTimelineAddFrame(nullptr);
    }
}