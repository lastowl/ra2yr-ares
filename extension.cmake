# SPDX-License-Identifier: BSD-4-Clause
# Ares for the native Yuri's Revenge, as a redalert2-modern engine extension (README.md).
# redalert2-modern includes this file when built with -DRA2_YR_EXTENSION=<this folder> (or -DRA2_WITH_ARES=ON
# with this folder at ../ra2yr-ares); RA2_EXT_DIR is this folder.
set(RA2_EXT_FIXUPS "${RA2_EXT_DIR}/fixups.json")
file(GLOB RA2_EXT_APPENDS "${RA2_EXT_DIR}/glue/*.inc")
file(GLOB RA2_EXT_SOURCES CONFIGURE_DEPENDS "${RA2_EXT_DIR}/src/*.cpp")
set(RA2_EXT_INCLUDE_DIRS "${RA2_EXT_DIR}/src")
# The host's Mods screen offers the per-mod Ares switch when this is defined.
set(RA2_EXT_DEFINITIONS RA2_HAVE_ARES=1)
