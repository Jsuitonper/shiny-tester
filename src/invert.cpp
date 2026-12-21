#include <Geode/Geode.hpp>
#include <Geode/modify/GJEffectManager.hpp>
#include <Geode/modify/GameLevelOptionsLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

constexpr int TOGGLE_ID = 7301;

// ---------------------------------------------------------------- Réglage par niveau

static std::string keyFor(GJGameLevel* level) {
    int id = level->m_levelID.value();
    return id > 0 ? fmt::format("invert/{}", id) : fmt::format("invert/local/{}", std::string(level->m_levelName));
}

static bool isInverted(GJGameLevel* level) {
    return level && Mod::get()->getSavedValue<bool>(keyFor(level), false);
}

// ---------------------------------------------------------------- Couleurs

// Inverse la luminosité en gardant la teinte : le noir devient clair, le blanc devient noir.
// Le réglage "brightness" assombrit les gris pour éviter l'effet flashbang ;
// les couleurs vives gardent leur luminosité inversée.
static ccColor3B invert(ccColor3B color) {
    float cap = static_cast<float>(Mod::get()->getSettingValue<double>("invert-brightness"));
    float high = std::max({ color.r, color.g, color.b });
    float low = std::min({ color.r, color.g, color.b });
    float lightness = (high + low) / 2.f;
    float chroma = high - low;

    float grayness = 1.f - chroma / 255.f;  // 1 pour un gris, 0 pour une couleur pure
    float target = (255.f - lightness) * (1.f - (1.f - cap) * grayness);

    // La teinte reste la même ; la saturation baisse seulement si elle ne tient plus.
    float room = std::min(target, 255.f - target);
    float scale = chroma > 0.f ? std::min(1.f, room / (chroma / 2.f)) : 1.f;
    auto apply = [&](GLubyte value) {
        float result = target + (value - lightness) * scale;
        return static_cast<GLubyte>(std::clamp(std::lround(result), 0l, 255l));
    };
    return { apply(color.r), apply(color.g), apply(color.b) };
}

// Canal du fond du niveau
constexpr int BACKGROUND_CHANNEL = 1000;

// Pour le fond, seuls les gris restent intacts : plus une couleur est vive, plus elle
// est inversée. Un fond noir reste noir, un fond bleu nuit devient bleu clair.
static ccColor3B invertForChannel(ccColor3B color, int colorID) {
    auto inverted = invert(color);
    if (colorID != BACKGROUND_CHANNEL) return inverted;
    float high = std::max({ color.r, color.g, color.b });
    float low = std::min({ color.r, color.g, color.b });
    float colorfulness = (high - low) / 255.f;
    auto mix = [colorfulness](GLubyte from, GLubyte to) {
        return static_cast<GLubyte>(std::lround(from + (to - from) * colorfulness));
    };
    return { mix(color.r, inverted.r), mix(color.g, inverted.g), mix(color.b, inverted.b) };
}

// Même condition que Shiny Hunting : il affiche ce node pendant une tentative shiny.
static bool shouldInvert(PlayLayer* layer) {
    if (!layer || !isInverted(layer->m_level)) return false;
    auto effect = layer->getChildByID("ziegenhainy.shiny-hunting/shiny-effect");
    return effect && effect->isVisible();
}

// Shiny Hunting change la teinte aux deux mêmes endroits. Les deux effets se cumulent
// dans n'importe quel ordre : changer la teinte ne change ni le max ni le min.
class $modify(InvertPlayLayer, PlayLayer) {
    void updateColor(
        ccColor3B& color, float fadeTime, int colorID, bool blending, float opacity, ccHSVValue& copyHSV,
        int colorIDToCopy, bool copyOpacity, EffectGameObject* callerObject, int unk1, int unk2
    ) {
        // Une couleur en "blending" s'ajoute à ce qu'il y a derrière : noir = invisible.
        // L'inverser transformerait chaque lueur éteinte en flash blanc.
        if (!blending && shouldInvert(this)) {
            auto inverted = invertForChannel(color, colorID);
            PlayLayer::updateColor(inverted, fadeTime, colorID, blending, opacity, copyHSV, colorIDToCopy, copyOpacity, callerObject, unk1, unk2);
            return;
        }
        PlayLayer::updateColor(color, fadeTime, colorID, blending, opacity, copyHSV, colorIDToCopy, copyOpacity, callerObject, unk1, unk2);
    }
};

class $modify(InvertEffectManager, GJEffectManager) {
    PulseEffectAction* runPulseEffect(
        int targetID, bool targetGroup, float fadeInDuration, float holdDuration, float fadeOutDuration,
        PulseEffectType effectType, ccColor3B targetColor, ccHSVValue targetHSV, int copyID, bool mainOnly,
        bool detailOnly, bool exclusive, bool legacyHSV, int uniqueID, int controlID
    ) {
        bool additive = false;
        if (!targetGroup) {
            if (auto action = this->getColorAction(targetID)) additive = action->m_blending;
        }
        if (!additive && shouldInvert(PlayLayer::get())) {
            targetColor = targetGroup ? invert(targetColor) : invertForChannel(targetColor, targetID);
        }
        return GJEffectManager::runPulseEffect(
            targetID, targetGroup, fadeInDuration, holdDuration, fadeOutDuration, effectType, targetColor,
            targetHSV, copyID, mainOnly, detailOnly, exclusive, legacyHSV, uniqueID, controlID
        );
    }
};

// ---------------------------------------------------------------- Case dans les options du niveau

class $modify(InvertOptionsLayer, GameLevelOptionsLayer) {
    void setupOptions() {
        GameLevelOptionsLayer::setupOptions();
        this->addToggle(
            "Shiny: invert B&W", TOGGLE_ID, isInverted(m_level),
            "During shiny attempts of this level (real or tested), black and white are swapped. "
            "Colors keep their hue, like the shiny color shift."
        );
        // La case passe par notre propre fonction : le circuit normal des options
        // du jeu ne voit jamais ce clic, donc il ne peut toucher à aucune autre option.
        if (auto toggler = this->getToggleButton(TOGGLE_ID)) {
            for (auto button : { toggler->m_onButton, toggler->m_offButton }) {
                if (button) button->setTarget(this, menu_selector(InvertOptionsLayer::onInvertToggle));
            }
        }
    }

    void onInvertToggle(CCObject*) {
        bool inverted = !isInverted(m_level);
        Mod::get()->setSavedValue(keyFor(m_level), inverted);
        // Le jeu ne passe plus par son circuit habituel, qui s'occupait aussi de cocher
        // la case : on la remet dans le bon état une fois le clic entièrement traité.
        if (auto toggler = this->getToggleButton(TOGGLE_ID)) {
            Ref<CCMenuItemToggler> ref = toggler;
            queueInMainThread([ref, inverted] { ref->toggle(inverted); });
        }
    }

    void didToggle(int tag) {
        if (tag == TOGGLE_ID) return;
        GameLevelOptionsLayer::didToggle(tag);
    }
};
