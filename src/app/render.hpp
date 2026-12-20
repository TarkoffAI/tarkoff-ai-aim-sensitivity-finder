// 3D arena + target renderer (OpenGL 3.3 core).
#pragma once
#include <string>
#include <vector>

#include "../core/profile.hpp"
#include "../core/scenario.hpp"

namespace tal {

struct Viewport { int x = 0, y = 0, w = 1, h = 1; };

struct ProjectedPoint { bool visible = false; float x = 0, y = 0; };

class ArenaRenderer {
public:
    bool init(std::string& err);
    void render(double yaw, double pitch, double vfovDeg, double aspect, const Viewport& vp,
                const std::vector<Target>& targets, const AppSettings& s, double camX = 0, double camZ = 0);
    // project a direction to window pixel coordinates (top-left origin)
    ProjectedPoint project(double yaw, double pitch, double tYaw, double tPitch, double vfovDeg, double aspect, const Viewport& vp, int winH) const;

private:
    unsigned prog_ = 0, lineProg_ = 0, sphereVao_ = 0, sphereVbo_ = 0, sphereIbo_ = 0, lineVao_ = 0, lineVbo_ = 0;
    int sphereIdx_ = 0, lineVerts_ = 0;
    int uMvp_ = -1, uModel_ = -1, uColor_ = -1, uCam_ = -1, uLineMvp_ = -1, uLineColor_ = -1;
    unsigned quadVao_ = 0, quadVbo_ = 0, cubeVao_ = 0;
    int uFlat_ = -1, uRim_ = -1;
    void drawOperatorPart(const Target& t, const void* pv, const AppSettings& s);
};

}  // namespace tal
