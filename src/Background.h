#pragma once
// A slot for one short network job (the firmware update check, the xAI key check) that runs on the glucose feed's task, between
// its own fetches. Starting a task of its own needs a free block of internal RAM for the stack, and after the
// display has run a while that memory is too broken up: "no memory to check". The glucose task already exists,
// is idle most of the time and has stack to spare for one HTTPS request.

namespace background {

using Job = void (*)();

// Called by the task that runs the jobs, once it is running, with how to wake it when a job is posted.
void workerReady(void (*wake)());

// True once a task runs the jobs.
bool available();

// Queues `job`; false when there is no task to run it, or another job is still waiting (post again later).
bool post(Job job);

// Runs the waiting job, if any. Called by the worker task from its loop, outside any lock.
void runPending();

}  // namespace background
