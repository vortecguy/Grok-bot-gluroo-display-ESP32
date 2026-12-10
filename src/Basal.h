// Delivered basal rates ("Temp Basal" treatments from Gluroo, sent about every 5-30 minutes). Each rate
// holds until the next one or until its duration runs out, whichever comes first; after that the
// scheduled basal is assumed. The graph draws them as a step line. No Arduino dependencies.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

struct BasalRate {
    int64_t epoch = 0;     // seconds, UTC
    uint16_t centi = 0;    // units/hour x 100
    uint16_t durationMin = 0;  // how long the rate runs; 0 = until the next record

    // When the rate stops applying on its own (0 = only when the next record starts).
    int64_t ends() const { return durationMin ? epoch + (int64_t)durationMin * 60 : 0; }
};

constexpr size_t MAX_BASALS = 300;

// Oldest first, unique by epoch.
class BasalBuffer {
public:
    size_t size() const { return count_; }
    bool empty() const { return count_ == 0; }
    const BasalRate& operator[](size_t i) const { return items_[i]; }
    const BasalRate& latest() const { return items_[count_ - 1]; }

    void add(const BasalRate& b) {
        size_t pos = count_;
        while (pos > 0 && items_[pos - 1].epoch > b.epoch) pos--;
        if (pos > 0 && items_[pos - 1].epoch == b.epoch) {
            items_[pos - 1] = b;
            return;
        }
        if (count_ == MAX_BASALS) {
            if (pos == 0) return;
            memmove(&items_[0], &items_[1], (MAX_BASALS - 1) * sizeof(BasalRate));
            count_--;
            pos--;
        }
        memmove(&items_[pos + 1], &items_[pos], (count_ - pos) * sizeof(BasalRate));
        items_[pos] = b;
        count_++;
    }

    void clear() { count_ = 0; }

private:
    BasalRate items_[MAX_BASALS];
    size_t count_ = 0;
};
