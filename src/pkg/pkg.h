#ifndef SC_PKG_PKG_H
#define SC_PKG_PKG_H

/*
 * Top-level `safec23 pkg <subcommand>` entry point:
 *   init, fetch, verify, check, build.
 */

#include "driver/options.h"

#include <stdio.h>

/* Executes the parsed `safec23 pkg ...` command. Returns process exit status
 * (0 on success, non-zero on error). */
int sc_pkg_run(const ScDriverOptions *options, FILE *out, FILE *err);

#endif /* SC_PKG_PKG_H */
