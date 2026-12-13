// GTA V: the threads a frame and its sound pass through, marked for the scheduler.
#pragma once

#include <pthread.h>

#include <cstdlib>
#include <cstring>

#include <rex/logging/log_category.h>

namespace gtav {

// The main thread hands a frame to the worker threads, the render thread and the renderer's
// command thread, and the sound to three threads of its own; each waits while another works, so
// none looks busy. The runtime starts them without a scheduling class. Once the phone is warm iOS
// then runs half of their work on its slow cores: frames come late, and so does the sound, which
// crackles. This asks, for the calling thread, for the class of work the user is waiting on.
// GTAV_THREAD_QOS=0 leaves the threads as they were.
inline void MarkFrameThread(const char* what) {
  static const bool enabled = [] {
    const char* setting = std::getenv("GTAV_THREAD_QOS");
    return !(setting && setting[0] == '0');
  }();
  if (!enabled) {
    return;
  }
  const int result = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
  REXLOG_INFO("Frame thread '{}': {}", what,
              result ? std::strerror(result) : "marked user-interactive");
}

}  // namespace gtav
