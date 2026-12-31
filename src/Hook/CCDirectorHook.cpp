#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/loader/SettingV3.hpp>
#include "../Data/State.hpp"
#include "../Common.hpp"
#include "../UI/AddFramePopup.hpp"
#include "../UI/FrameActionPopup.hpp"
#include "../UI/SettingsPopup.hpp"
#include "../UI/FrameCustomPopup.hpp"
#include "../UI/LabelDetailPopup.hpp"

using namespace geode::prelude;

int getCurrentPhysicsFrame();
void addFrameInputAtCurrentFrame();

static bool isAnyTextInputFocused(CCNode* root) {
    if (!root) return false;

    if (auto textInput = typeinfo_cast<CCTextInputNode*>(root)) {
        if (textInput->m_selected) {
            return true;
        }
    }

    if (auto children = root->getChildren()) {
        for (int i = 0; i < children->count(); i++) {
            auto child = static_cast<CCNode*>(children->objectAtIndex(i));
            if (isAnyTextInputFocused(child)) {
                return true;
            }
        }
    }
    return false;
}

static void toggleModPopups(CCScene* scene) {
    if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) return;
    if (isAnyTextInputFocused(scene)) return;

    bool closedAny = false;
    if (auto children = scene->getChildren()) {
        for (int i = children->count() - 1; i >= 0; i--) {
            auto child = static_cast<CCNode*>(children->objectAtIndex(i));

            if (auto settings = typeinfo_cast<SettingsPopup*>(child)) {
                settings->instantClose();
                closedAny = true;
            }
            else if (typeinfo_cast<AddFramePopup*>(child) ||
                typeinfo_cast<FrameActionPopup*>(child) ||
                typeinfo_cast<FrameCustomPopup*>(child) ||
                typeinfo_cast<LabelDetailPopup*>(child)||
                typeinfo_cast<geode::ColorPickPopup*>(child)) {
                child->removeFromParentAndCleanup(true);
                closedAny = true;
            }
        }
    }

    if (!closedAny) {
        if (auto popup = FrameActionPopup::create()) {
            popup->setID("FrameActionPopup"_spr);
            popup->showInstant();
        }
    }
}

$on_game(Loaded) {
    listenForKeybindSettingPresses("toggle-mod-popup", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        if (auto scene = CCDirector::sharedDirector()->getRunningScene()) {
            toggleModPopups(scene);
        }
        });

    listenForKeybindSettingPresses("add-frame-input", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto scene = CCDirector::sharedDirector()->getRunningScene();
        if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) return;
        if (isAnyTextInputFocused(scene)) return;
        addFrameInputAtCurrentFrame();
        });
}

class $modify(MyDirector, CCDirector) {
    void drawScene() {
        CCDirector::drawScene();

        auto scene = this->getRunningScene();
        if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) {
            return;
        }

        if (g_autoSaveEnabled) {
            int intervalSec = std::max(1, g_autoSaveInterval);
            auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration_cast<std::chrono::seconds>(now - g_lastAutoSaveTime).count() >= intervalSec) {
                g_lastAutoSaveTime = now;
                if (auto pl = PlayLayer::get(); pl && pl->m_level) {
                    doAutoSave(pl->m_level);
                }
            }
        }

        if (g_modEnabled) {
            if (auto playLayer = PlayLayer::get()) {
                if (!playLayer->m_isPaused && playLayer->m_player1 && !playLayer->m_player1->m_isDead) {
                    if (auto popup = typeinfo_cast<FrameActionPopup*>(scene->getChildByID("FrameActionPopup"_spr))) {
                        int currentFrame = getCurrentPhysicsFrame();
                        popup->doTrackingTick(currentFrame);
                    }
                }
            }
        }
    }
};