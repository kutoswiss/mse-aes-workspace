// Copyright 2025 Haute école d'ingénierie et d'architecture de Fribourg
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

/****************************************************************************
 * @file bike_system.hpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief Bike System header file (static scheduling with work queue)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

#pragma once

// stl
#include <chrono>
#include <cstdint>
#include <functional>

// local
#include "gear_device.hpp"
#include "pedal_device.hpp"
#include "reset_device.hpp"

// zpp_lib
#include "zpp_include/mutex.hpp"
#include "zpp_include/types.hpp"
#include "zpp_include/work.hpp"
#include "zpp_include/work_queue.hpp"

// from common
#include "common/bike_display.hpp"
#include "common/sensor_device.hpp"
#include "common/speedometer.hpp"
#include "common/task_manager.hpp"
#include "common/ttce.hpp"

namespace bike_computer::static_scheduling_with_wq {

class BikeSystem {
public:
  // constructor
  BikeSystem();

  // destructor
  ~BikeSystem();

  /**
   * Explicity prevent (move) copy and assignment
   * rather than inheriting from NonCopyable. This avoids
   * cppcoreguidelines-special-member-functions warning by clang-tidy.
   */
  BikeSystem(const BikeSystem&)            = delete;
  BikeSystem(BikeSystem&&)                 = delete;
  BikeSystem& operator=(const BikeSystem&) = delete;
  BikeSystem& operator=(BikeSystem&&)      = delete;

  // method called in main() for starting the system
  [[nodiscard]] zpp_lib::ZephyrResult start();

  // method called for stopping the system
  void stop();

  // methods used for tests only
#if CONFIG_TEST
  [[nodiscard]] Speedometer& get_speedometer() {
    return _speedometer;
  }
  [[nodiscard]] ResetDevice& get_reset_device() {
    return _reset_device;
  }
#endif  // CONFIG_TEST

private:
  // private methods
  [[nodiscard]] zpp_lib::ZephyrResult initialize();

  // events
  void on_gear_changed(uint8_t gear, uint8_t gear_size);
  void on_rotation_time_changed(std::chrono::milliseconds rotation_time);
  void on_reset();

  // tasks
  void gear_task(uint8_t gear, uint8_t gear_size);
  void speed_distance_task(std::chrono::milliseconds rotation_time);
  void temperature_task();
  void reset_task();
  void display_task1();
  void display_task2();

  // flag stating whether sleep is allowed when simulating computation times
  static constexpr bool kAllowSleep = true;
  // work queue dedicated to serving ISRs, run by its own internal thread
  // it is declared before the devices so that it outlives them
  zpp_lib::WorkQueue _isr_work_queue;
  // data member that represents the display, accessed by the TTCE tasks and by the thread of _isr_work_queue
  // _display_mutex protects both _bike_display and _is_display_initialized
  zpp_lib::Mutex _display_mutex;
  BikeDisplay _bike_display;
  bool _is_display_initialized = false;
  // data member that represents the device for counting wheel rotations
  Speedometer _speedometer;

  // workers
  zpp_lib::Work<BikeSystem> _reset_work;
  zpp_lib::Work<BikeSystem, uint8_t, uint8_t> _gear_work;
  zpp_lib::Work<BikeSystem, std::chrono::milliseconds> _speed_distance_work;

  // data members that represent the devices for manipulating the gear and the pedal rotation
  // speed/time, and the device used for resetting
  // they are declared after the data members above, since an event may happen as soon as they are constructed
  GearDevice _gear_device;
  PedalDevice _pedal_device;
  ResetDevice _reset_device;
  SensorDevice _sensor_device;

  float _current_temperature = 0.0F;

  // used for managing tasks info
  TaskManager _task_manager;

  // TTCE related definitions
  using VoidFunction                                     = std::function<void()>;
  static constexpr uint16_t kNbrOfMinorCycles            = 4;
  static constexpr uint16_t kMaxNbrOfTasksInMinorCycles  = 2;
  static constexpr std::chrono::milliseconds kMinorCycle = 400ms;
  TTCE<VoidFunction, kNbrOfMinorCycles, kMaxNbrOfTasksInMinorCycles> _ttce;
};

}  // namespace bike_computer::static_scheduling_with_wq
