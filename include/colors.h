#ifndef NOVAFETCH_COLORS_H
#define NOVAFETCH_COLORS_H

/* Standard 16-color ANSI palette — relies on the terminal's own theme
 * instead of hardcoded truecolor hex, so colors always match the user's
 * shell color scheme. */

#define RESET      "\x1b[0m"
#define BOLD       "\x1b[1m"

#define FG_BLACK   "\x1b[30m"
#define FG_RED     "\x1b[31m"
#define FG_GREEN   "\x1b[32m"
#define FG_YELLOW  "\x1b[33m"
#define FG_BLUE    "\x1b[34m"
#define FG_MAGENTA "\x1b[35m"
#define FG_CYAN    "\x1b[36m"
#define FG_WHITE   "\x1b[37m"
#define FG_GRAY    "\x1b[90m"

#define FG_B_RED     "\x1b[91m"
#define FG_B_GREEN   "\x1b[92m"
#define FG_B_YELLOW  "\x1b[93m"
#define FG_B_BLUE    "\x1b[94m"
#define FG_B_MAGENTA "\x1b[95m"
#define FG_B_CYAN    "\x1b[96m"
#define FG_B_WHITE   "\x1b[97m"

/* Semantic roles used throughout the output */
#define COL_FLOWER   FG_B_MAGENTA
#define COL_BOX      FG_GRAY
#define COL_HEADER   FG_B_WHITE
#define COL_LABEL    FG_B_GREEN
#define COL_VALUE    FG_WHITE
#define COL_BAR_FULL FG_GREEN
#define COL_BAR_EMPTY FG_GRAY
#define COL_NAME     BOLD FG_B_WHITE
#define COL_GREET    FG_YELLOW

#endif
