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
 * @file pedal_device.hpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief PedalDevice header file (static scheduling with work queue)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

#pragma once

// std
#include <chrono>
#include <functional>

// local
#include "common/constants.hpp"

// zpp_lib
#include "zpp_include/interrupt_in.hpp"
#include "zpp_include/non_copyable.hpp"
#include "zpp_include/registration_token.hpp"

namespace bike_computer::static_scheduling_with_wq {

class PedalDevice : private zpp_lib::NonCopyable {
public:
  // function called in ISR context when the pedal rotation time changes, with the current rotation time
  using CallbackFunction = std::function<void(std::chrono::milliseconds)>;

  // internal state of the device upon construction
  static constexpr std::chrono::milliseconds kInitialRotationTime = bike_computer::kInitialPedalRotationTime;

  // constructor
  explicit PedalDevice(CallbackFunction on_rotation_time_changed);

private:
  // called when button3 or button4 is pressed
  void on_fall_button3();
  void on_fall_button4();

  // private methods
  void increase_rotation_speed();
  void decrease_rotation_speed();
  // update the current rotation time and notify the change
  void set_rotation_time(std::chrono::milliseconds rotation_time);

  // data members
  // _on_rotation_time_changed and the state are used by the button callbacks and must be declared before them
  CallbackFunction _on_rotation_time_changed;
  // the state is accessed in ISR context only
  std::chrono::milliseconds _rotation_time = kInitialRotationTime;

  // buttons
  zpp_lib::InterruptIn _button2;
  zpp_lib::InterruptIn _button3;
  zpp_lib::InterruptIn _button4;
  zpp_lib::RegistrationToken _button3_token;
  zpp_lib::RegistrationToken _button4_token;
};

}  // namespace bike_computer::static_scheduling_with_wq
