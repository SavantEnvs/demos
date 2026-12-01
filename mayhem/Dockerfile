# syntax=docker/dockerfile:1.7
#
# Commit image for savantenvs/demos (ROS 2 tutorial nodes). Build from the repo root:
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile --build-arg COMMIT=$(git rev-parse HEAD) -t demos .
#
# The Debian base has no rclcpp, but it packages ROS 2's IDL generators (rosidl 3.3) and OpenCV, which
# is all the fuzzed code needs: the image_tools cv::Mat <-> sensor_msgs/Image type adapter and the
# header-only pendulum controller. Their message types are generated from pinned upstream .msg files.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
        rosidl-generator-c-cpp rosidl-tools librosidl-runtime-c-cpp-dev \
        python3-yaml python3-ament-index libopencv-core-dev \
 && rm -rf /var/lib/apt/lists/*

# ROS 2 interface definitions (builtin_interfaces, std_msgs, sensor_msgs) and rclcpp's header-only
# TypeAdapter template, from pinned release tarballs (SPEC §6.2 item 19). The generated C++ message
# headers go to include/; the sources stay in src/.
ARG RCLCPP_VER=33.2.0
ARG RCLCPP_SHA256=27598b7c589fb87c9435477bea28c0fc426779108c41c7527769afebc6e2cf26
ARG COMMON_IFACES_VER=5.10.3
ARG COMMON_IFACES_SHA256=c639a184eb72e332939164c1f378dd76f87cc863293f0bb750e8fbff101d15f4
ARG RCL_IFACES_VER=2.5.2
ARG RCL_IFACES_SHA256=946f1e792e27e6b9c484134f07b5273c1903943cacd5f02e23f678737d74ba17
RUN set -eux; d=/opt/toolchains/deps/ros2-interfaces-${COMMON_IFACES_VER}; mkdir -p "$d/src" "$d/include/rclcpp" /tmp/ros-idl; \
    fetch() { curl -fsSL -o /tmp/$1.tgz "https://github.com/ros2/$1/archive/refs/tags/$2.tar.gz"; \
              echo "$3  /tmp/$1.tgz" | sha256sum -c -; mkdir -p "$d/src/$1"; \
              tar -xzf /tmp/$1.tgz --strip-components=1 -C "$d/src/$1"; rm /tmp/$1.tgz; }; \
    fetch rclcpp "$RCLCPP_VER" "$RCLCPP_SHA256"; \
    fetch common_interfaces "$COMMON_IFACES_VER" "$COMMON_IFACES_SHA256"; \
    fetch rcl_interfaces "$RCL_IFACES_VER" "$RCL_IFACES_SHA256"; \
    cp "$d/src/rclcpp/rclcpp/include/rclcpp/type_adapter.hpp" "$d/include/rclcpp/"; \
    tr() { pkg=$1; dir=$2; shift 2; mkdir -p /tmp/ros-idl/$pkg; (cd "$dir" && rosidl translate --to idl -o /tmp/ros-idl/$pkg $pkg "$@"); }; \
    tr builtin_interfaces "$d/src/rcl_interfaces/builtin_interfaces" msg/Time.msg msg/Duration.msg; \
    tr std_msgs "$d/src/common_interfaces/std_msgs" msg/Header.msg; \
    tr sensor_msgs "$d/src/common_interfaces/sensor_msgs" msg/Image.msg; \
    for p in builtin_interfaces std_msgs sensor_msgs; do \
      (cd /tmp/ros-idl && rosidl generate -o "$d/include/$p" -t cpp -I /tmp/ros-idl $p \
         $(cd /tmp/ros-idl/$p && find . -name '*.idl' | sort | sed "s|^\./|/tmp/ros-idl/$p:|")); \
    done; \
    mkdir -p "$d/idl" && cp -r /tmp/ros-idl/. "$d/idl/"; rm -rf /tmp/ros-idl; \
    ln -s "$d" /opt/toolchains/deps/ros2-interfaces; chmod -R a+rX "$d"
USER mayhem

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh — repo ships no functional tests"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
