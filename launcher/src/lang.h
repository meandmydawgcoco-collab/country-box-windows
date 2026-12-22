// Country-Box Windows: the launcher's languages (issue #4): English, and Simplified Chinese from lang_zh.inc. The screens
// keep their English text; the functions that draw and measure it (ui.cpp: text_at, text_size, button, toast) ask tr().
#pragma once
#include <string>

// "auto" (the system's language), "en" or "zh". CB_LAUNCHER_LANG overrides it for one run. Chinese needs a font of the
// system that has it: without one the launcher stays in English.
void lang_set(const std::string &choice);
bool lang_zh();            // Chinese is shown now
bool lang_zh_possible();   // a font for it is there

// The text in the chosen language; one that has no translation (file names, tool output, notes) comes back as it is.
std::string tr(const std::string &english);
