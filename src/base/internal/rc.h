#ifndef RC_H
#define RC_H

/*
 * rc.c
 */

#include "include/runtime_config.h"

/*
 * The following is for internal use (ie driver) only
 */
#define NUM_CONFIG_STRS (RC_LAST_CONFIG_STR - RC_BASE_CONFIG_STR + 1)
#define NUM_CONFIG_INTS (RC_LAST_CONFIG_INT - RC_BASE_CONFIG_INT + 1)

// How many external cmds are supported.
constexpr int g_num_external_cmds = 100;
extern char* external_cmd[g_num_external_cmds];

void config_init();

/* Runtime bounds for a config slot that set_config() may change. Returns false
 * when the slot is not runtime settable: unknown slots, startup-only hash table
 * sizes and values with a hard-coded range that set_config() must not move. */
bool runtime_config_int_bounds(int slot, int* min_value, int* max_value);
void read_config(const char*);
void print_rc_table();

extern int config_int[NUM_CONFIG_INTS];
extern char* config_str[NUM_CONFIG_STRS];

#define CONFIG_STR(x) config_str[(x) - RC_BASE_CONFIG_STR]
#define CONFIG_INT(x) config_int[(x) - RC_BASE_CONFIG_INT]

#endif
