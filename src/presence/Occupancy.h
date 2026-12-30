#ifndef OCCUPANCY_H
#define OCCUPANCY_H

#include <cstdint>

// Decides whether the room is occupied. Movement starts it. Movement or a
// recognized person keeps it going. It ends after `holdMs` without either.
class Occupancy {
public:
    static constexpr uint32_t CONFIRM_MS = 2000;

    void setHold(uint32_t ms) { mHoldMs = ms; }

    bool update(uint32_t now, bool motion, bool person) {
        if (mOccupied) {
            if (motion || person) mLastSeen = now;
            else if (now - mLastSeen >= mHoldMs) change(now, false);
        } else if (motion) {
            // One report can be picture noise, so a second must follow soon.
            if (mPending && now - mPendingAt <= CONFIRM_MS) {
                mLastSeen = now;
                change(now, true);
            } else {
                mPending = true;
                mPendingAt = now;
            }
        }
        return mOccupied;
    }

    bool occupied() const { return mOccupied; }
    uint32_t changedAt() const { return mChangedAt; }
    uint32_t lastSeen() const { return mLastSeen; }

private:
    void change(uint32_t now, bool occupied) {
        mOccupied = occupied;
        mChangedAt = now;
        mPending = false;
    }

    uint32_t mHoldMs = 300000;
    bool mOccupied = false;
    bool mPending = false;
    uint32_t mPendingAt = 0, mChangedAt = 0, mLastSeen = 0;
};

#endif
