// Fuzz the image_tools cv::Mat <-> sensor_msgs/msg/Image type adapter (image_tools/src/
// cv_mat_sensor_msgs_image_type_adapter.cpp). This is the code a showimage-style subscriber runs on every
// Image it receives from the network: rclcpp hands the deserialized message to ROSCvMatContainer, which
// wraps msg.data in a cv::Mat using the message's own height/width/step/encoding, and republishing converts
// it back. The fuzz bytes fill every field of the message the way a remote publisher would.
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include <fuzzer/FuzzedDataProvider.h>

#include "image_tools/cv_mat_sensor_msgs_image_type_adapter.hpp"

using Adapter = rclcpp::TypeAdapter<image_tools::ROSCvMatContainer, sensor_msgs::msg::Image>;

// Encodings from sensor_msgs/image_encodings.hpp, supported by the adapter or not.
static const char * const kEncodings[] = {
  "mono8", "bgr8", "mono16", "rgba8", "bgra8", "32FC1", "rgb8", "yuv422",
  "16UC1", "8UC3", "bayer_rggb8", "rgb16", "64FC1", "nv21", "",
};

static sensor_msgs::msg::Image make_message(FuzzedDataProvider & fdp)
{
  sensor_msgs::msg::Image msg;
  msg.header.stamp.sec = fdp.ConsumeIntegral<int32_t>();
  msg.header.stamp.nanosec = fdp.ConsumeIntegral<uint32_t>();
  msg.header.frame_id = fdp.ConsumeRandomLengthString(32);
  // Dimensions are uint32 on the wire; they are drawn from a range that keeps the adapter's
  // step*rows copies under libFuzzer's 2 GB malloc limit, so allocation failures don't drown
  // out the memory-safety bugs.
  msg.height = fdp.ConsumeIntegralInRange<uint32_t>(0, 4096);
  msg.width = fdp.ConsumeIntegralInRange<uint32_t>(0, 4096);
  msg.step = fdp.ConsumeIntegralInRange<uint32_t>(0, 65536);
  msg.is_bigendian = fdp.ConsumeIntegral<uint8_t>();
  if (fdp.ConsumeBool()) {
    msg.encoding = kEncodings[fdp.ConsumeIntegralInRange<size_t>(
        0, sizeof(kEncodings) / sizeof(kEncodings[0]) - 1)];
  } else {
    msg.encoding = fdp.ConsumeRandomLengthString(16);
  }
  msg.data = fdp.ConsumeRemainingBytes<uint8_t>();
  return msg;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
  FuzzedDataProvider fdp(data, size);
  const sensor_msgs::msg::Image msg = make_message(fdp);

  // Subscription path: the middleware hands over a unique_ptr to the received message.
  try {
    image_tools::ROSCvMatContainer container(std::make_unique<sensor_msgs::msg::Image>(msg));
    sensor_msgs::msg::Image out;
    Adapter::convert_to_ros_message(container, out);
    container.get_sensor_msgs_msg_image_copy(out);
    image_tools::ROSCvMatContainer copy(container);   // deep copy (cv::Mat::clone)
    (void)copy.get_sensor_msgs_msg_image_pointer_copy();
  } catch (const std::exception &) {
    // unsupported encoding / cv::Exception: the adapter's documented rejection
  }

  // Shared-message path and TypeAdapter::convert_to_custom.
  try {
    image_tools::ROSCvMatContainer shared(std::make_shared<sensor_msgs::msg::Image>(msg));
    (void)shared.get_sensor_msgs_msg_image_pointer();
    image_tools::ROSCvMatContainer custom;
    Adapter::convert_to_custom(msg, custom);
    sensor_msgs::msg::Image out;
    Adapter::convert_to_ros_message(custom, out);
  } catch (const std::exception &) {
  }
  return 0;
}
