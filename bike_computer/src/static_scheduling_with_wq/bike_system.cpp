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
 * @file bike_system.cpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief Bike System implementation (static scheduling with work queue)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

#include "bike_system.hpp"

// std
#include <array>
#include <chrono>
#include <utility>

// zpp_lib
#include "zpp_include/time.hpp"
#include "zpp_include/utils.hpp"
#include "zpp_include/zpp_log.hpp"

ZPP_LOG_MODULE_DECLARE(bike_computer, CONFIG_APP_LOG_LEVEL);

namespace bike_computer::static_scheduling_with_wq {

// the data members are initialized in their declaration order
BikeSystem::BikeSystem()
    : _isr_work_queue("ISRWorkQueue", zpp_lib::prio_to_preemptable_thread_priority(CONFIG_WORK_QUEUE_THREAD_PRIORITY)),
      _reset_work(this, &BikeSystem::reset_task),
      _gear_work(this, &BikeSystem::gear_task, GearDevice::kInitialGear, GearDevice::kInitialGearSize),
      _speed_distance_work(this, &BikeSystem::speed_distance_task, PedalDevice::kInitialRotationTime),
      _gear_device([this](uint8_t gear, uint8_t gear_size) { on_gear_changed(gear, gear_size); }),
      _pedal_device([this](std::chrono::milliseconds rotation_time) { on_rotation_time_changed(rotation_time); }),
      _reset_device([this]() { on_reset(); }), _ttce(kMinorCycle) {}

BikeSystem::~BikeSystem() {
  // the internal thread of the work queue is joined upon destruction, so the queue must be stopped first
  auto res = _isr_work_queue.stop();
  if (!res) {
    ZPP_LOG_ERR("Cannot stop ISR work queue: %d", static_cast<int>(res.error()));
  }
}

// The complexity is increased by zephyr macros
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
zpp_lib::ZephyrResult BikeSystem::start() {
  ZPP_LOG_INF("Starting Time-Triggered Cyclic Executive");

  // make sure that the ISR work queue is ready to accept work
  _isr_work_queue.wait_started();

  zpp_lib::Utils::log_threads_summary();

  auto res = initialize();
  if (!res) {
    ZPP_LOG_ERR("Init failed: %d", static_cast<int>(res.error()));
    return res;
  }

  // schedule table: minor cycle = 400 ms, major cycle = 1600 ms
  static constexpr size_t kNbrOfScheduledTasks                                       = 3;
  const std::array<std::pair<uint16_t, VoidFunction>, kNbrOfScheduledTasks> schedule = {{
      {1, [this]() { this->display_task1(); }},
      {2, [this]() { this->temperature_task(); }},
      {3, [this]() { this->display_task2(); }},
  }};
  for (const auto& [minor_cycle_index, task] : schedule) {
    res = _ttce.add_task(minor_cycle_index, task);
    if (!res) {
      ZPP_LOG_ERR("Cannot add task to minor cycle %d: %d", minor_cycle_index, static_cast<int>(res.error()));
      return res;
    }
  }

#if CONFIG_CPU_LOAD
  // log the CPU load once per major cycle, at the end of the last minor cycle
  res = _ttce.add_task(kNbrOfMinorCycles - 1, []() { zpp_lib::Utils::log_cpu_load(); });
  if (!res) {
    ZPP_LOG_ERR("Cannot add CPU load task: %d", static_cast<int>(res.error()));
    return res;
  }
#endif  // CONFIG_CPU_LOAD

  // initialize the task manager phase just before the first minor cycle
  _ttce.add_initial_task([this]() { this->_task_manager.initialize_phase(); });

  ZPP_LOG_DBG("Starting TTCE");
  // the call blocks until stop() is called from another thread
  _ttce.start();

  return res;
}

void BikeSystem::stop() {
  _ttce.stop();
}

zpp_lib::ZephyrResult BikeSystem::initialize() {
  // initialize the display
  auto res = _display_mutex.lock();
  if (!res) {
    ZPP_LOG_ERR("Cannot lock mutex: %d", static_cast<int>(res.error()));
    return res;
  }

  auto display_res = _bike_display.initialize();
  if (display_res) {
    _is_display_initialized = true;
  }

  res = _display_mutex.unlock();
  if (!res) {
    ZPP_LOG_ERR("Cannot unlock mutex: %d", static_cast<int>(res.error()));
    return res;
  }

  // check the display result once the mutex is unlocked
  if (!display_res) {
    ZPP_LOG_ERR("Cannot initialize display: %d", static_cast<int>(display_res.error()));
    return display_res;
  }

  // initialize the sensor device
  res = _sensor_device.initialize();
  if (!res) {
    ZPP_LOG_ERR("Sensor not present or initialization failed: %d", static_cast<int>(res.error()));
  }

  // update the speedometer and the display with the initial state of the devices
  // (or with their current state if an event already happened, since the works carry the state of the devices)
  res = _isr_work_queue.call(_gear_work);
  if (!res) {
    ZPP_LOG_ERR("Cannot submit gear work: %d", static_cast<int>(res.error()));
    return res;
  }
  res = _isr_work_queue.call(_speed_distance_work);
  if (!res) {
    ZPP_LOG_ERR("Cannot submit speed distance work: %d", static_cast<int>(res.error()));
    return res;
  }

  return {};
}

void BikeSystem::on_gear_changed(uint8_t gear, uint8_t gear_size) {
  // executed in ISR context: defer the gear change to the thread of the ISR work queue
  // the params must be set before submitting the work (they are not modified if the work is still pending)
  _gear_work.set_params(gear, gear_size);
  auto res = _isr_work_queue.call(_gear_work);
  if (!res) {
    ZPP_LOG_ERR("Cannot defer gear task: %d", static_cast<int>(res.error()));
  }
}

// The signature is imposed by GearDevice::CallbackFunction and the parameter order is fixed by _gear_work
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void BikeSystem::gear_task(uint8_t gear, uint8_t gear_size) {
  // executed upon gear change only: this is not a periodic task, so it is not registered with the task manager
  _speedometer.set_gear_size(gear_size);

  auto res = _display_mutex.lock();
  if (!res) {
    ZPP_LOG_ERR("Cannot lock mutex: %d", static_cast<int>(res.error()));
    return;
  }
  // an event may happen before the display is initialized: initialize() submits the work again in this case
  if (_is_display_initialized) {
    _bike_display.display_gear(gear);
  }
  res = _display_mutex.unlock();
  if (!res) {
    ZPP_LOG_ERR("Cannot unlock mutex: %d", static_cast<int>(res.error()));
  }
}

void BikeSystem::on_rotation_time_changed(std::chrono::milliseconds rotation_time) {
  // executed in ISR context: defer the rotation time change to the thread of the ISR work queue
  // the params must be set before submitting the work (they are not modified if the work is still pending)
  _speed_distance_work.set_params(rotation_time);
  auto res = _isr_work_queue.call(_speed_distance_work);
  if (!res) {
    ZPP_LOG_ERR("Cannot defer speed distance task: %d", static_cast<int>(res.error()));
  }
}

void BikeSystem::speed_distance_task(std::chrono::milliseconds rotation_time) {
  // executed upon rotation time change only: this is not a periodic task, so it is not registered with the task manager
  _speedometer.set_current_pedal_rotation_time(rotation_time);
}

void BikeSystem::temperature_task() {
  _task_manager.register_task_start(TaskManager::TaskType::TemperatureTaskType);

  // no need to protect access to data members (single threaded)
  zpp_lib::ZephyrResult res = _sensor_device.read_temperature(_current_temperature);
  if (!res) {
    ZPP_LOG_ERR("Cannot read temperature: %d", static_cast<int>(res.error()));
  }

  // simulate task computation by waiting for the required task computation time
  _task_manager.simulate_computation_time(TaskManager::TaskType::TemperatureTaskType, kAllowSleep);
}

void BikeSystem::on_reset() {
  // executed in ISR context: defer the reset to the thread of the ISR work queue
  auto res = _isr_work_queue.call(_reset_work);
  if (!res) {
    ZPP_LOG_ERR("Cannot defer reset task: %d", static_cast<int>(res.error()));
  }
}

void BikeSystem::reset_task() {
  // executed upon reset only: this is not a periodic task, so it is not registered with the task manager
#if CONFIG_APP_LOG_LEVEL >= CONFIG_LOG_LEVEL_INFO
  std::chrono::microseconds response_time = zpp_lib::Time::get_uptime() - _reset_device.get_press_time();
#endif  // CONFIG_APP_LOG_LEVEL >= CONFIG_LOG_LEVEL_INFO
  // reset before logging, since logging may be synchronous and would delay the reset
  _speedometer.reset();
#if CONFIG_APP_LOG_LEVEL >= CONFIG_LOG_LEVEL_INFO
  ZPP_LOG_INF("Reset task: response time is %" PRIu64 " usecs", response_time.count());
#endif  // CONFIG_APP_LOG_LEVEL >= CONFIG_LOG_LEVEL_INFO
}

void BikeSystem::display_task1() {
  _task_manager.register_task_start(TaskManager::TaskType::DisplayTask1Type);

  // the gear is displayed by gear_task() upon gear change
  const float current_speed     = _speedometer.get_current_speed();
  const float traveled_distance = _speedometer.get_traveled_distance();

  auto res = _display_mutex.lock();
  if (!res) {
    ZPP_LOG_ERR("Cannot lock mutex: %d", static_cast<int>(res.error()));
  } else {
    _bike_display.display_speed(current_speed);
    res = _display_mutex.unlock();
    if (!res) {
      ZPP_LOG_ERR("Cannot unlock mutex: %d", static_cast<int>(res.error()));
    }
  }
  res = _display_mutex.lock();
  if (!res) {
    ZPP_LOG_ERR("Cannot lock mutex: %d", static_cast<int>(res.error()));
  } else {
    _bike_display.display_distance(traveled_distance);
    res = _display_mutex.unlock();
    if (!res) {
      ZPP_LOG_ERR("Cannot unlock mutex: %d", static_cast<int>(res.error()));
    }
  }

  _task_manager.simulate_computation_time(TaskManager::TaskType::DisplayTask1Type, kAllowSleep);
}

void BikeSystem::display_task2() {
  _task_manager.register_task_start(TaskManager::TaskType::DisplayTask2Type);

  auto res = _display_mutex.lock();
  if (!res) {
    ZPP_LOG_ERR("Cannot lock mutex: %d", static_cast<int>(res.error()));
  } else {
    _bike_display.display_temperature(_current_temperature);
    res = _display_mutex.unlock();
    if (!res) {
      ZPP_LOG_ERR("Cannot unlock mutex: %d", static_cast<int>(res.error()));
    }
  }

  _task_manager.simulate_computation_time(TaskManager::TaskType::DisplayTask2Type, kAllowSleep);
}

}  // namespace bike_computer::static_scheduling_with_wq
