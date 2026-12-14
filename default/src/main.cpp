#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

// ============================================================================
// Global Mod State & Helpers
// ============================================================================

struct ModState {
    bool speedhackEnabled = false;
    float speedMultiplier = 1.0f; // 0.1x to 3.0x
    bool noclipEnabled = false;
    bool safeMode = true;         // ON by default
    bool showIndicator = true;    // ON by default

    bool hasActiveCheats() const {
        return speedhackEnabled || noclipEnabled;
    }

    bool shouldBlockProgression() const {
        return safeMode && hasActiveCheats();
    }
};

static ModState g_state;

static constexpr float kMinSpeed = 0.1f;
static constexpr float kMaxSpeed = 3.0f;

static void applySpeedhack() {
    float scale = g_state.speedhackEnabled ? g_state.speedMultiplier : 1.0f;
    CCDirector::sharedDirector()->getScheduler()->setTimeScale(scale);
}

// ============================================================================
// PlayLayer Hooks: Noclip, Safe Mode & Cheat Indicator Dot
// ============================================================================

class $modify(MyPlayLayer, PlayLayer) {
    struct Fields {
        CCDrawNode* indicatorDot = nullptr;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) {
            return false;
        }

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        auto dot = CCDrawNode::create();
        dot->setPosition({ 14.f, winSize.height - 14.f });
        dot->setZOrder(1000);
        dot->setID("cheat-indicator-dot"_spr);
        this->addChild(dot);

        m_fields->indicatorDot = dot;
        this->updateIndicator();

        return true;
    }

    void updateIndicator() {
        auto dot = m_fields->indicatorDot;
        if (!dot) return;

        dot->clear();
        dot->setVisible(g_state.showIndicator);
        if (!g_state.showIndicator) return;

        ccColor4F color;
        if (!g_state.safeMode) {
            // Red: Safe Mode is OFF
            color = { 1.0f, 0.2f, 0.2f, 0.95f };
        } else if (g_state.hasActiveCheats()) {
            // Yellow: Speedhack or Noclip is ON with Safe Mode ON
            color = { 1.0f, 0.85f, 0.15f, 0.95f };
        } else {
            // Green: Safe Mode is ON and no cheats are active
            color = { 0.2f, 0.9f, 0.3f, 0.95f };
        }

        dot->drawDot({ 0.f, 0.f }, 5.5f, { 0.f, 0.f, 0.f, 0.55f });
        dot->drawDot({ 0.f, 0.f }, 4.5f, color);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // Skip death when Noclip is ON, except for GD's anticheat spike check
        if (g_state.noclipEnabled && object != m_anticheatSpike) {
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        if (g_state.shouldBlockProgression()) {
            return;
        }
        PlayLayer::levelComplete();
    }

    void showNewBest(
        bool newReward,
        int orbs,
        int diamonds,
        bool demonKey,
        bool noRetry,
        bool noTitle
    ) {
        if (g_state.shouldBlockProgression()) {
            return;
        }
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);
    }
};

static void refreshPlayLayerIndicator() {
    if (auto pl = PlayLayer::get()) {
        static_cast<MyPlayLayer*>(pl)->updateIndicator();
    }
}

// ============================================================================
// Mod Menu Popup (geode::Popup)
// ============================================================================

class ModMenuPopup : public geode::Popup {
protected:
    CCMenuItemToggler* m_speedhackToggle = nullptr;
    CCMenuItemToggler* m_noclipToggle = nullptr;
    CCMenuItemToggler* m_safeModeToggle = nullptr;
    CCMenuItemToggler* m_indicatorToggle = nullptr;
    Slider* m_speedSlider = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;

    static float speedToSliderValue(float speed) {
        return std::clamp((speed - kMinSpeed) / (kMaxSpeed - kMinSpeed), 0.0f, 1.0f);
    }

    static float sliderValueToSpeed(float norm) {
        float raw = kMinSpeed + std::clamp(norm, 0.0f, 1.0f) * (kMaxSpeed - kMinSpeed);
        return std::round(raw * 100.0f) / 100.0f;
    }

    void updateSpeedLabel() {
        if (m_speedLabel) {
            m_speedLabel->setString(fmt::format("{:.2f}x", g_state.speedMultiplier).c_str());
        }
    }

    bool init() override {
        if (!Popup::init(380.f, 255.f)) {
            return false;
        }

        this->setTitle("GDPS Mod Menu");

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        menu->setContentSize(m_size);
        m_mainLayer->addChild(menu);

        // --- Row 1: Speedhack Toggle + Speed Value + Reset Button ---
        m_speedhackToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(ModMenuPopup::onToggleSpeedhack),
            0.75f
        );
        m_speedhackToggle->setPosition({ 38.f, 185.f });
        m_speedhackToggle->toggle(g_state.speedhackEnabled);
        menu->addChild(m_speedhackToggle);

        auto speedTitle = CCLabelBMFont::create("Speedhack", "bigFont.fnt");
        speedTitle->setScale(0.5f);
        speedTitle->setAnchorPoint({ 0.f, 0.5f });
        speedTitle->setPosition({ 58.f, 185.f });
        m_mainLayer->addChild(speedTitle);

        m_speedLabel = CCLabelBMFont::create("", "goldFont.fnt");
        m_speedLabel->setScale(0.6f);
        m_speedLabel->setPosition({ 215.f, 185.f });
        m_mainLayer->addChild(m_speedLabel);
        this->updateSpeedLabel();

        auto resetSpr = ButtonSprite::create("Reset (1.0x)", "goldFont.fnt", "GJ_button_04.png", 0.7f);
        resetSpr->setScale(0.55f);
        auto resetBtn = CCMenuItemSpriteExtra::create(
            resetSpr,
            this,
            menu_selector(ModMenuPopup::onResetSpeed)
        );
        resetBtn->setPosition({ 312.f, 185.f });
        menu->addChild(resetBtn);

        // --- Row 2: Speedhack Slider (0.1x - 3.0x) ---
        auto minLabel = CCLabelBMFont::create("0.1x", "chatFont.fnt");
        minLabel->setScale(0.65f);
        minLabel->setPosition({ 74.f, 148.f });
        m_mainLayer->addChild(minLabel);

        m_speedSlider = Slider::create(this, menu_selector(ModMenuPopup::onSpeedSlider));
        m_speedSlider->setPosition({ 190.f, 148.f });
        m_speedSlider->setScale(0.8f);
        m_speedSlider->setValue(speedToSliderValue(g_state.speedMultiplier));
        m_speedSlider->updateBar();
        m_mainLayer->addChild(m_speedSlider);

        auto maxLabel = CCLabelBMFont::create("3.0x", "chatFont.fnt");
        maxLabel->setScale(0.65f);
        maxLabel->setPosition({ 306.f, 148.f });
        m_mainLayer->addChild(maxLabel);

        // --- Row 3: Noclip Toggle ---
        m_noclipToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(ModMenuPopup::onToggleNoclip),
            0.75f
        );
        m_noclipToggle->setPosition({ 38.f, 105.f });
        m_noclipToggle->toggle(g_state.noclipEnabled);
        menu->addChild(m_noclipToggle);

        auto noclipTitle = CCLabelBMFont::create("Noclip", "bigFont.fnt");
        noclipTitle->setScale(0.5f);
        noclipTitle->setAnchorPoint({ 0.f, 0.5f });
        noclipTitle->setPosition({ 58.f, 105.f });
        m_mainLayer->addChild(noclipTitle);

        auto noclipDesc = CCLabelBMFont::create("Prevents death (keeps anticheat check)", "chatFont.fnt");
        noclipDesc->setScale(0.58f);
        noclipDesc->setColor({ 200, 200, 200 });
        noclipDesc->setAnchorPoint({ 0.f, 0.5f });
        noclipDesc->setPosition({ 135.f, 105.f });
        m_mainLayer->addChild(noclipDesc);

        // --- Row 4: Safe Mode Toggle ---
        m_safeModeToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(ModMenuPopup::onToggleSafeMode),
            0.75f
        );
        m_safeModeToggle->setPosition({ 38.f, 68.f });
        m_safeModeToggle->toggle(g_state.safeMode);
        menu->addChild(m_safeModeToggle);

        auto safeTitle = CCLabelBMFont::create("Safe Mode", "bigFont.fnt");
        safeTitle->setScale(0.5f);
        safeTitle->setAnchorPoint({ 0.f, 0.5f });
        safeTitle->setPosition({ 58.f, 68.f });
        m_mainLayer->addChild(safeTitle);

        auto safeDesc = CCLabelBMFont::create("Blocks saving cheated stats/completions", "chatFont.fnt");
        safeDesc->setScale(0.58f);
        safeDesc->setColor({ 200, 200, 200 });
        safeDesc->setAnchorPoint({ 0.f, 0.5f });
        safeDesc->setPosition({ 158.f, 68.f });
        m_mainLayer->addChild(safeDesc);

        // --- Row 5: Cheat Indicator Toggle ---
        m_indicatorToggle = CCMenuItemToggler::createWithStandardSprites(
            this,
            menu_selector(ModMenuPopup::onToggleIndicator),
            0.75f
        );
        m_indicatorToggle->setPosition({ 38.f, 32.f });
        m_indicatorToggle->toggle(g_state.showIndicator);
        menu->addChild(m_indicatorToggle);

        auto indicatorTitle = CCLabelBMFont::create("Cheat Indicator Dot", "bigFont.fnt");
        indicatorTitle->setScale(0.45f);
        indicatorTitle->setAnchorPoint({ 0.f, 0.5f });
        indicatorTitle->setPosition({ 58.f, 32.f });
        m_mainLayer->addChild(indicatorTitle);

        auto indicatorDesc = CCLabelBMFont::create("Top-left status dot", "chatFont.fnt");
        indicatorDesc->setScale(0.58f);
        indicatorDesc->setColor({ 200, 200, 200 });
        indicatorDesc->setAnchorPoint({ 0.f, 0.5f });
        indicatorDesc->setPosition({ 230.f, 32.f });
        m_mainLayer->addChild(indicatorDesc);

        return true;
    }

    void onToggleSpeedhack(CCObject*) {
        g_state.speedhackEnabled = !g_state.speedhackEnabled;
        applySpeedhack();
        refreshPlayLayerIndicator();
    }

    void onSpeedSlider(CCObject*) {
        if (!m_speedSlider) return;
        float norm = m_speedSlider->getThumb()->getValue();
        g_state.speedMultiplier = sliderValueToSpeed(norm);
        this->updateSpeedLabel();
        if (g_state.speedhackEnabled) {
            applySpeedhack();
        }
    }

    void onResetSpeed(CCObject*) {
        g_state.speedMultiplier = 1.0f;
        if (m_speedSlider) {
            m_speedSlider->setValue(speedToSliderValue(g_state.speedMultiplier));
            m_speedSlider->updateBar();
        }
        this->updateSpeedLabel();
        if (g_state.speedhackEnabled) {
            applySpeedhack();
        }
    }

    void onToggleNoclip(CCObject*) {
        g_state.noclipEnabled = !g_state.noclipEnabled;
        refreshPlayLayerIndicator();
    }

    void onToggleSafeMode(CCObject*) {
        // Turning Safe Mode ON requires no confirmation
        if (!g_state.safeMode) {
            g_state.safeMode = true;
            refreshPlayLayerIndicator();
            return;
        }

        // Turning Safe Mode OFF: keep it visually ON until the user confirms
        geode::queueInMainThread([toggler = Ref(m_safeModeToggle)] {
            if (toggler) {
                toggler->toggle(g_state.safeMode);
            }
        });

        geode::createQuickPopup(
            "Disable Safe Mode?",
            "Turning off Safe Mode allows cheated completions to save. Continue?",
            "Cancel",
            "Disable",
            [toggler = Ref(m_safeModeToggle)](auto, bool confirmed) {
                if (confirmed) {
                    g_state.safeMode = false;
                }
                if (toggler) {
                    toggler->toggle(g_state.safeMode);
                }
                refreshPlayLayerIndicator();
            }
        );
    }

    void onToggleIndicator(CCObject*) {
        g_state.showIndicator = !g_state.showIndicator;
        refreshPlayLayerIndicator();
    }

public:
    static ModMenuPopup* create() {
        auto ret = new ModMenuPopup();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

// ============================================================================
// MenuLayer & PauseLayer Hooks
// ============================================================================

class $modify(MyMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        auto btnSpr = ButtonSprite::create("Mod");
        btnSpr->setScale(0.75f);

        auto modBtn = CCMenuItemSpriteExtra::create(
            btnSpr,
            this,
            menu_selector(MyMenuLayer::onOpenModMenu)
        );
        modBtn->setID("mod-menu-btn"_spr);

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            bottomMenu->addChild(modBtn);
            bottomMenu->updateLayout();
        } else {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto fallbackMenu = CCMenu::create();
            fallbackMenu->setPosition({ winSize.width - 42.f, 28.f });
            fallbackMenu->addChild(modBtn);
            this->addChild(fallbackMenu);
        }

        return true;
    }

    void onOpenModMenu(CCObject*) {
        ModMenuPopup::create()->show();
    }
};

class $modify(MyPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto btnSpr = ButtonSprite::create("Mod");
        btnSpr->setScale(0.75f);

        auto modBtn = CCMenuItemSpriteExtra::create(
            btnSpr,
            this,
            menu_selector(MyPauseLayer::onOpenModMenu)
        );
        modBtn->setID("mod-menu-btn"_spr);

        if (auto rightMenu = this->getChildByID("right-button-menu")) {
            rightMenu->addChild(modBtn);
            rightMenu->updateLayout();
        } else {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto fallbackMenu = CCMenu::create();
            fallbackMenu->setPosition({ winSize.width - 42.f, 32.f });
            fallbackMenu->addChild(modBtn);
            this->addChild(fallbackMenu);
        }
    }

    void onOpenModMenu(CCObject*) {
        ModMenuPopup::create()->show();
    }
};
