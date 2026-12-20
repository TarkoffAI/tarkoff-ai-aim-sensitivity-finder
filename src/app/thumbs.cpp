// Posed scenes for the mini-game thumbnails (rendered with the real arena renderer by
// --qa-thumb <game>, captured, cropped and embedded). Not used during normal play.
#include <memory>

#include "../core/scenario.hpp"
#include "../core/training.hpp"

namespace tal {

namespace {

void humanoid(std::vector<Target>& out, double yaw, double headP, double headR, double bodyW, double bodyH, int team, bool onHead = false) {
    Target torso, legs, head;
    torso.style = legs.style = TargetStyle::Body;
    torso.part = 1; legs.part = 2; head.part = 3;
    torso.team = legs.team = head.team = team;
    torso.yaw = legs.yaw = head.yaw = yaw;
    double neck = headP - headR * 1.1;
    torso.halfW = bodyW * 0.78; torso.halfH = 0.17 * bodyH; torso.pitch = neck - torso.halfH; torso.radius = torso.halfW;
    legs.halfW = bodyW * 0.5; legs.halfH = 0.22 * bodyH; legs.pitch = torso.pitch - torso.halfH - legs.halfH; legs.radius = legs.halfW;
    head.pitch = headP; head.radius = headR;
    head.style = onHead ? TargetStyle::OnTarget : TargetStyle::Normal;
    out.push_back(torso); out.push_back(legs); out.push_back(head);
}
Target orb(double y, double p, double r, TargetStyle st = TargetStyle::Normal, int label = 0) {
    Target t;
    t.yaw = y; t.pitch = p; t.radius = r; t.style = st; t.label = label;
    return t;
}
Target cover(double y, double p, double hw, double hh) {
    Target t;
    t.style = TargetStyle::Cover; t.yaw = y; t.pitch = p; t.halfW = hw; t.halfH = hh;
    return t;
}

class Thumb : public Scenario {
    int g_;
    bool scope_ = false;
    double fov_ = 0;

public:
    explicit Thumb(int game) : g_(game) { info_ = &scenarioInfo(gameInfo(game).engine); }
    double fovOverride(double) const override { return fov_; }
    bool scopeOverlay() const override { return scope_; }
    std::string hud() const override { return ""; }

protected:
    void onUpdate(double) override {}
    void onBegin() override {
        auto& T = targets_;
        T.clear();
        switch (g_) {
            case 0:  // smooth tracking: target on the crosshair, its path behind it
                for (int i = 1; i <= 7; i++) T.push_back(orb(-i * 2.2, std::sin(i * 0.5) * 1.5, 0.35, TargetStyle::Dim));
                T.push_back(orb(0, 0, 1.6, TargetStyle::OnTarget));
                break;
            case 1:  // precision clicking (ADS)
                fov_ = 50;
                T.push_back(orb(2.0, 0.8, 0.7)); T.push_back(orb(-5, -2, 0.7)); T.push_back(orb(6, 3.5, 0.7));
                break;
            case 2:  // moving orbs
                T.push_back(orb(4, 2, 2.0)); T.push_back(orb(-7, 4, 1.6)); T.push_back(orb(10, -3, 1.3)); T.push_back(orb(-3, -5, 1.8)); T.push_back(orb(-12, -1, 1.2));
                break;
            case 3:  // micro-adjustment
                T.push_back(orb(1.2, 0.6, 0.45)); T.push_back(orb(-2.5, 1.5, 0.45, TargetStyle::Dim)); T.push_back(orb(2.8, -2.0, 0.45, TargetStyle::Dim));
                break;
            case 4:  // target switching: numbered order
                T.push_back(orb(-8, 3, 1.5, TargetStyle::Next, 1)); T.push_back(orb(-2, -3, 1.5, TargetStyle::Normal, 2));
                T.push_back(orb(5, 4, 1.5, TargetStyle::Normal, 3)); T.push_back(orb(10, -2, 1.5, TargetStyle::Normal, 4)); T.push_back(orb(2, 8, 1.5, TargetStyle::Normal, 5));
                break;
            case 5:  // reaction grid
                for (int r = 0; r < 3; r++)
                    for (int c = 0; c < 4; c++) T.push_back(orb(-10.5 + c * 7, 6 - r * 6, 1.6, (r == 1 && c == 2) ? TargetStyle::Normal : TargetStyle::Dim));
                break;
            case 6:  // cursor control: stop dead on a tiny target
                T.push_back(orb(0, 0, 0.6, TargetStyle::Anchor));
                T.push_back(orb(6, 3, 0.6, TargetStyle::Dim));
                break;
            case 7:  // speed and accuracy: three at once
                T.push_back(orb(-6, 2, 1.4)); T.push_back(orb(3, 5, 1.4)); T.push_back(orb(8, -3, 1.4));
                break;
            case 8:  // endurance: precision + tracking
                T.push_back(orb(0, 0, 1.4, TargetStyle::OnTarget)); T.push_back(orb(-7, 3, 0.8)); T.push_back(orb(7, -2, 0.8));
                break;
            case 9:  // mixed
                T.push_back(orb(-7, 3, 1.4, TargetStyle::Next, 1)); T.push_back(orb(-1, -4, 1.4, TargetStyle::Normal, 2));
                T.push_back(orb(6, 2, 1.5, TargetStyle::OnTarget)); T.push_back(orb(11, 6, 0.7));
                break;
            case 10: {  // jiggle peek: helmet coming out from the pillar edge
                T.push_back(cover(-9, 3, 5, 14));
                T.push_back(cover(10, 3, 4, 14));
                Target h = orb(-3.2, 4.5, 1.25);
                h.part = 3;
                T.push_back(h);
                break;
            }
            case 11: humanoid(T, 0.4, 0.0, 1.25, 3.0, 23, 0, true); break;  // headshot strafe, crosshair on the head
            case 12: fov_ = 50; humanoid(T, 0.3, 0.0, 0.75, 1.8, 14, 0, true); break;
            case 13:  // corner clear: wall on the right, enemy just past the edge
                T.push_back(cover(13, 3, 12, 16));
                humanoid(T, -2.5, 2.0, 1.4, 3.3, 26, 0);
                break;
            case 14:  // sound awareness: enemy off to the side
                humanoid(T, 9, 1.0, 1.0, 2.4, 18, 0);
                break;
            case 15:  // long range: scope
                fov_ = 55.0 / 6.0;
                scope_ = true;
                humanoid(T, 0.0, 0.25, 0.09, 0.22, 1.7, 0);
                break;
            case 16:  // recoil: chest with the spray group on it
                fov_ = 50;
                humanoid(T, 0, 3.0, 0.75, 1.9, 15, 0);
                for (int i = 0; i < 14; i++) T.push_back(orb(std::sin(i * 1.7) * 0.6, -1.2 + std::cos(i * 2.3) * 0.7 + i * 0.03, 0.12, TargetStyle::Next));
                break;
            case 17:  // shoot / don't shoot: hostile and friendly side by side
                humanoid(T, -4, 1.5, 1.2, 2.9, 22, 0, true);
                humanoid(T, 5, 1.0, 1.2, 2.9, 22, 1);
                break;
            case 18:  // hip -> ADS: aimed in on a mid-range enemy
                fov_ = 48;
                humanoid(T, 0.2, 0.0, 0.7, 1.7, 13, 0, true);
                break;
            default:  // pushing corner clear: wall, enemy, depth
                T.push_back(cover(-14, 3, 11, 16));
                T.push_back(cover(15, 3, 6, 16));
                humanoid(T, 2.5, 2.0, 1.1, 2.6, 20, 0);
                break;
        }
    }
};

}  // namespace

std::unique_ptr<Scenario> makeThumbScenario(int game) { return std::make_unique<Thumb>(game); }

}  // namespace tal

// ---------------------------------------------------------------- embedded thumbnails -> GL textures
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../../third_party/stb/stb_image.h"
#include "gl.hpp"
#include "thumbs_data.inc"

namespace tal {
unsigned loadThumbTexture(int game, int& w, int& h) {
    if (game < 0 || game >= 20) return 0;
    int n = 0;
    unsigned char* px = stbi_load_from_memory(thumbs::data[game], (int)thumbs::size[game], &w, &h, &n, 4);
    if (!px) return 0;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    return tex;
}
}  // namespace tal
