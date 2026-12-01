// Fuzz pendulum_control::PendulumController (pendulum_control/include/pendulum_control/
// pendulum_controller.hpp), the header-only PID controller behind pendulum_demo. Its two callbacks,
// on_sensor_message (pendulum_msgs/JointState from the motor) and on_pendulum_setpoint
// (pendulum_msgs/JointCommand from pendulum_teleop), receive messages from the network. The fuzz bytes pick
// the controller's period and PID gains and then a sequence of messages, delivered through the same
// callbacks the subscriptions call.
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>

#include <fuzzer/FuzzedDataProvider.h>

#include "pendulum_control/pendulum_controller.hpp"

using pendulum_control::PendulumController;
using pendulum_control::PIDProperties;

static PIDProperties make_pid(FuzzedDataProvider & fdp)
{
  PIDProperties pid;
  pid.p = fdp.ConsumeFloatingPoint<double>();
  pid.i = fdp.ConsumeFloatingPoint<double>();
  pid.d = fdp.ConsumeFloatingPoint<double>();
  pid.command = fdp.ConsumeFloatingPoint<double>();
  return pid;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
  FuzzedDataProvider fdp(data, size);
  try {
    PendulumController controller(
      std::chrono::nanoseconds(fdp.ConsumeIntegral<int64_t>()), make_pid(fdp));
    while (fdp.remaining_bytes() > 0) {
      switch (fdp.ConsumeIntegralInRange<int>(0, 2)) {
        case 0: {
            auto msg = std::make_shared<pendulum_msgs::msg::JointState>();
            msg->position = fdp.ConsumeFloatingPoint<double>();
            msg->velocity = fdp.ConsumeFloatingPoint<double>();
            msg->effort = fdp.ConsumeFloatingPoint<double>();
            controller.on_sensor_message(msg);
            break;
          }
        case 1: {
            auto msg = std::make_shared<pendulum_msgs::msg::JointCommand>();
            msg->position = fdp.ConsumeFloatingPoint<double>();
            controller.on_pendulum_setpoint(msg);
            break;
          }
        default:
          controller.set_pid_properties(make_pid(fdp));
          break;
      }
      if (controller.next_message_ready()) {
        volatile double position = controller.get_next_command_message().position;
        (void)position;
      }
    }
  } catch (const std::runtime_error &) {
    // NaN sensor value / NaN command / zero period: the controller's documented rejection
  }
  return 0;
}
