// Known-answer tests for the code the fuzz targets reach: the image_tools cv::Mat type adapter and the
// pendulum PID controller. Upstream's own tests (launch tests over a live ROS graph) need a full ROS 2
// install, which this image does not have. Prints one "PASS <name>" / "FAIL <name>" line per test.
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "image_tools/cv_mat_sensor_msgs_image_type_adapter.hpp"
#include "pendulum_control/pendulum_controller.hpp"

using Adapter = rclcpp::TypeAdapter<image_tools::ROSCvMatContainer, sensor_msgs::msg::Image>;
static int failures = 0;

static void check(const char * name, bool ok)
{
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
  if (!ok) {failures++;}
}

static sensor_msgs::msg::Image image(const std::string & enc, uint32_t h, uint32_t w, uint32_t step)
{
  sensor_msgs::msg::Image m;
  m.encoding = enc; m.height = h; m.width = w; m.step = step;
  m.header.frame_id = "cam"; m.header.stamp.sec = 42;
  for (uint32_t i = 0; i < h * step; i++) {m.data.push_back(static_cast<uint8_t>(i + 1));}
  return m;
}

static bool throws(const std::string & enc)
{
  try {
    image_tools::ROSCvMatContainer c(std::make_unique<sensor_msgs::msg::Image>(image(enc, 1, 1, 4)));
    sensor_msgs::msg::Image out;
    Adapter::convert_to_ros_message(c, out);
  } catch (const std::runtime_error &) {
    return true;
  }
  return false;
}

int main()
{
  {
    image_tools::ROSCvMatContainer c(std::make_unique<sensor_msgs::msg::Image>(image("mono8", 2, 3, 3)));
    const cv::Mat & m = c.cv_mat();
    check("mono8_dims", m.rows == 2 && m.cols == 3 && m.type() == CV_8UC1);
    check("mono8_pixel", m.at<uint8_t>(1, 2) == 6 && m.at<uint8_t>(0, 0) == 1);
    check("container_owning_flag", !c.is_owning() && c.header().frame_id == "cam");
    sensor_msgs::msg::Image out;
    Adapter::convert_to_ros_message(c, out);
    check("mono8_roundtrip", out.encoding == "mono8" && out.step == 3 && out.height == 2 &&
      out.width == 3 && out.data == std::vector<uint8_t>({1, 2, 3, 4, 5, 6}) &&
      out.header.stamp.sec == 42);
  }
  {
    image_tools::ROSCvMatContainer c(std::make_shared<sensor_msgs::msg::Image>(image("rgb8", 1, 2, 6)));
    sensor_msgs::msg::Image out = *c.get_sensor_msgs_msg_image_pointer_copy();
    check("rgb8_becomes_bgr8", out.encoding == "bgr8" && out.data.size() == 6 && out.data[5] == 6);
    check("shared_pointer_kept", c.get_sensor_msgs_msg_image_pointer() != nullptr);
  }
  {
    image_tools::ROSCvMatContainer c(std::make_unique<sensor_msgs::msg::Image>(image("mono16", 1, 2, 4)));
    check("mono16_type", c.cv_mat().type() == CV_16SC1 && c.cv_mat().cols == 2);
    image_tools::ROSCvMatContainer custom;
    Adapter::convert_to_custom(image("bgra8", 1, 1, 4), custom);
    check("convert_to_custom_bgra8", custom.cv_mat().type() == CV_8UC4 &&
      custom.cv_mat().at<cv::Vec4b>(0, 0)[3] == 4);
  }
  check("unsupported_encoding_throws", throws("bayer_rggb8"));
  check("yuv422_not_republishable", throws("yuv422"));
  check("rgba8_ok", !throws("rgba8"));

  {
    pendulum_control::PIDProperties pid;  // p=1, i=0, d=0, command=pi/2
    pendulum_control::PendulumController ctl(std::chrono::milliseconds(1), pid);
    auto s = std::make_shared<pendulum_msgs::msg::JointState>();
    s->position = 0.5;
    ctl.on_sensor_message(s);
    check("pid_p1", ctl.next_message_ready() &&
      std::fabs(ctl.get_next_command_message().position - M_PI / 2) < 1e-9);
    pid.p = 2;
    ctl.set_pid_properties(pid);
    ctl.on_sensor_message(s);
    check("pid_p2", std::fabs(ctl.get_next_command_message().position - (0.5 + 2 * (M_PI / 2 - 0.5))) < 1e-9);
    pid.p = 100;
    ctl.set_pid_properties(pid);
    ctl.on_sensor_message(s);
    check("pid_clamp_pi", ctl.get_next_command_message().position == M_PI);
    auto cmd = std::make_shared<pendulum_msgs::msg::JointCommand>();
    cmd->position = 0.25;
    ctl.on_pendulum_setpoint(cmd);
    check("setpoint", ctl.get_command() == 0.25 && ctl.messages_received == 3);
    bool nan_throws = false;
    s->position = NAN;
    try {ctl.on_sensor_message(s);} catch (const std::runtime_error &) {nan_throws = true;}
    check("nan_sensor_throws", nan_throws);
  }
  return failures == 0 ? 0 : 1;
}
