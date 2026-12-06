cmake_minimum_required(VERSION 3.5.0)
project(Gds3dApp)

# Build the GDS3D native module (libgds3d.so) from the shared harmonyos sources.
# From this app project the GDS3D/harmonyos directory is five levels up:
# cpp -> main -> src -> entry -> app -> harmonyos.
add_subdirectory(
	${CMAKE_CURRENT_SOURCE_DIR}/../../../../..
	${CMAKE_CURRENT_BINARY_DIR}/gds3d
)
