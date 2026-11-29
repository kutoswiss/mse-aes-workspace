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
 * @file gear_device.hpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief GearDevice header file (static scheduling with work queue)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

#pragma once

// std
#include <cstdint>
#include <functional>

// local
#include "common/constants.hpp"

// zpp_lib
#include "zpp_include/interrupt_in.hpp"
#include "zpp_include/non_copyable.hpp"
#include "zpp_include/registration_token.hpp"

namespace bike_computer::static_scheduling_with_wq {

class GearDevice : private zpp_lib::NonCopyable {
public:
  // function called in ISR context when the gear changes, with the current gear and gear size
  using CallbackFunction = std::function<void(uint8_t, uint8_t)>;

  // internal state of the device upon construction
  static constexpr uint8_t kInitialGear     = bike_computer::kMinGear;
  static constexpr uint8_t kInitialGearSize = bike_computer::kMaxGearSize - kInitialGear;

  // constructor
  explicit GearDevice(CallbackFunction on_gear_changed);

  // methods used for tests only
#if CONFIG_TEST
  // button to be held for changing the gear
  [[nodiscard]] zpp_lib::InterruptIn& get_gear_modifier_button() {
    return _button2;
  }
  [[nodiscard]] zpp_lib::InterruptIn& get_gear_down_button() {
    return _button3;
  }
  [[nodiscard]] zpp_lib::InterruptIn& get_gear_up_button() {
    return _button4;
  }
#endif  // CONFIG_TEST

private:
  // called when button3 or button4 is pressed
  void on_fall_button3();
  void on_fall_button4();

  // update the current gear and notify the change
  void set_gear(uint8_t gear);

  // data members
  // _on_gear_changed and the state are used by the button callbacks and must be declared before them
  CallbackFunction _on_gear_changed;
  // the state is accessed in ISR context only
  uint8_t _current_gear      = kInitialGear;
  uint8_t _current_gear_size = kInitialGearSize;

  // buttons
  zpp_lib::InterruptIn _button2;
  zpp_lib::InterruptIn _button3;
  zpp_lib::InterruptIn _button4;
  zpp_lib::RegistrationToken _button3_token;
  zpp_lib::RegistrationToken _button4_token;
};

}  // namespace bike_computer::static_scheduling_with_wq
