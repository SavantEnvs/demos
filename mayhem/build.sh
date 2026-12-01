#!/usr/bin/env bash
#
# mayhem/build.sh — build the demos fuzz targets and the known-answer oracle.
#
# There is no ROS 2 install (no rclcpp/colcon) in the image, so this does not run colcon. It compiles the
# repo's own code that the targets fuzz, against message headers generated with Debian's rosidl:
#   - image_tools/src/cv_mat_sensor_msgs_image_type_adapter.cpp (+ OpenCV core)
#   - pendulum_control/include (header-only), with pendulum_msgs generated here from pendulum_msgs/msg/*.msg
# builtin_interfaces/std_msgs/sensor_msgs headers and rclcpp/type_adapter.hpp come from the Dockerfile's
# pinned cache under /opt/toolchains/deps/ros2-interfaces. Outputs go to mayhem/build/ (gitignored) and
# the binaries to /mayhem/.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${ROS_DEPS:=/opt/toolchains/deps/ros2-interfaces}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
B="$SRC/mayhem/build"
mkdir -p "$B"

# 1) pendulum_msgs: .msg -> .idl -> C++ message headers (rosidl, offline).
rm -rf "$B/idl" "$B/gen"
mkdir -p "$B/idl/pendulum_msgs" "$B/gen"
(cd pendulum_msgs && rosidl translate --to idl -o "$B/idl/pendulum_msgs" pendulum_msgs \
   msg/JointCommand.msg msg/JointState.msg msg/RttestResults.msg)
(cd "$B/idl" && rosidl generate -o "$B/gen/pendulum_msgs" -t cpp -I "$ROS_DEPS/idl" -I "$B/idl" pendulum_msgs \
   "$B/idl/pendulum_msgs:msg/JointCommand.idl" "$B/idl/pendulum_msgs:msg/JointState.idl" \
   "$B/idl/pendulum_msgs:msg/RttestResults.idl")

INC=(-I"$SRC/image_tools/include" -I"$SRC/pendulum_control/include" -I"$B/gen"
     -I"$ROS_DEPS/include" -I/usr/include/rosidl_runtime_cpp -I/usr/include/rosidl_runtime_c
     -I/usr/include/rosidl_typesupport_interface -I/usr/include/opencv4)
CXXSTD=-std=c++20
CV_LIBS=(-lopencv_core)
ADAPTER="$SRC/image_tools/src/cv_mat_sensor_msgs_image_type_adapter.cpp"

# 2) Fuzz build: the project source with the sanitizers, then each harness twice (libFuzzer + standalone).
FZ=($SANITIZER_FLAGS $DEBUG_FLAGS)
$CXX $CXXSTD "${FZ[@]}" "${INC[@]}" -c "$ADAPTER" -o "$B/adapter_fuzz.o"
$CXX "${FZ[@]}" -c "$SRC/mayhem/lsan_off.cc" -o "$B/lsan_off.o"
$CC "${FZ[@]}" -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"
for h in fuzz_image_type_adapter fuzz_pendulum_controller; do
  extra=()
  [ "$h" = fuzz_image_type_adapter ] && extra=("$B/adapter_fuzz.o" "${CV_LIBS[@]}")
  $CXX $CXXSTD "${FZ[@]}" $LIB_FUZZING_ENGINE "${INC[@]}" "$SRC/mayhem/harnesses/$h.cpp" \
    "$B/lsan_off.o" "${extra[@]}" -o "/mayhem/$h"
  $CXX $CXXSTD "${FZ[@]}" "${INC[@]}" "$SRC/mayhem/harnesses/$h.cpp" "$B/standalone_main.o" \
    "$B/lsan_off.o" "${extra[@]}" -o "/mayhem/$h-standalone"
done

# 3) Oracle: the known-answer test, built with normal flags (no sanitizers).
$CXX $CXXSTD -O1 $COVERAGE_FLAGS "${INC[@]}" "$SRC/mayhem/tests/demos_selftest.cpp" "$ADAPTER" \
  "${CV_LIBS[@]}" -o "$B/demos_selftest"
