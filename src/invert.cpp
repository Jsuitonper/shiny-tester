#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

// Inverse la luminosité de l'image en gardant chaque teinte : le noir devient blanc,
// le gris foncé devient gris clair, et une couleur pure (rouge, bleu...) ne change pas.
// Décaler les trois canaux de (1 - max - min) donne exactement ce résultat.
static constexpr auto VERTEX_SHADER = R"(
attribute vec4 a_position;
attribute vec2 a_texCoord;
varying vec2 v_texCoord;
void main() {
    gl_Position = a_position;
    v_texCoord = a_texCoord;
}
)";

static constexpr auto FRAGMENT_SHADER = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_texCoord;
uniform sampler2D CC_Texture0;
void main() {
    vec3 color = texture2D(CC_Texture0, v_texCoord).rgb;
    float high = max(color.r, max(color.g, color.b));
    float low = min(color.r, min(color.g, color.b));
    gl_FragColor = vec4(color + (1.0 - high - low), 1.0);
}
)";

static CCGLProgram* getProgram() {
    static Ref<CCGLProgram> program;
    if (!program) {
        auto created = new CCGLProgram();
        if (!created->initWithVertexShaderByteArray(VERTEX_SHADER, FRAGMENT_SHADER)) {
            created->release();
            return nullptr;
        }
        created->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
        created->addAttribute(kCCAttributeNameTexCoord, kCCVertexAttrib_TexCoords);
        if (!created->link()) {
            created->release();
            return nullptr;
        }
        created->updateUniforms();
        program = created;
        created->release();
    }
    return program;
}

// Copie ce qui vient d'être dessiné, puis le redessine avec le shader.
// Marche aussi bien pour l'écran que pour un rendu vidéo en 4K.
static void invertWhatWasDrawn() {
    static GLuint texture = 0;
    static GLint textureWidth = 0, textureHeight = 0;

    auto program = getProgram();
    if (!program) return;

    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    if (viewport[2] <= 0 || viewport[3] <= 0) return;

    if (!texture || !glIsTexture(texture)) {
        glGenTextures(1, &texture);
        textureWidth = textureHeight = 0;
    }
    ccGLBindTexture2D(texture);
    if (textureWidth != viewport[2] || textureHeight != viewport[3]) {
        textureWidth = viewport[2];
        textureHeight = viewport[3];
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, textureWidth, textureHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], textureWidth, textureHeight);

    static GLfloat const positions[] = { -1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f };
    static GLfloat const texCoords[] = { 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 1.f, 1.f };

    program->use();
    ccGLBindVAO(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    ccGLBlendFunc(GL_ONE, GL_ZERO);
    ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position | kCCVertexAttribFlag_TexCoords);
    glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, positions);
    glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, 0, texCoords);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    CC_INCREMENT_GL_DRAWS(1);
}

// PlayLayer ne redéfinit pas visit() : c'est GJBaseGameLayer qui dessine le niveau.
class $modify(InvertGameLayer, GJBaseGameLayer) {
    void visit() {
        GJBaseGameLayer::visit();
        auto play = PlayLayer::get();
        if (static_cast<GJBaseGameLayer*>(play) != this || !this->isVisible()) return;
        if (!Mod::get()->getSettingValue<bool>("invert-black-white")) return;

        // Shiny Hunting affiche ce node pendant une tentative shiny (vraie ou testée).
        auto effect = play->getChildByID("ziegenhainy.shiny-hunting/shiny-effect");
        if (!effect || !effect->isVisible()) return;
        invertWhatWasDrawn();
    }
};
