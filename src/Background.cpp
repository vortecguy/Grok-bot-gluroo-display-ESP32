#include "Background.h"

#include <atomic>

namespace background {

namespace {
std::atomic<bool> ready{false};
void (*wakeWorker)() = nullptr;
std::atomic<Job> pending{nullptr};
}  // namespace

void workerReady(void (*wake)()) {
    wakeWorker = wake;
    ready = true;
}

bool available() { return ready; }

bool post(Job job) {
    if (!ready || job == nullptr) return false;
    Job none = nullptr;
    if (!pending.compare_exchange_strong(none, job)) return false;
    if (wakeWorker) wakeWorker();
    return true;
}

void runPending() {
    Job job = pending.load();
    if (job == nullptr) return;
    job();
    pending = nullptr;  // only now: a second post waits until this one is done
}

}  // namespace background
