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
 * @file gear_device.cpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief GearDevice implementation (static scheduling with work queue)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

#include "gear_device.hpp"

// std
#include <utility>

namespace bike_computer::static_scheduling_with_wq {

GearDevice::GearDevice(CallbackFunction on_gear_changed)
    : _on_gear_changed(std::move(on_gear_changed)), _button2(zpp_lib::InterruptIn::PinName::BUTTON2),
      _button3(zpp_lib::InterruptIn::PinName::BUTTON3), _button4(zpp_lib::InterruptIn::PinName::BUTTON4),
      _button3_token(_button3.add_callback([this]() { on_fall_button3(); })),
      _button4_token(_button4.add_callback([this]() { on_fall_button4(); })) {}

void GearDevice::on_fall_button3() {
  if (_button2.read() == zpp_lib::kPolarityPressed) {
    if (_current_gear > bike_computer::kMinGear) {
      set_gear(_current_gear - 1);
    }
  }
}

void GearDevice::on_fall_button4() {
  if (_button2.read() == zpp_lib::kPolarityPressed) {
    if (_current_gear < bike_computer::kMaxGear) {
      set_gear(_current_gear + 1);
    }
  }
}

void GearDevice::set_gear(uint8_t gear) {
  _current_gear      = gear;
  _current_gear_size = bike_computer::kMaxGearSize - gear;
  if (_on_gear_changed != nullptr) {
    _on_gear_changed(_current_gear, _current_gear_size);
  }
}

}  // namespace bike_computer::static_scheduling_with_wq
