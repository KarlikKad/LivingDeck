# Build environment for the AppImage.
# Ubuntu 22.04 (glibc 2.35) keeps the result runnable on current distros: a program built against
# an older glibc runs on newer ones, but not the other way round.
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build pkg-config \
        libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev nlohmann-json3-dev \
        fonts-dejavu-core \
        wget curl ca-certificates file patchelf desktop-file-utils squashfs-tools libfuse2 \
        appstream zsync \
    && rm -rf /var/lib/apt/lists/*

# linuxdeploy collects the libraries the program needs into the AppImage; its appimage plugin
# creates the final file. Both are themselves AppImages, hence APPIMAGE_EXTRACT_AND_RUN (no FUSE
# inside Docker). The "continuous" releases are the upstream-recommended download.
RUN wget -q -O /usr/local/bin/linuxdeploy \
        https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \
 && wget -q -O /usr/local/bin/linuxdeploy-plugin-appimage \
        https://github.com/linuxdeploy/linuxdeploy-plugin-appimage/releases/download/continuous/linuxdeploy-plugin-appimage-x86_64.AppImage \
 && chmod +x /usr/local/bin/linuxdeploy /usr/local/bin/linuxdeploy-plugin-appimage

ENV APPIMAGE_EXTRACT_AND_RUN=1
