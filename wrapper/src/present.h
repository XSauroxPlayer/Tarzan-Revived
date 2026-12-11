#pragma once
#include <windows.h>

void present_config(const char *ini);
void present_install_hooks(HMODULE exe);
BOOL present_capture_mouse(void);
void input_install_hooks(HMODULE exe, const char *ini);
BOOL test_muted(void);                /* tests: TZW_MUTE=1, no sound */
BOOL input_testing(void);              /* tests: scripted keys (TZW_TEST_KEYS) instead of the keyboard */

/* Replaces the address of an imported function in mod's import table; *orig gets the old one. */
void hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig);
