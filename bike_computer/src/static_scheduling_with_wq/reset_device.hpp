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
 * @file reset_device.hpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief ResetDevice header file (static scheduling with work queue)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

#pragma once

// std
#include <chrono>
#include <functional>

// zpp_lib
#include "zpp_include/interrupt_in.hpp"
#include "zpp_include/non_copyable.hpp"
#include "zpp_include/registration_token.hpp"

namespace bike_computer::static_scheduling_with_wq {

class ResetDevice : private zpp_lib::NonCopyable {
public:
  // function called in ISR context when the reset button is pressed
  using CallbackFunction = std::function<void()>;

  // constructor
  explicit ResetDevice(CallbackFunction on_reset);

  // for computing the response time
  std::chrono::microseconds get_press_time();

  // methods used for tests only
#if CONFIG_TEST
  [[nodiscard]] zpp_lib::InterruptIn& get_reset_button() {
    return _button1;
  }
#endif  // CONFIG_TEST

private:
  // called when one of the buttons is pressed
  void on_fall_button1();

  // data members
  // _on_reset and _press_time are used by the button callback and must be declared before it
  CallbackFunction _on_reset;
  std::chrono::microseconds _press_time{std::chrono::microseconds::zero()};
  zpp_lib::InterruptIn _button1;
  zpp_lib::RegistrationToken _button1_token;
};

}  // namespace bike_computer::static_scheduling_with_wq
