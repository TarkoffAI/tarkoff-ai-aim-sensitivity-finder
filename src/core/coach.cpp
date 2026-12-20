#include "coach.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace tal {

namespace {
enum class Miss { None, Overshoot, Undershoot, Behind, Ahead, Low, High, Body, Wide };

Miss classify(const ShotInfo& s) {
    if (s.hit) return Miss::None;
    if (s.body) return Miss::Body;
    double dist = std::hypot(s.dx, s.dy);
    double speed = std::hypot(s.vx, s.vy);
    double tspeed = std::hypot(s.tvx, s.tvy);
    // moving target: where was the miss relative to the target's motion?
    if (tspeed > 3.0) {
        double along = (s.dx * s.tvx + s.dy * s.tvy) / tspeed;  // >0: target is ahead of crosshair in its direction
        if (along > s.radius * 0.6) return Miss::Behind;
        if (along < -s.radius * 0.6) return Miss::Ahead;
    }
    // head drills / vertical error dominates
    if (std::fabs(s.dy) > std::fabs(s.dx) * 1.3 && std::fabs(s.dy) > s.radius * 0.8) return s.dy > 0 ? Miss::Low : Miss::High;
    // flick: compare with the crosshair's direction of travel at the click
    if (speed > 12.0 && dist > s.radius) {
        double along = (s.dx * s.vx + s.dy * s.vy) / speed;  // >0: target still ahead of the movement
        if (along < 0) return Miss::Overshoot;
        return Miss::Undershoot;
    }
    return Miss::Wide;
}

const char* sideOf(double dx, double dy) {
    if (std::fabs(dx) >= std::fabs(dy)) return dx > 0 ? "left of it" : "right of it";
    return dy > 0 ? "below it" : "above it";
}
}  // namespace

CoachMsg shotFeedback(const ShotInfo& s, CoachState& st) {
    CoachMsg m;
    char b[160];
    if (s.hit) {
        st.streak++;
        if (st.streak == 5 || st.streak == 10 || st.streak == 20) {
            std::snprintf(b, sizeof b, "%d in a row - locked in. Keep that exact rhythm.", st.streak);
            m = {b, CoachTone::Good};
        }
    } else {
        st.streak = 0;
        st.misses++;
        Miss k = classify(s);
        switch (k) {
            case Miss::Body: m = {"Body shot - same flick, one head higher.", CoachTone::Warn}; break;
            case Miss::Low: m = {s.headDrill ? "Low - lift your crosshair to head level and leave it there." : "Low - you landed under the target.", CoachTone::Warn}; break;
            case Miss::High: m = {"High - you landed over the target. Settle a touch lower.", CoachTone::Warn}; break;
            case Miss::Behind: m = {"Behind the target - move WITH them before you click.", CoachTone::Warn}; break;
            case Miss::Ahead: m = {"Ahead of the target - they reversed. Wait for the direction change.", CoachTone::Warn}; break;
            case Miss::Overshoot:
                std::snprintf(b, sizeof b, "Overshot - you were still moving (%s). Stop, then click.", sideOf(s.dx, s.dy));
                m = {b, CoachTone::Warn};
                break;
            case Miss::Undershoot: m = {"Short - commit to the full flick, then correct.", CoachTone::Warn}; break;
            case Miss::Wide:
                std::snprintf(b, sizeof b, "Missed %s - settle on the centre before clicking.", sideOf(s.dx, s.dy));
                m = {b, CoachTone::Info};
                break;
            default: break;
        }
    }
    if (!m.text.empty()) {
        if (s.t - st.lastMsgT < 1.0 && m.tone != CoachTone::Good) return {};  // don't spam
        st.lastMsgT = s.t;
    }
    return m;
}

CoachReview runReview(const std::vector<ShotInfo>& shots, double baseSens, double currentSens) {
    CoachReview r;
    r.shots = (int)shots.size();
    for (const auto& s : shots) {
        Miss k = classify(s);
        if (k == Miss::None) continue;
        r.misses++;
        switch (k) {
            case Miss::Overshoot: r.overshoots++; break;
            case Miss::Undershoot: r.undershoots++; break;
            case Miss::Behind: r.behind++; break;
            case Miss::Low: r.low++; break;
            case Miss::High: r.high++; break;
            case Miss::Body: r.bodyHits++; break;
            default: break;
        }
    }
    char b[220];
    if (r.shots == 0) { r.notes.push_back("No shots fired this run."); return r; }
    std::snprintf(b, sizeof b, "%d of %d shots hit.", r.shots - r.misses, r.shots);
    r.notes.push_back(b);
    if (r.overshoots) { std::snprintf(b, sizeof b, "%d overshoot%s (still moving when you clicked).", r.overshoots, r.overshoots > 1 ? "s" : ""); r.notes.push_back(b); }
    if (r.undershoots) { std::snprintf(b, sizeof b, "%d short flick%s.", r.undershoots, r.undershoots > 1 ? "s" : ""); r.notes.push_back(b); }
    if (r.behind) { std::snprintf(b, sizeof b, "%d shot%s behind a moving target.", r.behind, r.behind > 1 ? "s" : ""); r.notes.push_back(b); }
    if (r.low + r.bodyHits) { std::snprintf(b, sizeof b, "%d low / body shot%s - crosshair below head level.", r.low + r.bodyHits, r.low + r.bodyHits > 1 ? "s" : ""); r.notes.push_back(b); }

    // A sensitivity experiment only when the flick errors are consistent AND numerous.
    // Overshooting -> try slightly slower; undershooting -> slightly faster.
    // Bounded to +-10% of the user's normal value in total.
    int dir = r.overshoots + r.undershoots;
    if (dir >= 6) {
        double share = (double)std::max(r.overshoots, r.undershoots) / dir;
        if (share >= 0.70) {
            bool over = r.overshoots > r.undershoots;
            double step = share >= 0.85 ? 0.04 : 0.03;
            double f = over ? 1.0 - step : 1.0 + step;
            double proposed = currentSens * f;
            proposed = std::clamp(proposed, baseSens * 0.90, baseSens * 1.10);
            if (std::fabs(proposed / currentSens - 1.0) > 0.005) {
                r.suggest = true;
                r.factor = proposed / currentSens;
                std::snprintf(b, sizeof b, "%d of your %d directional misses were %s, so the coach is trying %s sensitivity (%+.0f%%) next run.",
                              over ? r.overshoots : r.undershoots, dir, over ? "overshoots" : "short flicks", over ? "slightly lower" : "slightly higher",
                              (r.factor - 1) * 100);
                r.why = b;
            }
        }
    }
    if (!r.suggest && r.misses > 0 && (r.low + r.bodyHits) * 2 >= r.misses)
        r.why = "Most misses were low - that is crosshair placement, not sensitivity. Keep the crosshair at head height.";
    if (!r.suggest && r.behind * 2 >= std::max(1, r.misses))
        r.why = "Most misses trailed moving targets - that is tracking timing, not sensitivity. Move with the target before clicking.";
    return r;
}

}  // namespace tal
