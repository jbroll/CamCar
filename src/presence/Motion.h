#ifndef MOTION_H
#define MOTION_H

#include <algorithm>
#include <cmath>
#include <cstdint>

// Finds movement between small grey pictures. Plain C++, so tests/unit can run it
// on a computer. docs/presence.md explains the method.
class MotionDetector {
public:
    static constexpr int WIDTH = 160, HEIGHT = 120, CELL = 10;
    static constexpr int COLS = WIDTH / CELL, ROWS = HEIGHT / CELL, CELLS = COLS * ROWS;

    struct Result {
        bool motion = false;
        bool lightChange = false;
        int cells = 0;       // moving cells that touch another moving cell
        float x = 0, y = 0;  // centre of the movement, 0..1 from the top left
    };

    Result update(const uint8_t* gray) {
        Result r;
        float now[CELLS];
        average(gray, now);
        float diff[CELLS], sorted[CELLS];
        for (int i = 0; i < CELLS; i++) sorted[i] = diff[i] = now[i] - mRef[i];
        std::nth_element(sorted, sorted + CELLS / 2, sorted + CELLS);
        float shift = sorted[CELLS / 2];   // the whole picture got brighter or darker

        if (mSettle > 0) {
            mSettle = std::fabs(shift) > STEADY ? SETTLE_FRAMES : mSettle - 1;
            std::copy(now, now + CELLS, mRef);
            return r;
        }

        bool moved[CELLS];
        int count = 0;
        for (int i = 0; i < CELLS; i++) {
            float d = std::fabs(diff[i] - shift);
            // Bright parts change more than dark parts when the light changes.
            moved[i] = d > std::max(MIN_STEP, NOISE_FACTOR * mNoise[i]) + std::fabs(shift);
            count += moved[i];
            // Moving cells teach the noise level slowly: a fan or a TV is learned
            // over minutes, a person is not.
            mNoise[i] += (moved[i] ? 0.01f : 0.05f) * (d - mNoise[i]);
            mRef[i] += 0.3f * diff[i];
        }

        if (count > CELLS / 2 || std::fabs(shift) > LIGHT_STEP) {  // a lamp, not a person
            std::copy(now, now + CELLS, mRef);
            mSettle = SETTLE_FRAMES;
            r.lightChange = true;
            return r;
        }

        float sx = 0, sy = 0;
        for (int row = 0; row < ROWS; row++) {
            for (int col = 0; col < COLS; col++) {
                int i = row * COLS + col;
                bool touching = (col > 0 && moved[i - 1]) || (col < COLS - 1 && moved[i + 1]) ||
                                (row > 0 && moved[i - COLS]) || (row < ROWS - 1 && moved[i + COLS]);
                if (!moved[i] || !touching) continue;
                r.cells++;
                sx += col + 0.5f;
                sy += row + 0.5f;
            }
        }
        if (r.cells > 0) {
            r.x = sx / r.cells / COLS;
            r.y = sy / r.cells / ROWS;
        }
        r.motion = r.cells >= MIN_CELLS;
        return r;
    }

    float noise() const {
        float sum = 0;
        for (float n : mNoise) sum += n;
        return sum / CELLS;
    }

private:
    static constexpr float MIN_STEP = 4.0f;      // grey levels, of 255
    static constexpr float NOISE_FACTOR = 5.0f;
    static constexpr int MIN_CELLS = 3;
    static constexpr float LIGHT_STEP = 10.0f;
    // After a light change the camera adjusts its exposure. Wait for this many
    // steady pictures.
    static constexpr int SETTLE_FRAMES = 4;
    static constexpr float STEADY = 2.0f;

    static void average(const uint8_t* gray, float* out) {
        int sum[CELLS] = {};
        for (int y = 0; y < HEIGHT; y++)
            for (int x = 0; x < WIDTH; x++)
                sum[(y / CELL) * COLS + x / CELL] += gray[y * WIDTH + x];
        for (int i = 0; i < CELLS; i++) out[i] = (float)sum[i] / (CELL * CELL);
    }

    float mRef[CELLS] = {};
    float mNoise[CELLS] = {};
    int mSettle = SETTLE_FRAMES;
};

#endif
