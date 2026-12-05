# Matches GitHub Actions ubuntu-latest for local CI reproduction
FROM ubuntu:26.04

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    qtbase5-dev qtmultimedia5-dev libqt5svg5-dev qttools5-dev qttools5-dev-tools \
    gstreamer1.0-plugins-bad gstreamer1.0-libav gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    build-essential g++ make git clang-format clang-tidy bear \
    pre-commit pre-commit-hooks libqt5test5 libasan6 liblsan0 pkg-config wget gnupg \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
