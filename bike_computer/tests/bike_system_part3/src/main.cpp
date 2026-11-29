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
 * @file test_bike_system_part3.cpp
 * @author Serge Ayer <serge.ayer@hefr.ch>
 *
 * @brief Test program for the BikeSystem class (codelab part 1)
 *
 * @date 2025-07-01
 * @version 1.0.0
 ***************************************************************************/

// zephyr

// std
#include <chrono>
#include <cstdint>
#include <cstdio>

// zpp_lib
#include "zpp_include/interrupt_in.hpp"
#include "zpp_include/this_thread.hpp"
#include "zpp_include/thread.hpp"
#include "zpp_include/zpp_assert.hpp"
#include "zpp_include/zpp_log.hpp"
#include "zpp_include/zpp_test.hpp"

// bike computer
#include "common/constants.hpp"
#include "static_scheduling_with_wq/bike_system.hpp"
#include "static_scheduling_with_wq/gear_device.hpp"

ZPP_LOG_MODULE_REGISTER(bike_computer, CONFIG_APP_LOG_LEVEL);

// for ms or s literals
using std::literals::chrono_literals::operator""s;

// TODO(Student): Validate the test duration for your target platform.
// The value of TEST_DURATION_IN_MS is set in the test case configuration file (testcase.yaml) and
// can be overridden for each platform. The value should be set so that the test passes on your platform.
// It should not be below 20s for any platform.
static constexpr std::chrono::milliseconds kTestDuration(CONFIG_TEST_DURATION_IN_MS);

// test_reset_bike_system_with_wq handler function
// Using global static variables is acceptable for this test, since they
// are only used in this test and not in the BikeSystem class
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static std::chrono::microseconds s_reset_time = std::chrono::microseconds::zero();
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static zpp_lib::Event s_reset_event;
static constexpr uint32_t kResetEventFlag = (1UL << 0);
static void reset_callback() {
  s_reset_time = zpp_lib::Time::get_uptime();
  s_reset_event.set(kResetEventFlag);
}

ZPP_ZTEST(bike_system_part3, test_reset_bike_system_with_wq) {
  // create the BikeSystem instance
  bike_computer::static_scheduling_with_wq::BikeSystem bike_system;

  // run the bike system in a separate thread
  zpp_lib::Thread thread(zpp_lib::PreemptableThreadPriority::PriorityNormal, "Test BS MT");
  auto res = thread.start([&bike_system]() {
    auto res = bike_system.start();
    zpp_zassert_true(res, "Failed to start BikeSystem");
  });
  zpp_zassert_true(res, "Could not start thread");

  // let the bike system run for 10 secs
  // this will test whether scheduling is ok
  static constexpr auto kInitialTestDuration = 10s;
  zpp_lib::ThisThread::sleep_for(kInitialTestDuration);

  // test reset on BikeSystem
  bike_system.get_speedometer().set_on_reset_callback(reset_callback);

  // instantiate the reset button
  zpp_lib::InterruptIn& reset_button = bike_system.get_reset_device().get_reset_button();

  // check for reset response time
  constexpr uint8_t kNbrOfResets               = 10;
  std::chrono::microseconds last_response_time = std::chrono::microseconds::zero();
  for (uint8_t i = 0; i < kNbrOfResets; i++) {
    // reset the BikeSystem by simulating button press
    reset_button.write(zpp_lib::kPolarityPressed);

    // take time before waiting for reset
    auto start_time = zpp_lib::Time::get_uptime();

    // wait for resetCallback to be called
    s_reset_event.wait_any(kResetEventFlag);

    // get the response time and check it
    auto response_time = s_reset_time - start_time;

    // check that the response time is within the expected margin
    // cppcheck generates an internal error with 20us
    constexpr std::chrono::microseconds kMaxExpectedResponseTime(100);
    zpp_zassert_true(response_time <= kMaxExpectedResponseTime, "Response time is too long: %lld usecs", response_time.count());

    printf("Reset task: response time is %lld usecs\n", response_time.count());

    using std::literals::chrono_literals::operator""us;
    constexpr auto kMaxExpectedJitter = 31us;
    if (i > 0) {
      auto jitter = response_time - last_response_time;
      zpp_zassert_true(std::abs(jitter.count()) <= kMaxExpectedJitter.count(), "Response time jitter is too high");
    }
    last_response_time = response_time;

    // unpress the button
    reset_button.write(!zpp_lib::kPolarityPressed);

    // let the bike system run for 2 secs
    static constexpr auto kSleepDurationAfterReset = 2s;
    zpp_lib::ThisThread::sleep_for(kSleepDurationAfterReset);
  }

  // stop the bike system
  bike_system.stop();

  res = thread.join();
  zpp_zassert_true(res, "Could not join thread");
}

// state notified by the GearDevice instance under test
struct GearState {
  uint8_t gear      = 0;
  uint8_t gear_size = 0;
};

// simulate a button press followed by a button release
static void press_and_release(zpp_lib::InterruptIn& button) {
  button.write(zpp_lib::kPolarityPressed);
  button.write(!zpp_lib::kPolarityPressed);
}

// check the last state notified by the GearDevice instance
static void check_gear_state(const GearState& state, uint8_t expected_gear) {
  const uint8_t expected_gear_size = bike_computer::kMaxGearSize - expected_gear;
  zpp_zassert_equal(state.gear, expected_gear, "Gear is %u, expected %u", state.gear, expected_gear);
  zpp_zassert_equal(state.gear_size, expected_gear_size, "Gear size is %u, expected %u", state.gear_size, expected_gear_size);
}

// test_gear_device handler function
// The GearDevice callback is called synchronously by InterruptIn::write(), so there is no need to wait for events
ZPP_ZTEST(bike_system_part3, test_gear_device) {
  using bike_computer::static_scheduling_with_wq::GearDevice;

  // check initial state
  zpp_zassert_equal(GearDevice::kInitialGear, bike_computer::kMinGear, "Wrong initial gear");
  zpp_zassert_equal(GearDevice::kInitialGearSize, bike_computer::kMaxGearSize - bike_computer::kMinGear, "Wrong initial gear size");

  GearState state{.gear = GearDevice::kInitialGear, .gear_size = GearDevice::kInitialGearSize};
  GearDevice gear_device([&state](uint8_t gear, uint8_t gear_size) {
    state.gear      = gear;
    state.gear_size = gear_size;
  });

  zpp_lib::InterruptIn& modifier_button = gear_device.get_gear_modifier_button();  // button 2
  zpp_lib::InterruptIn& down_button     = gear_device.get_gear_down_button();      // button 3
  zpp_lib::InterruptIn& up_button       = gear_device.get_gear_up_button();        // button 4

  // the emulated button state is shared by all InterruptIn instances: start with all buttons released
  modifier_button.write(!zpp_lib::kPolarityPressed);
  down_button.write(!zpp_lib::kPolarityPressed);
  up_button.write(!zpp_lib::kPolarityPressed);

  uint8_t expected_gear = GearDevice::kInitialGear;

  // without button 2 pressed, the gear must not change
  press_and_release(up_button);
  check_gear_state(state, expected_gear);
  press_and_release(down_button);
  check_gear_state(state, expected_gear);

  modifier_button.write(zpp_lib::kPolarityPressed);

  // number of presses done beyond the limits
  static constexpr uint8_t kNbrOfExtraPresses = 3;

  // the gear is initially minimal: pressing down must not update it
  for (uint8_t i = 0; i < kNbrOfExtraPresses; i++) {
    press_and_release(down_button);
    check_gear_state(state, expected_gear);
  }

  // gear up until the maximum value is reached
  while (expected_gear < bike_computer::kMaxGear) {
    press_and_release(up_button);
    expected_gear++;
    check_gear_state(state, expected_gear);
  }

  // the gear is maximal: pressing up must not update it any more
  for (uint8_t i = 0; i < kNbrOfExtraPresses; i++) {
    press_and_release(up_button);
    check_gear_state(state, expected_gear);
  }

  // without button 2 pressed, the gear must not change (it could go down here)
  modifier_button.write(!zpp_lib::kPolarityPressed);
  press_and_release(down_button);
  check_gear_state(state, expected_gear);
  modifier_button.write(zpp_lib::kPolarityPressed);

  // gear down until the minimum value is reached
  while (expected_gear > bike_computer::kMinGear) {
    press_and_release(down_button);
    expected_gear--;
    check_gear_state(state, expected_gear);
  }

  // the gear is minimal: pressing down must not update it any more
  for (uint8_t i = 0; i < kNbrOfExtraPresses; i++) {
    press_and_release(down_button);
    check_gear_state(state, expected_gear);
  }

  modifier_button.write(!zpp_lib::kPolarityPressed);
}

ZPP_ZTEST_SUITE(bike_system_part3, nullptr, nullptr, nullptr, nullptr, nullptr);
