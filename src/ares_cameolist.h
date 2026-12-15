// SPDX-License-Identifier: BSD-4-Clause
// Unlimited cameos (ares_cameolist.cpp): the calls sidebar.cpp makes. Apart from ares_hooks.h because they name
// SidebarClass's nested types, which only sidebar.h declares.
// Copyright (c) 2008+, All Ares Contributors.
#ifndef ARES_CAMEOLIST_H
#define ARES_CAMEOLIST_H
#include "sidebar.h"

namespace ares {
SidebarClass::StripClass::BuildType &strip_buildable(SidebarClass::StripClass *strip, int index);
int strip_capacity(SidebarClass::StripClass const *strip);
void strip_clear(SidebarClass::StripClass *strip);
int strip_scan_count(SidebarClass::StripClass const *strip);
}  // namespace ares
#endif
