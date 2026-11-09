#pragma once

#include <cstdint>

namespace showcase {

class SampleTaskProgress final {
 public:
  static constexpr uint32_t total_work_units = 50U;

  void reset() noexcept { completed_work_units_ = 0U; }

  void record_completed_work_unit() noexcept {
    if (completed_work_units_ < total_work_units)
      ++completed_work_units_;
  }

  uint32_t completed_work_units() const noexcept {
    return completed_work_units_;
  }

  bool complete() const noexcept {
    return completed_work_units_ == total_work_units;
  }

  float value() const noexcept {
    return static_cast<float>(completed_work_units_) /
           static_cast<float>(total_work_units);
  }

 private:
  uint32_t completed_work_units_ = 0U;
};

}  // namespace showcase
