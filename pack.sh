#!/usr/bin/env bash
set -e

APP_NAME="shield_remote"
BUILD_DIR="build"
OUTPUT_DIR="dist"
PACKAGE_NAME="${APP_NAME}.vmupack"

echo "=== Packaging VMU Pro App using Official Packer ==="

mkdir -p "${OUTPUT_DIR}"

if [ ! -f "${BUILD_DIR}/${APP_NAME}.elf" ]; then
    echo "Error: ${BUILD_DIR}/${APP_NAME}.elf not found!"
    exit 1
fi

# Clone the official VMUPro SDK for the official packer and verified assets
SDK_DIR=$(mktemp -d)
git clone --depth 1 https://github.com/AppCakeLtd/vmupro-sdk.git "${SDK_DIR}"

if [ -f "${SDK_DIR}/requirements.txt" ]; then
    pip3 install -r "${SDK_DIR}/requirements.txt" || true
fi

# Use official 76x76 icon from SDK if not already in the repository
if [ ! -f "icon.bmp" ]; then
    if [ -f "${SDK_DIR}/examples/minimal/icon.bmp" ]; then
        cp "${SDK_DIR}/examples/minimal/icon.bmp" ./icon.bmp
    elif [ -f "${SDK_DIR}/examples/hello_world/icon.bmp" ]; then
        cp "${SDK_DIR}/examples/hello_world/icon.bmp" ./icon.bmp
    fi
fi

# Stage app.elf
cp "${BUILD_DIR}/${APP_NAME}.elf" ./app.elf

# Run official VMUPro packer tool
python3 "${SDK_DIR}/tools/packer/packer.py" --projectdir . --appname "${APP_NAME}" --meta metadata.json --icon icon.bmp

# Clean up and move generated package to dist/
rm -f ./app.elf
rm -rf "${SDK_DIR}"

if [ -f "${PACKAGE_NAME}" ]; then
    mv "${PACKAGE_NAME}" "${OUTPUT_DIR}/"
fi

echo "Successfully generated: ${OUTPUT_DIR}/${PACKAGE_NAME}"
