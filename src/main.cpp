#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

namespace {

struct NoclipDeathRange {
    float startPct = 0.f;
    float endPct = 0.f;
    bool active = false;
};

struct SessionTracker {
    std::vector<NoclipDeathRange> deaths;
    bool inHazardWindow = false;
    int clearFrames = 0;
} g_tracker;

float getCurrentProgressPct(PlayLayer* pl) {
    if (!pl) return 0.f;
    if (pl->m_levelLength > 0.f && pl->m_player1) {
        float pct = (pl->m_player1->getPositionX() / pl->m_levelLength) * 100.f;
        return std::clamp(pct, 0.f, 100.f);
    }
    return std::clamp(pl->getCurrentPercent(), 0.f, 100.f);
}

void resetSession() {
    g_tracker.deaths.clear();
    g_tracker.inHazardWindow = false;
    g_tracker.clearFrames = 0;
}

} // namespace

class $modify(NoclipPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        resetSession();
        return PlayLayer::init(level, useReplay, dontCreateObjects);
    }

    void resetLevel() {
        g_tracker.inHazardWindow = false;
        g_tracker.clearFrames = 0;
        PlayLayer::resetLevel();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        float pct = getCurrentProgressPct(this);

        if (!this->m_levelEndAnimationStarted) {
            if (!g_tracker.inHazardWindow) {
                NoclipDeathRange range;
                range.startPct = pct;
                range.endPct = pct;
                range.active = true;
                g_tracker.deaths.push_back(range);
                g_tracker.inHazardWindow = true;
                g_tracker.clearFrames = 0;
            } else if (!g_tracker.deaths.empty()) {
                g_tracker.deaths.back().endPct = std::max(g_tracker.deaths.back().endPct, pct);
                g_tracker.clearFrames = 0;
            }
        }

        PlayLayer::destroyPlayer(player, object);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        if (g_tracker.inHazardWindow && !g_tracker.deaths.empty()) {
            float pct = getCurrentProgressPct(this);
            auto& current = g_tracker.deaths.back();
            current.endPct = std::max(current.endPct, pct);

            bool stillDead = (m_player1 && m_player1->m_isDead);
            if (!stillDead) {
                g_tracker.clearFrames++;
                if (g_tracker.clearFrames >= 4) {
                    current.active = false;
                    g_tracker.inHazardWindow = false;
                    g_tracker.clearFrames = 0;
                }
            } else {
                g_tracker.clearFrames = 0;
            }
        }
    }

    void onQuit() {
        resetSession();
        PlayLayer::onQuit();
    }
};

class $modify(NoclipDeathEndLevelLayer, EndLevelLayer) {
    void onOpenNoclipDeaths(CCObject*) {
        std::string body;
        if (g_tracker.deaths.empty()) {
            body = "No noclip deaths recorded this run!";
        } else {
            body = "Noclip Deaths (Start -> End):\n\n";
            for (size_t i = 0; i < g_tracker.deaths.size(); ++i) {
                const auto& d = g_tracker.deaths[i];
                body += fmt::format(
                    "#{}: {:.2f}% -> {:.2f}%\n",
                    i + 1,
                    d.startPct,
                    d.endPct
                );
            }
        }

        FLAlertLayer::create(
            "Noclip Deaths",
            body,
            "OK"
        )->show();
    }

    void customSetup() {
        EndLevelLayer::customSetup();

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto iconSpr = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png");
        if (!iconSpr) {
            iconSpr = CCSprite::createWithSpriteFrameName("edit_delBtn_001.png");
        }
        if (iconSpr) {
            iconSpr->setScale(0.75f);
        }

        auto btn = CCMenuItemSpriteExtra::create(
            iconSpr,
            this,
            menu_selector(NoclipDeathEndLevelLayer::onOpenNoclipDeaths)
        );
        btn->setID("noclip-deaths-btn"_spr);

        auto menu = CCMenu::create();
        menu->setID("noclip-deaths-menu"_spr);
        menu->setPosition({ 28.f, winSize.height - 28.f });
        menu->addChild(btn);

        this->addChild(menu, 20);
    }
};
