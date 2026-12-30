#ifndef RADIO_LEVEL_H
#define RADIO_LEVEL_H

// Compares how much the WiFi signal is varying with its usual quiet level.
class RadioLevel {
public:
    // `variation` is measured about twice a second. True means movement.
    bool update(float variation) {
        if (mQuiet <= 0) mQuiet = variation;
        mRatio = mQuiet > 0 ? variation / mQuiet : 0;
        // Falls quickly and rises slowly, so that movement is not taken as quiet.
        mQuiet += (variation < mQuiet ? 0.1f : 0.002f) * (variation - mQuiet);
        mHigh = mRatio > MOVING_RATIO ? mHigh + 1 : 0;
        return mHigh >= 2;
    }
    float ratio() const { return mRatio; }

private:
    static constexpr float MOVING_RATIO = 3.0f;
    float mQuiet = 0, mRatio = 0;
    int mHigh = 0;
};

#endif
