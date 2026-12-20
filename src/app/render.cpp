#include "render.hpp"

#include <cmath>
#include <cstring>

#include "../core/tarkov.hpp"
#include "gl.hpp"

namespace tal {

namespace {
constexpr double kTargetDist = 20.0;

struct M4 { float m[16]; };
M4 mul(const M4& a, const M4& b) {
    M4 r{};
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}
M4 perspective(double vfovDeg, double aspect, double n, double f) {
    double t = 1.0 / std::tan(degToRad(vfovDeg) * 0.5);
    M4 r{};
    r.m[0] = (float)(t / aspect);
    r.m[5] = (float)t;
    r.m[10] = (float)((f + n) / (n - f));
    r.m[11] = -1;
    r.m[14] = (float)(2 * f * n / (n - f));
    return r;
}
// camera at origin; yaw about +Y (positive = turn right), pitch about X (positive = up)
M4 viewMat(double yaw, double pitch) {
    double cy = std::cos(degToRad(yaw)), sy = std::sin(degToRad(yaw));
    double cp = std::cos(degToRad(pitch)), sp = std::sin(degToRad(pitch));
    // forward f, right r, up u
    double fx = cp * sy, fy = sp, fz = -cp * cy;
    double rx = cy, ry = 0, rz = sy;
    double ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;
    M4 v{};
    v.m[0] = (float)rx; v.m[4] = (float)ry; v.m[8] = (float)rz;
    v.m[1] = (float)ux; v.m[5] = (float)uy; v.m[9] = (float)uz;
    v.m[2] = (float)-fx; v.m[6] = (float)-fy; v.m[10] = (float)-fz;
    v.m[15] = 1;
    return v;
}
void dirOf(double yaw, double pitch, double& x, double& y, double& z) {
    double cp = std::cos(degToRad(pitch));
    x = cp * std::sin(degToRad(yaw));
    y = std::sin(degToRad(pitch));
    z = -cp * std::cos(degToRad(yaw));
}

unsigned compile(const char* vs, const char* fs, std::string& err) {
    auto sh = [&](GLenum type, const char* src) -> unsigned {
        unsigned s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof log, nullptr, log);
            err = std::string("Shader compile failed: ") + log;
        }
        return s;
    };
    unsigned v = sh(GL_VERTEX_SHADER, vs), f = sh(GL_FRAGMENT_SHADER, fs);
    unsigned p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        err = std::string("Shader link failed: ") + log;
        return 0;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

const char* kSphereVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uMvp; uniform mat4 uModel;
out vec3 vN; out vec3 vW;
void main(){ vN = mat3(uModel)*aPos; vec4 w = uModel*vec4(aPos,1.0); vW = w.xyz; gl_Position = uMvp*vec4(aPos,1.0); })";
const char* kSphereFS = R"(#version 330 core
in vec3 vN; in vec3 vW; uniform vec4 uColor; uniform vec3 uCam; uniform float uFlat; uniform float uRim; out vec4 o;
void main(){ vec3 n = normalize(vN); vec3 v = normalize(uCam - vW);
 if (uFlat > 0.5) { vec3 fn = normalize(cross(dFdx(vW), dFdy(vW))); float k = 0.55 + 0.45*abs(dot(fn, normalize(vec3(0.4,0.7,0.5))));
   float edge = uRim > 0.0 ? 1.0 : 0.92 + 0.08*sin(vW.y*3.0);
   float fr = pow(1.0-abs(dot(fn, normalize(uCam - vW))), 2.0);
   o = vec4(uColor.rgb*k*edge + uRim*fr*vec3(0.55,0.6,0.7) + uRim*0.05, 1.0); return; }
 vec3 l = normalize(vec3(0.35,0.8,0.45));
 float d = max(dot(n,l),0.0); float rim = pow(1.0-max(dot(n,v),0.0),2.5);
 float spec = pow(max(dot(reflect(-l,n),v),0.0),24.0);
 vec3 c = uColor.rgb*(0.38+0.62*d) + rim*0.35*uColor.rgb + spec*0.25 + uRim*rim*vec3(0.55,0.6,0.7);
 o = vec4(c, uColor.a); })";
const char* kLineVS = R"(#version 330 core
layout(location=0) in vec3 aPos; uniform mat4 uMvp; out float vD;
void main(){ gl_Position = uMvp*vec4(aPos,1.0); vD = length(aPos); })";
const char* kLineFS = R"(#version 330 core
uniform vec4 uColor; in float vD; out vec4 o;
void main(){ float fade = clamp(1.25 - vD/75.0, 0.25, 1.0); o = vec4(uColor.rgb, uColor.a*fade); })";
}  // namespace

bool ArenaRenderer::init(std::string& err) {
    prog_ = compile(kSphereVS, kSphereFS, err);
    lineProg_ = compile(kLineVS, kLineFS, err);
    if (!prog_ || !lineProg_) return false;
    uMvp_ = glGetUniformLocation(prog_, "uMvp");
    uModel_ = glGetUniformLocation(prog_, "uModel");
    uColor_ = glGetUniformLocation(prog_, "uColor");
    uCam_ = glGetUniformLocation(prog_, "uCam");
    uFlat_ = glGetUniformLocation(prog_, "uFlat");
    uRim_ = glGetUniformLocation(prog_, "uRim");
    uLineMvp_ = glGetUniformLocation(lineProg_, "uMvp");
    uLineColor_ = glGetUniformLocation(lineProg_, "uColor");

    // UV sphere
    const int SL = 32, ST = 20;
    std::vector<float> v;
    std::vector<unsigned> idx;
    for (int i = 0; i <= ST; i++) {
        double th = kPi * i / ST;
        for (int j = 0; j <= SL; j++) {
            double ph = 2 * kPi * j / SL;
            v.push_back((float)(std::sin(th) * std::cos(ph)));
            v.push_back((float)std::cos(th));
            v.push_back((float)(std::sin(th) * std::sin(ph)));
        }
    }
    for (int i = 0; i < ST; i++)
        for (int j = 0; j < SL; j++) {
            unsigned a = i * (SL + 1) + j, b = a + SL + 1;
            idx.insert(idx.end(), {a, b, a + 1, b, b + 1, a + 1});
        }
    sphereIdx_ = (int)idx.size();
    glGenVertexArrays(1, &sphereVao_);
    glBindVertexArray(sphereVao_);
    glGenBuffers(1, &sphereVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, sphereVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &sphereIbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sphereIbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(unsigned)), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);

    // arena: grid lines on the 6 faces of a box (gives strong motion cues for turning)
    std::vector<float> L;
    const float W = 48, Hf = -7, Hc = 33, step = 4;
    auto line = [&](float a, float b, float c, float d, float e, float f) { L.insert(L.end(), {a, b, c, d, e, f}); };
    for (float x = -W; x <= W + 0.01f; x += step) {
        line(x, Hf, -W, x, Hf, W);  // floor
        line(x, Hc, -W, x, Hc, W);  // ceiling
        line(x, Hf, -W, x, Hc, -W); // front wall verticals
        line(x, Hf, W, x, Hc, W);   // back wall
    }
    for (float z = -W; z <= W + 0.01f; z += step) {
        line(-W, Hf, z, W, Hf, z);
        line(-W, Hc, z, W, Hc, z);
        line(-W, Hf, z, -W, Hc, z);  // side walls verticals
        line(W, Hf, z, W, Hc, z);
    }
    for (float y = Hf; y <= Hc + 0.01f; y += step) {
        line(-W, y, -W, W, y, -W);
        line(-W, y, W, W, y, W);
        line(-W, y, -W, -W, y, W);
        line(W, y, -W, W, y, W);
    }
    lineVerts_ = (int)(L.size() / 3);
    {   // unit cube (+-1) for cover pillars
        const float c[] = {-1,-1,-1, 1,-1,-1, 1,1,-1, -1,1,-1, -1,-1,1, 1,-1,1, 1,1,1, -1,1,1};
        const unsigned ci[] = {0,1,2,0,2,3, 4,6,5,4,7,6, 0,4,5,0,5,1, 3,2,6,3,6,7, 0,3,7,0,7,4, 1,5,6,1,6,2};
        glGenVertexArrays(1, &cubeVao_);
        glBindVertexArray(cubeVao_);
        unsigned vb, ib;
        glGenBuffers(1, &vb);
        glBindBuffer(GL_ARRAY_BUFFER, vb);
        glBufferData(GL_ARRAY_BUFFER, sizeof c, c, GL_STATIC_DRAW);
        glGenBuffers(1, &ib);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof ci, ci, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    }
    glGenVertexArrays(1, &lineVao_);
    glBindVertexArray(lineVao_);
    glGenBuffers(1, &lineVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(L.size() * sizeof(float)), L.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glBindVertexArray(0);
    return true;
}

void ArenaRenderer::render(double yaw, double pitch, double vfov, double aspect, const Viewport& vp,
                           const std::vector<Target>& targets, const AppSettings& s, double camX, double camZ) {
    glViewport(vp.x, vp.y, vp.w, vp.h);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    M4 P = perspective(vfov, aspect, 0.05, 400), V = viewMat(yaw, pitch);
    M4 PV = mul(P, V);
    glUseProgram(lineProg_);
    M4 T{};  // the arena is world-fixed: shift it opposite to the player's lateral movement (parallax)
    T.m[0] = T.m[5] = T.m[10] = T.m[15] = 1;
    T.m[12] = (float)(-camX * 2.0);
    T.m[14] = (float)(camZ * 2.0);  // pushing forward (-z) brings the arena toward you
    M4 PVT = mul(PV, T);
    glUniformMatrix4fv(uLineMvp_, 1, GL_FALSE, PVT.m);
    glUniform4f(uLineColor_, s.gridColor.r, s.gridColor.g, s.gridColor.b, s.gridColor.a);
    glBindVertexArray(lineVao_);
    glDrawArrays(GL_LINES, 0, lineVerts_);

    glUseProgram(prog_);
    glUniform3f(uCam_, 0, 0, 0);
    glUniform1f(uRim_, 0.0f);
    // cover pillars (drawn closer than targets so they occlude them)
    glBindVertexArray(cubeVao_);
    glUniform1f(uFlat_, 1.0f);
    for (const auto& t : targets) {
        if (!t.alive || t.style != TargetStyle::Cover) continue;
        const double D = 17.0;
        double cy = std::cos(degToRad(t.yaw)), sy = std::sin(degToRad(t.yaw));
        double hw = D * std::tan(degToRad(t.halfW)), hh = D * std::tan(degToRad(t.halfH)), depth = 1.6;
        M4 Mo{};
        Mo.m[0] = (float)(cy * hw); Mo.m[1] = 0; Mo.m[2] = (float)(sy * hw);
        Mo.m[4] = 0; Mo.m[5] = (float)hh; Mo.m[6] = 0;
        Mo.m[8] = (float)(sy * depth); Mo.m[9] = 0; Mo.m[10] = (float)(-cy * depth);
        Mo.m[12] = (float)(sy * (D + depth)); Mo.m[13] = (float)(D * std::tan(degToRad(t.pitch))); Mo.m[14] = (float)(-cy * (D + depth)); Mo.m[15] = 1;
        M4 MVP = mul(PV, Mo);
        glUniformMatrix4fv(uMvp_, 1, GL_FALSE, MVP.m);
        glUniformMatrix4fv(uModel_, 1, GL_FALSE, Mo.m);
        glUniform4f(uColor_, 0.30f, 0.32f, 0.30f, 1);
        glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr);
    }
    glUniform1f(uFlat_, 0.0f);
    // operator-style enemies (humanoid parts): built from boxes and ellipsoids around the hitboxes
    if (s.enemyStyle == 0) {
        for (const auto& t : targets)
            if (t.alive && t.part > 0) drawOperatorPart(t, &PV, s);
        glUniform1f(uFlat_, 0.0f);
        glUniform1f(uRim_, 0.0f);
    }
    glBindVertexArray(sphereVao_);
    for (const auto& t : targets) {
        if (!t.alive || t.style == TargetStyle::Cover) continue;
        if (s.enemyStyle == 0 && t.part > 0) continue;
        double x, y, z;
        dirOf(t.yaw, t.pitch, x, y, z);
        double r = kTargetDist * std::tan(degToRad(t.radius));
        M4 Mo{};
        Mo.m[0] = Mo.m[5] = Mo.m[10] = (float)r;
        if (t.style == TargetStyle::Body) {  // torso: ellipsoid slightly behind the head plane
            double bw = (kTargetDist + 0.6) * std::tan(degToRad(t.halfW)), bh = (kTargetDist + 0.6) * std::tan(degToRad(t.halfH));
            Mo.m[0] = Mo.m[10] = (float)bw;
            Mo.m[5] = (float)bh;
            x *= (kTargetDist + 0.6) / kTargetDist; y *= (kTargetDist + 0.6) / kTargetDist; z *= (kTargetDist + 0.6) / kTargetDist;
        }
        Mo.m[12] = (float)(x * kTargetDist);
        Mo.m[13] = (float)(y * kTargetDist);
        Mo.m[14] = (float)(z * kTargetDist);
        Mo.m[15] = 1;
        M4 MVP = mul(PV, Mo);
        glUniformMatrix4fv(uMvp_, 1, GL_FALSE, MVP.m);
        glUniformMatrix4fv(uModel_, 1, GL_FALSE, Mo.m);
        Color4 c = s.targetColor;
        switch (t.style) {
            case TargetStyle::OnTarget: c = s.targetOnColor; break;
            case TargetStyle::Next: c = {s.targetColor.r * 1.1f, s.targetColor.g * 1.1f + 0.1f, s.targetColor.b, 1}; break;
            case TargetStyle::Dim: c = {s.targetColor.r * 0.35f, s.targetColor.g * 0.35f, s.targetColor.b * 0.35f, 0.75f}; break;
            case TargetStyle::Anchor: c = {0.55f, 0.62f, 0.75f, 1}; break;
            case TargetStyle::Body: c = {0.33f, 0.36f, 0.30f, 1}; break;  // olive gear
            default: break;
        }
        if (t.team == 1) c = t.style == TargetStyle::Body ? Color4{0.18f, 0.36f, 0.72f, 1} : Color4{0.35f, 0.62f, 1.0f, 1};  // friendly: blue
        glUniform4f(uColor_, c.r, c.g, c.b, c.a);
        glDrawElements(GL_TRIANGLES, sphereIdx_, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
}

// One humanoid part drawn as a tactical operator facing the camera. Hostile: black kit
// (rim-lit so it reads against the dark arena). Friendly: tan kit with blue armbands.
void ArenaRenderer::drawOperatorPart(const Target& t, const void* pvp, const AppSettings& s) {
    const M4& PV = *static_cast<const M4*>(pvp);
    // drawn further out than the cover plane (17-20 m) so rifles/arms of a hidden enemy can never poke
    // through the wall; sizes come from the angular hitboxes, so what you see is unchanged
    const double D = kTargetDist + 6.0;
    double dx, dy, dz;
    dirOf(t.yaw, t.pitch, dx, dy, dz);
    double cx = dx * D, cy = dy * D, cz = dz * D;
    double fl = std::hypot(dx, dz);
    double fx = fl > 1e-6 ? -dx / fl : 0, fz = fl > 1e-6 ? -dz / fl : 1;  // facing the player (horizontal)
    double rx = fz, rz = -fx;                                               // his right-to-left axis on screen
    bool friendly = t.team == 1;
    struct C { float r, g, b; };
    auto mixc = [](C a, C b, float k) { return C{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; };
    C kit = friendly ? C{0.50f, 0.43f, 0.30f} : C{0.13f, 0.135f, 0.145f};
    C carrier = friendly ? C{0.42f, 0.37f, 0.26f} : C{0.10f, 0.105f, 0.115f};
    C pouch = friendly ? C{0.47f, 0.41f, 0.29f} : C{0.16f, 0.165f, 0.175f};
    C pants = friendly ? C{0.40f, 0.36f, 0.27f} : C{0.12f, 0.12f, 0.13f};
    C boots{0.06f, 0.06f, 0.065f}, gun{0.055f, 0.055f, 0.06f}, band{0.20f, 0.52f, 1.0f};
    C helmet = friendly ? C{0.46f, 0.40f, 0.28f} : C{0.085f, 0.09f, 0.10f};
    C face = friendly ? C{0.62f, 0.48f, 0.38f} : C{0.11f, 0.11f, 0.12f};  // friendly: bare face; hostile: balaclava
    C goggles{0.04f, 0.05f, 0.07f}, headset = friendly ? C{0.30f, 0.33f, 0.24f} : C{0.17f, 0.18f, 0.16f};
    if (t.style == TargetStyle::OnTarget) {  // crosshair feedback on the head
        C on{s.targetOnColor.r, s.targetOnColor.g, s.targetOnColor.b};
        helmet = mixc(helmet, on, 0.55f);
    }
    glUniform1f(uRim_, friendly ? 0.12f : 0.45f);
    // ox,oy,oz: offsets along (right, up, toward camera); ex,ey,ez half extents; ang: roll in the screen plane
    auto piece = [&](bool box, double ox, double oy, double oz, double ex, double ey, double ez, C c, double angDeg = 0) {
        double a = degToRad(angDeg), ca = std::cos(a), sa = std::sin(a);
        double Rx = rx * ca, Ry = sa, Rz = rz * ca;      // rotated right
        double Ux = -rx * sa, Uy = ca, Uz = -rz * sa;    // rotated up
        M4 Mo{};
        Mo.m[0] = (float)(Rx * ex); Mo.m[1] = (float)(Ry * ex); Mo.m[2] = (float)(Rz * ex);
        Mo.m[4] = (float)(Ux * ey); Mo.m[5] = (float)(Uy * ey); Mo.m[6] = (float)(Uz * ey);
        Mo.m[8] = (float)(fx * ez); Mo.m[9] = 0; Mo.m[10] = (float)(fz * ez);
        Mo.m[12] = (float)(cx + rx * ox + fx * oz); Mo.m[13] = (float)(cy + oy); Mo.m[14] = (float)(cz + rz * ox + fz * oz);
        Mo.m[15] = 1;
        M4 MVP = mul(PV, Mo);
        glBindVertexArray(box ? cubeVao_ : sphereVao_);
        glUniform1f(uFlat_, box ? 1.0f : 0.0f);
        glUniformMatrix4fv(uMvp_, 1, GL_FALSE, MVP.m);
        glUniformMatrix4fv(uModel_, 1, GL_FALSE, Mo.m);
        glUniform4f(uColor_, c.r, c.g, c.b, 1);
        if (box) glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr);
        else glDrawElements(GL_TRIANGLES, sphereIdx_, GL_UNSIGNED_INT, nullptr);
    };
    const bool B = true, E = false;
    if (t.part == 1) {  // torso: plate carrier, pouches, shoulders, arms, rifle at low ready
        double w = D * std::tan(degToRad(t.halfW)), h = D * std::tan(degToRad(t.halfH));
        piece(E, 0, h * 0.55, -w * 0.05, w * 1.10, h * 0.45, w * 0.48, kit);           // shoulders / upper chest
        piece(E, 0, h * 1.02, 0, w * 0.27, h * 0.18, w * 0.27, face);                  // neck
        piece(B, 0, -h * 0.05, 0, w * 0.86, h * 0.92, w * 0.42, carrier);              // plate carrier
        for (int i = -1; i <= 1; i++) piece(B, w * 0.52 * i, -h * 0.42, w * 0.48, w * 0.22, h * 0.24, w * 0.11, pouch);
        piece(B, w * 0.30, h * 0.35, w * 0.45, w * 0.16, h * 0.16, w * 0.06, pouch);   // radio / admin pouch
        for (int sd = -1; sd <= 1; sd += 2) {
            piece(B, sd * w * 1.0, h * 0.12, 0, w * 0.21, h * 0.58, w * 0.23, kit, sd * 6.0);          // upper arm
            if (friendly) piece(B, sd * w * 1.0, h * 0.40, 0, w * 0.24, h * 0.13, w * 0.26, band, sd * 6.0);
            piece(B, sd * w * 0.62, -h * 0.58, w * 0.42, w * 0.40, w * 0.16, w * 0.18, kit, sd * -18.0); // forearm
            piece(E, sd * w * 0.24, -h * 0.66, w * 0.62, w * 0.15, w * 0.15, w * 0.15, boots);          // glove
        }
        piece(B, 0, -h * 0.58, w * 0.78, w * 1.35, w * 0.085, w * 0.10, gun, 20.0);   // rifle
        piece(B, w * 0.12, -h * 0.80, w * 0.78, w * 0.08, h * 0.17, w * 0.07, gun, 20.0);  // magazine
    } else if (t.part == 2) {  // legs: belt, trousers, knee pads, boots
        double w = D * std::tan(degToRad(t.halfW)), h = D * std::tan(degToRad(t.halfH));
        piece(B, 0, h * 0.88, 0, w * 1.25, h * 0.14, w * 0.62, carrier);
        for (int sd = -1; sd <= 1; sd += 2) {
            piece(B, sd * w * 0.55, 0, 0, w * 0.42, h * 0.95, w * 0.45, pants);
            piece(B, sd * w * 0.55, -h * 0.18, w * 0.44, w * 0.32, h * 0.11, w * 0.07, carrier);
            piece(B, sd * w * 0.55, -h * 0.95, w * 0.15, w * 0.45, h * 0.08, w * 0.62, boots);
        }
    } else {  // head: helmet, face / balaclava, goggles, headset, NVG mount
        double r = D * std::tan(degToRad(t.radius));
        piece(E, 0, r * 0.18, -r * 0.05, r * 1.08, r * 0.90, r * 1.10, helmet);
        piece(E, 0, -r * 0.22, r * 0.18, r * 0.78, r * 0.72, r * 0.74, face);
        piece(B, 0, r * 0.04, r * 0.80, r * 0.70, r * 0.17, r * 0.14, goggles);
        for (int sd = -1; sd <= 1; sd += 2) piece(E, sd * r * 0.98, -r * 0.05, 0, r * 0.22, r * 0.30, r * 0.30, headset);
        piece(B, 0, r * 0.74, r * 0.72, r * 0.18, r * 0.12, r * 0.12, helmet);
    }
}

ProjectedPoint ArenaRenderer::project(double yaw, double pitch, double ty, double tp, double vfov, double aspect,
                                      const Viewport& vp, int winH) const {
    ProjectedPoint out;
    double x, y, z;
    dirOf(ty, tp, x, y, z);
    M4 PV = mul(perspective(vfov, aspect, 0.05, 400), viewMat(yaw, pitch));
    double cx = PV.m[0] * x + PV.m[4] * y + PV.m[8] * z + PV.m[12];
    double cy = PV.m[1] * x + PV.m[5] * y + PV.m[9] * z + PV.m[13];
    double cw = PV.m[3] * x + PV.m[7] * y + PV.m[11] * z + PV.m[15];
    if (cw <= 1e-6) return out;
    double nx = cx / cw, ny = cy / cw;
    out.visible = std::fabs(nx) <= 1 && std::fabs(ny) <= 1;
    out.x = (float)(vp.x + (nx * 0.5 + 0.5) * vp.w);
    out.y = (float)(winH - (vp.y + (ny * 0.5 + 0.5) * vp.h));
    return out;
}

}  // namespace tal
