# syntax=docker/dockerfile:1
# Build environment of the main KetupaView AppImage: Ubuntu 24.04 with its own
# apt packages for the compiler and every library. No conda, no vcpkg.
# Only two things are newer than the distribution provides:
#   - Qt 6.12 (Ubuntu 24.04 has 6.4), as Qt's official prebuilt SDK;
#   - CMake 3.31 (Ubuntu 24.04 has 3.28; the application and KDE Frameworks
#     6.31 require 3.30), from PyPI.
# The resulting AppImage targets the Ubuntu 24.04 baseline (glibc 2.39).
#
# Build context: this directory. build.sh builds the image and runs
# build-appimage-in-container.sh in it with the source tree mounted.

FROM ubuntu:24.04 AS qt-sdk
ENV DEBIAN_FRONTEND=noninteractive \
    QT_ROOT=/opt/qt/6.12.0/gcc_64 \
    QT_QPA_PLATFORM=offscreen \
    APPIMAGE_EXTRACT_AND_RUN=1
ENV PATH="/opt/ci-tools/bin:/opt/qt/6.12.0/gcc_64/bin:$PATH"

# Toolchain, the application's libraries and the host libraries Qt's SDK
# links. Ubuntu's libzip and OpenJPEG CMake packages refer to their
# command-line programs and refuse to load without them (zipcmp, zipmerge,
# ziptool, libopenjp2-tools, libopenjpip*); none of these is bundled.
# libheif-plugin-libde265 is libheif's HEVC decoder, which Ubuntu loads as a
# plugin. libcups2t64 is linked by Qt's CUPS print plugin, which linuxdeploy
# deploys with Qt Print Support (needed by the KDE EPS image plugin).
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates curl git build-essential pkg-config ninja-build \
    python3 python3-venv \
    xz-utils unzip zip tar file binutils patchelf desktop-file-utils \
    libarchive-dev libzip-dev zipcmp zipmerge ziptool \
    libraw-dev liblcms2-dev libopenjp2-7-dev libopenjp2-tools \
    libopenjpip7 libopenjpip-dec-server libopenjpip-server \
    libwebp-dev libheif-dev libde265-dev libheif-plugin-libde265 \
    zlib1g-dev \
    libgl-dev libegl-dev libopengl-dev libvulkan-dev \
    libx11-dev libx11-xcb-dev libxext-dev libxrandr-dev \
    libxkbcommon-dev libxkbcommon-x11-0 \
    libxcb1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 \
    libxcb-randr0 libxcb-render-util0 libxcb-render0 libxcb-shape0 \
    libxcb-shm0 libxcb-sync1 libxcb-util1 libxcb-xfixes0 libxcb-xkb1 \
    libfontconfig1 libfreetype6 libglib2.0-0t64 libdbus-1-3 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 \
    libpulse0 libcups2t64 fontconfig fonts-dejavu-core \
    && rm -rf /var/lib/apt/lists/* \
    && test "$(getconf GNU_LIBC_VERSION)" = "glibc 2.39"

RUN python3 -m venv /opt/ci-tools \
    && pip install --no-cache-dir 'cmake==3.31.10' 'aqtinstall==3.3.0' \
    && cmake --version

# Qt Tools, translations and the Wayland client plugin are part of Qt Base.
# qtmultimedia brings Qt's own LGPL FFmpeg libraries.
# Archives come from one fixed mirror: download.qt.io redirects each file to a
# geo-selected mirror, and one of them answered parallel downloads with the
# same non-archive body for every file (checksum errors on every retry). aqt
# still fetches every SHA-256 from download.qt.io (its trusted_mirrors
# default), so a bad mirror fails the build, never taints it.
ARG QT_ARCHIVE_MIRROR=https://ftp.fau.de/qtproject/
RUN aqt install-qt linux desktop 6.12.0 linux_gcc_64 \
      --base "${QT_ARCHIVE_MIRROR}" \
      -O /opt/qt -m qtimageformats qtmultimedia \
    && test -x "$QT_ROOT/bin/qmake"

COPY check-qt-sdk.sh /usr/local/bin/check-qt-sdk.sh
RUN chmod 755 /usr/local/bin/check-qt-sdk.sh \
    && /usr/local/bin/check-qt-sdk.sh

FROM qt-sdk AS appimage-builder
ARG BUILD_JOBS=4
ENV CMAKE_BUILD_PARALLEL_LEVEL="${BUILD_JOBS}" \
    KETUPAVIEW_BUILD_JOBS="${BUILD_JOBS}"
WORKDIR /workspace
CMD ["/bin/bash"]
