#ifndef PERSON_VOTE_H
#define PERSON_VOTE_H

// Turns the model's scores for the left and right of the picture into one
// answer. Single high scores are often wrong, so a side needs two in a row.
class PersonVote {
public:
    static constexpr int SIDES = 2;

    bool update(int side, float score, float needed) {
        mHits[side] = score >= needed ? mHits[side] + 1 : 0;
        return mHits[0] >= 2 || mHits[1] >= 2;
    }

private:
    int mHits[SIDES] = {};
};

#endif
