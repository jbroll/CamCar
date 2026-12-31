#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

#include "../../src/presence/Motion.h"
#include "../../src/presence/Occupancy.h"
#include "../../src/presence/PersonVote.h"
#include "../../src/presence/RadioLevel.h"

static int failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { printf("  line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

using Picture = std::vector<uint8_t>;
constexpr int W = MotionDetector::WIDTH, H = MotionDetector::HEIGHT;

static std::mt19937 rng(1);

// A textured room with sensor noise of the given spread, scaled by `light`.
static Picture room(float noise, float light = 1.0f) {
    std::normal_distribution<float> n(0, noise > 0 ? noise : 1e-6f);
    Picture p(W * H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float v = (60 + (x / 20 % 2) * 40 + (y / 30 % 2) * 30) * light + n(rng);
            p[y * W + x] = (uint8_t)std::min(255.0f, std::max(0.0f, v));
        }
    return p;
}

static void person(Picture& p, int left, int top, int w, int h, uint8_t shade) {
    for (int y = top; y < top + h && y < H; y++)
        for (int x = left; x < left + w && x < W; x++) p[y * W + x] = shade;
}

static void warmUp(MotionDetector& m, float noise, float light = 1.0f) {
    for (int i = 0; i < 60; i++) m.update(room(noise, light).data());
}

static void still_room_has_no_motion() {
    for (float noise : {0.0f, 5.0f, 25.0f}) {
        MotionDetector m;
        warmUp(m, noise);
        int hits = 0;
        for (int i = 0; i < 500; i++) hits += m.update(room(noise).data()).motion;
        CHECK(hits == 0);
    }
}

static void walking_person_is_motion_at_their_position() {
    struct { int left, top, w, h; uint8_t shade; } people[] = {
        {10, 40, 25, 70, 200}, {120, 30, 30, 80, 10}, {70, 50, 20, 60, 230}};
    for (auto& a : people) {
        MotionDetector m;
        warmUp(m, 5);
        Picture p = room(5);
        person(p, a.left, a.top, a.w, a.h, a.shade);
        auto r = m.update(p.data());
        CHECK(r.motion);
        CHECK(std::fabs(r.x - (a.left + a.w / 2.0f) / W) < 0.1f);
        CHECK(std::fabs(r.y - (a.top + a.h / 2.0f) / H) < 0.1f);
    }
}

static void lamp_switching_is_a_light_change_not_motion() {
    for (auto [before, after] : {std::pair{0.2f, 1.0f}, {1.0f, 0.2f}, {0.5f, 1.3f}}) {
        MotionDetector m;
        warmUp(m, 5, before);
        int motion = 0, light = 0;
        for (int i = 0; i < 20; i++) {
            auto r = m.update(room(5, after).data());
            motion += r.motion;
            light += r.lightChange;
        }
        CHECK(light == 1);
        CHECK(motion == 0);
    }
}

static void small_exposure_drift_is_not_motion() {
    MotionDetector m;
    warmUp(m, 5);
    int hits = 0;
    for (int i = 0; i < 40; i++) hits += m.update(room(5, 1.0f + i * 0.01f).data()).motion;
    CHECK(hits == 0);
}

static void exposure_ramp_is_not_motion() {
    for (int steps : {5, 15, 40}) {
        for (auto [from, to] : {std::pair{0.05f, 1.0f}, {1.0f, 0.3f}}) {
            MotionDetector m;
            warmUp(m, 5, 1.0f);
            int hits = 0;
            for (int i = 0; i <= steps + 20; i++) {
                float light = from + (to - from) * std::min(1.0f, (float)i / steps);
                hits += m.update(room(5, light).data()).motion;
            }
            CHECK(hits == 0);
        }
    }
}

static void motion_is_found_again_after_a_light_change() {
    MotionDetector m;
    warmUp(m, 5, 0.3f);
    for (int i = 0; i < 10; i++) m.update(room(5).data());
    Picture p = room(5);
    person(p, 100, 30, 25, 80, 220);
    CHECK(m.update(p.data()).motion);
}

static void two_reports_of_motion_start_occupancy() {
    Occupancy o;
    CHECK(!o.update(1000, true, false));
    CHECK(!o.update(1500, false, false));
    CHECK(o.update(2000, true, false));
}

static void lone_reports_of_motion_do_not_start_occupancy() {
    Occupancy o;
    for (uint32_t t = 0; t < 60000; t += Occupancy::CONFIRM_MS + 500)
        CHECK(!o.update(t, true, false));
}

static void recognized_person_does_not_start_occupancy() {
    Occupancy o;
    for (uint32_t t = 0; t < 10000; t += 500) CHECK(!o.update(t, false, true));
}

static void still_person_keeps_the_room_occupied() {
    Occupancy o;
    o.setHold(60000);
    o.update(0, true, false);
    o.update(500, true, false);
    for (uint32_t t = 1000; t < 600000; t += 20000) CHECK(o.update(t, false, true));
}

static void room_empties_after_the_hold_time() {
    for (uint32_t hold : {10000u, 300000u}) {
        // The second start is just before millis() wraps around.
        for (uint32_t start : {0u, 0xFFFFF000u}) {
            Occupancy o;
            o.setHold(hold);
            o.update(start, true, false);
            o.update(start + 500, true, false);
            CHECK(o.update(start + 500 + hold - 1, false, false));
            CHECK(!o.update(start + 500 + hold, false, false));
        }
    }
}

static void two_high_scores_in_a_row_on_one_side_are_a_person() {
    for (int side : {0, 1}) {
        PersonVote v;
        CHECK(!v.update(side, 0.9f, 0.7f));
        CHECK(!v.update(1 - side, 0.1f, 0.7f));
        CHECK(v.update(side, 0.7f, 0.7f));
        CHECK(v.update(1 - side, 0.1f, 0.7f));
        CHECK(!v.update(side, 0.6f, 0.7f));
    }
}

static void separate_high_scores_are_not_a_person() {
    PersonVote v;
    CHECK(!v.update(0, 0.9f, 0.7f));
    CHECK(!v.update(1, 0.9f, 0.7f));
    CHECK(!v.update(0, 0.2f, 0.7f));
    CHECK(!v.update(1, 0.2f, 0.7f));
    CHECK(!v.update(0, 0.9f, 0.7f));
}

static void radio_reports_movement_above_the_quiet_level() {
    for (float quiet : {0.002f, 0.05f}) {
        RadioLevel r;
        for (int i = 0; i < 100; i++) CHECK(!r.update(quiet * (i % 2 ? 0.8f : 1.2f)));
        r.update(quiet * 6);
        CHECK(r.update(quiet * 6));
        for (int i = 0; i < 5; i++) r.update(quiet);
        CHECK(!r.update(quiet));
    }
}

int main() {
#define RUN(t) printf("%s\n", #t); t()
    RUN(still_room_has_no_motion);
    RUN(walking_person_is_motion_at_their_position);
    RUN(lamp_switching_is_a_light_change_not_motion);
    RUN(small_exposure_drift_is_not_motion);
    RUN(exposure_ramp_is_not_motion);
    RUN(motion_is_found_again_after_a_light_change);
    RUN(two_reports_of_motion_start_occupancy);
    RUN(lone_reports_of_motion_do_not_start_occupancy);
    RUN(recognized_person_does_not_start_occupancy);
    RUN(still_person_keeps_the_room_occupied);
    RUN(room_empties_after_the_hold_time);
    RUN(two_high_scores_in_a_row_on_one_side_are_a_person);
    RUN(separate_high_scores_are_not_a_person);
    RUN(radio_reports_movement_above_the_quiet_level);
    printf(failures ? "%d checks failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
