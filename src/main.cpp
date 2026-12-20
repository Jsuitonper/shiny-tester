#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelPage.hpp>

using namespace geode::prelude;

// Flag lu par Shiny Hunting dans PlayLayer::init : il affiche le shiny
// en mode "replay", qui n'enregistre jamais de capture.
constexpr auto REPLAY_FLAG = "ziegenhainy.shiny-hunting/shiny-replay";
constexpr auto TEST_ICON = "ziegenhainy.shiny-hunting/shiny_play.png";

static CCMenuItemSpriteExtra* createTestButton(std::function<void()> callback) {
    // Bleu, pour le distinguer du bouton vert de Shiny Hunting
    auto sprite = CircleButtonSprite::createWithSpriteFrameName(
        TEST_ICON, 1.f, CircleBaseColor::Blue, CircleBaseSize::Small
    );
    if (!sprite) return nullptr;

    auto button = CCMenuItemExt::createSpriteExtra(
        sprite, [callback = std::move(callback)](CCMenuItemSpriteExtra*) { callback(); }
    );
    button->setID("test-shiny-button"_spr);
    return button;
}

// Page d'un niveau en ligne
class $modify(TesterLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;

        auto menu = this->getChildByID("left-side-menu");
        if (!menu) return true;

        if (auto button = createTestButton([this] { this->testShiny(); })) {
            menu->addChild(button);
            menu->updateLayout();
        }
        return true;
    }

    void testShiny() {
        m_level->setUserFlag(REPLAY_FLAG);
        LevelInfoLayer::onPlay(this);
    }

    // Le bouton Play normal annule un test resté en attente
    // (par exemple si un popup a été fermé avant le lancement).
    void onPlay(CCObject* sender) {
        if (sender != this) m_level->setUserFlag(REPLAY_FLAG, false);
        LevelInfoLayer::onPlay(sender);
    }
};

// Niveaux principaux (Stereo Madness, etc.)
class $modify(TesterLevelPage, LevelPage) {
    struct Fields {
        CCMenuItemSpriteExtra* m_testButton = nullptr;
    };

    bool init(GJGameLevel* level) {
        if (!LevelPage::init(level)) return false;

        if (auto button = createTestButton([this] { this->testShiny(); })) {
            m_levelMenu->addChild(button);
            button->setPosition(-190.f, 0.f); // symétrique du bouton de Shiny Hunting
            m_fields->m_testButton = button;
            this->updateTestButton();
        }
        return true;
    }

    void updateDynamicPage(GJGameLevel* level) {
        LevelPage::updateDynamicPage(level);
        this->updateTestButton();
    }

    void updateTestButton() {
        // Cette page est réutilisée au défilement ; "Coming Soon" a un ID négatif
        if (auto button = m_fields->m_testButton) {
            button->setVisible(m_level && m_level->m_levelID.value() > 0);
        }
    }

    void testShiny() {
        m_level->setUserFlag(REPLAY_FLAG);
        LevelPage::onPlay(this);
    }

    void onPlay(CCObject* sender) {
        if (sender != this && m_level) m_level->setUserFlag(REPLAY_FLAG, false);
        LevelPage::onPlay(sender);
    }
};
