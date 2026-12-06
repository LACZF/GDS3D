#!/bin/sh
#  GDS3D, a program for viewing GDSII files in 3D.
#
#  Run the GDS3D HarmonyOS application.
#
#  Usage: ./RunHarmonyOS.sh [path/to/entry-default-signed.hap]
#
#  - Builds nothing itself; build the HAP first with:
#      devecocli build            (in harmonyos/app)
#    or open harmonyos/app in DevEco Studio.
#  - Installs the given HAP on the connected device (default: the signed
#    HAP from harmonyos/app/entry/build/default/outputs/default/).
#  - Optionally pushes techfiles/example.txt and gds/example.gds into the
#    application sandbox to replace the rawfile copies the app installed
#    on its first start.
#  - Starts the application.

APP_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/harmonyos/app" && pwd)
BUNDLE_NAME=com.example.GDS3D
HAP_FILE=$1

if [ -z "$HAP_FILE" ]; then
	HAP_FILE=$APP_DIR/entry/build/default/outputs/default/entry-default-signed.hap
fi

if [ ! -f "$HAP_FILE" ]; then
	echo "HAP not found: $HAP_FILE"
	echo "Build it first: (cd harmonyos/app && devecocli build)"
	exit 1
fi

TARGETS=$(hdc list targets 2>/dev/null | tr -d '\r' | grep -v '^\[Empty\]$' | grep -v '^$')
if [ -z "$TARGETS" ]; then
	echo "No device connected (hdc list targets is empty)."
	echo "Connect the device via USB or enable wireless debugging first."
	exit 1
fi

INSTALL_OUT=$(hdc app install "$HAP_FILE" 2>&1)
INSTALL_STATUS=$?
echo "$INSTALL_OUT"
if [ $INSTALL_STATUS -ne 0 ] || echo "$INSTALL_OUT" | grep -q "\[Fail\]"; then
	echo "Install failed"
	exit 1
fi

# Start the application
hdc shell aa start -b $BUNDLE_NAME -a EntryAbility
