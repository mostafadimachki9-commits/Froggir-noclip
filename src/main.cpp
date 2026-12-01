#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

namespace {

struct NoclipDeathRange {
    float startPct = 0.f;
    float endPct = 0.f;
};

struct SessionTracker {
    std::vector<NoclipDeathRange> deaths;
    bool inDeathRange = false;
    int safeTicks = 0;
} g_tracker;

float getProgressPct(PlayLayer* pl) {
    if (!pl) return 0.f;
    if (pl->m_levelLength > 0.f && pl->m_player1) {
        float pct = (pl->m_player1->getPositionX() / pl->m_levelLength) * 100.f;
        return std::clamp(pct, 0.f, 100.f);
    }
    return std::clamp(pl->getCurrentPercent(), 0.f, 100.f);
}

void recordNoclipDeath(float pct) {
    if (!g_tracker.inDeathRange || g_tracker.deaths.empty()) {
        float startPct = pct;
        if (!g_tracker.deaths.empty()) {
            // Chain next death's start ("b", "c", "d"...) from previous death's end
            startPct = std::min(g_tracker.deaths.back().endPct, pct);
        }
        g_tracker.deaths.push_back(NoclipDeathRange{ startPct, std::max(startPct, pct) });
        g_tracker.inDeathRange = true;
    } else {
        g_tracker.deaths.back().endPct = std::max(g_tracker.deaths.back().endPct, pct);
    }
    g_tracker.safeTicks = 0;
}

void resetTracker() {
    g_tracker.deaths.clear();
    g_tracker.inDeathRange = false;
    g_tracker.safeTicks = 0;
}

class NoclipDeathsPopup : public Popup<> {
protected:
    bool setup() override {
        this->setTitle("Noclip Deaths");

        auto contentSize = m_mainLayer->getContentSize();
        float listW = contentSize.width - 44.f;
        float listH = contentSize.height - 86.f;
        float listX = 18.f;
        float listY = 18.f;

        std::string countStr = fmt::format("Total Deaths: {}", g_tracker.deaths.size());
        auto countLabel = CCLabelBMFont::create(countStr.c_str(), "bigFont.fnt");
        countLabel->setScale(0.4f);
        countLabel->setPosition({ contentSize.width * 0.5f, contentSize.height - 44.f });
        m_mainLayer->addChild(countLabel);

        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setColor({ 0, 0, 0 });
        bg->setOpacity(115);
        bg->setContentSize({ listW, listH });
        bg->setPosition({ listX + listW * 0.5f, listY + listH * 0.5f });
        m_mainLayer->addChild(bg, 0);

        if (g_tracker.deaths.empty()) {
            auto emptyLabel = CCLabelBMFont::create("No noclip deaths recorded!", "bigFont.fnt");
            emptyLabel->setScale(0.5f);
            emptyLabel->setPosition({ listX + listW * 0.5f, listY + listH * 0.5f });
            m_mainLayer->addChild(emptyLabel, 2);
            return true;
        }

        float rowH = 24.f;
        float padTop = 14.f;
        float padBottom = 14.f;
        float totalH = std::max(
            listH,
            padTop + padBottom + static_cast<float>(g_tracker.deaths.size()) * rowH
        );

        auto scroll = ScrollLayer::create({ listW, listH });
        scroll->setPosition({ listX, listY });
        scroll->m_contentLayer->setContentSize({ listW, totalH });

        for (size_t i = 0; i < g_tracker.deaths.size(); ++i) {
            const auto& d = g_tracker.deaths[i];
            std::string entryText = fmt::format(
                "#{}: {:.2f}% - {:.2f}%",
                i + 1,
                d.startPct,
                d.endPct
            );

            auto label = CCLabelBMFont::create(entryText.c_str(), "bigFont.fnt");
            label->setScale(0.42f);
            label->setAnchorPoint({ 0.f, 0.5f });

            float yPos = totalH - padTop - (static_cast<float>(i) + 0.5f) * rowH;
            label->setPosition({ 12.f, yPos });
            scroll->m_contentLayer->addChild(label);
        }

        scroll->moveToTop();
        m_mainLayer->addChild(scroll, 2);

        auto scrollbar = Scrollbar::create(scroll);
        scrollbar->setPosition({ listX + listW + 7.f, listY });
        m_mainLayer->addChild(scrollbar, 3);

        return true;
    }

public:
    static NoclipDeathsPopup* create() {
        auto ret = new NoclipDeathsPopup();
        if (ret->initAnchored(320.f, 220.f)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

} // namespace

class $modify(NoclipPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        resetTracker();
        return PlayLayer::init(level, dontCreateObjects);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (!this->m_levelEndAnimationStarted) {
            recordNoclipDeath(getProgressPct(this));
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void update(float dt) {
        PlayLayer::update(dt);

        if (this->m_levelEndAnimationStarted) return;

        bool p1Dead = (m_player1 && (m_player1->m_isDead || m_player1->m_isDying));
        bool p2Dead = (m_player2 && (m_player2->m_isDead || m_player2->m_isDying));

        if (p1Dead || p2Dead) {
            recordNoclipDeath(getProgressPct(this));
        } else if (g_tracker.inDeathRange) {
            g_tracker.safeTicks++;
            if (g_tracker.safeTicks >= 3) {
                g_tracker.inDeathRange = false;
                g_tracker.safeTicks = 0;
            }
        }
    }

    void onQuit() {
        resetTracker();
        PlayLayer::onQuit();
    }
};

class $modify(NoclipDeathEndLevelLayer, EndLevelLayer) {
    void onOpenNoclipDeaths(CCObject*) {
        NoclipDeathsPopup::create()->show();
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
