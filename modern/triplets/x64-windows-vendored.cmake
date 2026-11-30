set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
# No installed Windows SDK: use the INCLUDE/LIB/PATH prepared by build-x64.ps1 from -WindowsSdkDir (KOTOR_WINSDK).
set(VCPKG_LOAD_VCVARS_ENV OFF)
set(VCPKG_ENV_PASSTHROUGH_UNTRACKED INCLUDE LIB LIBPATH KOTOR_WINSDK)
# Release only: halves build time; engine is built Release.
set(VCPKG_BUILD_TYPE release)
# vcpkg's sanitized PATH hides the vendored SDK tools; point CMake at them directly.
set(_sdkbin "$ENV{KOTOR_WINSDK}/microsoft.windows.sdk.cpp.10.0.26100.4948/c/bin/10.0.26100.0/x64")
set(VCPKG_CMAKE_CONFIGURE_OPTIONS "-DCMAKE_RC_COMPILER=${_sdkbin}/rc.exe" "-DCMAKE_MT=${_sdkbin}/mt.exe")
