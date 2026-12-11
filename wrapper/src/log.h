#pragma once
#include <windows.h>

/* The port's folder: the game's, or with a language launcher the folder above it (TarzanRevived.ini, the log, music,
   textures, test output); set before log_open. port_path makes "<port folder>\\name". */
extern char g_port_dir[MAX_PATH];
const char *port_path(const char *name);
void log_open(void);
void log_close(void);
void log_line(const char *fmt, ...);
void log_once(const char *fmt, ...);    /* log_line, but a message already written is skipped */

/* 0 = no log file, 1 = setup and problems (default), 2 = everything (tests), 3 = also every file opened */
extern int g_log_level;
#define log_debug(...) do { if (g_log_level >= 2) log_line(__VA_ARGS__); } while (0)
#define log_trace(...) do { if (g_log_level >= 3) log_line(__VA_ARGS__); } while (0)
DWORD log_ms(void);                     /* milliseconds since the log was opened */

/* Formats into a small rotating set of thread-local buffers, so several results can sit in one log_line call. */
const char *fmt(const char *f, ...);
const char *fmt_guid(const GUID *g);
const char *fmt_rect(const RECT *r);
