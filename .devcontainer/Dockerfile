# Development container for posiflora: Go API, Angular admin and Qt 6 POS.
FROM mcr.microsoft.com/devcontainers/base:ubuntu-24.04

ENV DEBIAN_FRONTEND=noninteractive

# Go and Node are installed as devcontainer features (see devcontainer.json).
# Here we add the native toolchain and Qt 6 Widgets/Network for the POS.
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        qt6-base-dev \
        qt6-base-dev-tools \
        libgl1-mesa-dev \
        libxkbcommon-x11-0 \
        libxcb-cursor0 \
        xvfb \
    && rm -rf /var/lib/apt/lists/*
