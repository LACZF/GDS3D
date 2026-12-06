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
BUNDLE_NAME=com.example.gds3dapp
HAP_FILE=$1

if [ -z "$HAP_FILE" ]; then
	HAP_FILE=$APP_DIR/entry/build/default/outputs/default/entry-default-signed.hap
fi

if [ ! -f "$HAP_FILE" ]; then
	echo "HAP not found: $HAP_FILE"
	echo "Build it first: (cd harmonyos/app && devecocli build)"
	exit 1
fi

hdc app install "$HAP_FILE" || exit 1

# Start the application
hdc shell aa start -b $BUNDLE_NAME -a EntryAbility
