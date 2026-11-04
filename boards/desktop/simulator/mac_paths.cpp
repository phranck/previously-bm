/**
 * @file mac_paths.cpp
 * @brief What Previous's `paths.c` asks of its Mac front end, for the
 *        simulator on a Mac.
 *
 * On `__APPLE__`, Previous's `paths.c` takes the folder for screenshots from
 * its Mac front end (`src/gui-osx/paths.m`), which the simulator doesn't
 * build. None leaves them in the folder Previous runs in.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifdef __APPLE__

extern "C" {

/**
 * @brief The folder for Previous's screenshots.
 * @return `nullptr`, none, and `Paths_Init()` in Previous's `paths.c` then
 *         takes the folder Previous runs in.
 */
char *Paths_GetMacScreenShotDir();

char *Paths_GetMacScreenShotDir() { return nullptr; }

}  // extern "C"

#endif
