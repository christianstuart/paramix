#!/bin/bash
# This script works with Debian, Ubuntu, and derivatives.
# shellcheck disable=SC1091

# Fail if not executed with bash
if [ -z "$BASH_VERSION" ]; then
    echo "Error: This script must be called as executable: ./debian_buildenv.sh setup" >&2
    exit 1
fi

set -o pipefail

case "$1" in
    name)
        echo "No build environment name required for Debian based distros." >&2
        echo "This script installs the build dependencies via apt using the \"setup\" option." >&2
        ;;

    setup)
        # CI runners have no stdin; never let an apt or script prompt wait
        # forever in the "Install build dependencies" step.
        export DEBIAN_FRONTEND=noninteractive
        export APT_LISTCHANGES_FRONTEND=none

        # Retry and time out rather than stall. A stalled mirror has taken CI
        # runs from 20 minutes to over an hour (measured: 56 minutes), so a
        # failed fetch must surface quickly and be retried.
        APT_OPTS=(
            -o Acquire::Retries=5
            -o Acquire::http::Timeout=30
            -o Acquire::https::Timeout=30
            # Keep the .deb files so CI can cache them between runs.
            -o APT::Keep-Downloaded-Packages=true
        )

        source /etc/os-release 2>/dev/null
        case "${VERSION_CODENAME}" in
            jammy|bullseye|victoria|vera|vanessa|virginia) # <= Ubuntu 22.04.5 LTS
                PACKAGES_EXTRA=(
                    libqt6shadertools6-dev \
                    libqt6core5compat6-dev
                )
                ;;
            *)
                PACKAGES_EXTRA=(
                    qt6-shadertools-dev \
                    qt6-5compat-dev
                )
        esac

        case "${VERSION_CODENAME}" in
            jammy|noble|oracular|bullseye|bookworm|victoria|vera|vanessa|virginia|wilma|wildflower) # <= Ubuntu 24.10
                # qt6-svg-plugins not available
                ;;
            *)
                PACKAGES_EXTRA+=(
                    qt6-svg-plugins
                )
        esac

        sudo apt-get update "${APT_OPTS[@]}"

        # If jackd2 is installed as per dpkg database, install libjack-jackd2-dev.
        # This avoids a package deadlock, resulting in jackd2 being removed, and jackd1 being installed,
        # to satisfy portaudio19-dev's need for a jackd dev package. In short, portaudio19-dev needs a
        # jackd dev library, so let's give it one..
        if [ "$(dpkg-query -W -f='${Status}' jackd2 2>/dev/null | grep -c "ok installed")" -eq 1 ];
        then
            sudo apt-get install "${APT_OPTS[@]}" libjack-jackd2-dev;
        fi

        # Install a faster linker. Prefer mold, fall back to lld
        if apt-cache show mold 2>/dev/null >/dev/null;
        then
            sudo apt-get install -y --no-install-recommends "${APT_OPTS[@]}" mold
        else
            if apt-cache show lld 2>/dev/null >/dev/null;
            then
                sudo apt-get install -y --no-install-recommends "${APT_OPTS[@]}" lld
            fi
        fi

        # Check if fonts-ubuntu is available (from non-free repository)
        if apt-cache show fonts-ubuntu 2>/dev/null >/dev/null; then
            sudo apt-get install -y --no-install-recommends "${APT_OPTS[@]}" fonts-ubuntu
        else
            echo ""
            echo "WARNING: The package 'fonts-ubuntu' is not available."
            echo "This package is required for Mixxx and is located in the Debian non-free repository."
            echo ""
            echo "See also: https://wiki.debian.org/SourcesList"
            echo ""
            if [ -t 0 ] && [ -z "${CI:-}" ]; then
                read -p "Would you like to exit to manually enable 'non-free' now? (y = Exit / n = Continue without fonts): " -n 1 -r
                echo
                if [[ $REPLY =~ ^[Yy]$ ]]; then
                    echo "Please edit your /etc/apt/sources.list, run 'sudo apt update', and restart this script."
                    exit 1
                fi
            else
                echo "Non-interactive shell: continuing without 'fonts-ubuntu'."
            fi
        fi

        PACKAGES=(
            ccache
            cmake
            clazy
            clang-tidy
            debhelper
            devscripts
            docbook-to-man
            dput-ng
            fonts-open-sans
            g++
            lcov
            libavformat-dev
            libbenchmark-dev
            libchromaprint-dev
            libdistro-info-perl
            libebur128-dev
            libfaad-dev
            libfftw3-dev
            libflac-dev
            libgmock-dev
            libgtest-dev
            libgl1-mesa-dev
            libhidapi-dev
            libid3tag0-dev
            liblilv-dev
            libmad0-dev
            libmodplug-dev
            libmp3lame-dev
            libmsgsl-dev
            libopus-dev
            libopusfile-dev
            libpipewire-0.3-dev
            libportmidi-dev
            libprotobuf-dev
            libqt6opengl6-dev
            libqt6sql6-sqlite
            libqt6svg6-dev
            librubberband-dev
            libshout-idjc-dev
            libsndfile1-dev
            libsoundtouch-dev
            libspa-0.2-dev
            libsqlite3-dev
            libssl-dev
            libtag1-dev
            libudev-dev
            libupower-glib-dev
            libusb-1.0-0-dev
            libwavpack-dev
            lv2-dev
            markdown
            ninja-build
            portaudio19-dev
            protobuf-compiler
            python3-paramiko
            qtkeychain-qt6-dev
            qt6-declarative-private-dev
            qt6-base-private-dev
            qt6-multimedia-dev
            qml6-module-qt5compat-graphicaleffects
            qml6-module-qtcore
            qml6-module-qtqml-workerscript
            qml6-module-qtquick-controls
            qml6-module-qtquick-dialogs
            qml6-module-qtquick-layouts
            qml6-module-qtquick-shapes
            qml6-module-qtquick-templates
            qml6-module-qtquick-window
            qml6-module-qt-labs-qmlmodels
            qml6-module-qtquick-dialogs
            qml6-module-qt-labs-folderlistmodel
            qml6-module-qtmultimedia
            "${PACKAGES_EXTRA[@]}"
        )

        # CI does not run the lint or packaging tooling. Dropping it avoids
        # the ~50 MB LLVM/clang stack that is regularly the slowest transfer
        # from GitHub's Ubuntu mirror (one 25 MB package stalled for 276 s in
        # run 46677959719). Set PARAMIX_CI_MINIMAL=1 to enable this.
        if [ "${PARAMIX_CI_MINIMAL:-0}" = "1" ]; then
            CI_SKIP=(
                clazy
                clang-tidy
                debhelper
                devscripts
                docbook-to-man
                dput-ng
                lcov
                libdistro-info-perl
                markdown
                python3-paramiko
            )
            KEPT=()
            for pkg in "${PACKAGES[@]}"; do
                skip=0
                for drop in "${CI_SKIP[@]}"; do
                    if [ "$pkg" = "$drop" ]; then
                        skip=1
                        break
                    fi
                done
                [ "$skip" -eq 1 ] || KEPT+=("$pkg")
            done
            PACKAGES=("${KEPT[@]}")
            echo "PARAMIX_CI_MINIMAL=1: skipping ${#CI_SKIP[@]} lint/packaging packages"
        fi

        sudo apt-get install -y --no-install-recommends "${APT_OPTS[@]}" -- \
            "${PACKAGES[@]}"
        ;;
    *)
        echo "Usage: $0 [options]"
        echo ""
        echo "options:"
        echo "   help       Displays this help."
        echo "   name       Displays the name of the required build environment."
        echo "   setup      Installs the build environment."
        ;;
esac
