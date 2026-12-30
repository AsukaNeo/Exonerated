/*
 * Where Exonerated keeps its files on Linux: everything in one folder, as in
 * the Windows download.
 *
 *   exonerated.ini, mkb.ini   settings
 *   game/                     the unpacked disc
 *   saves/                    the saves ([game] saves in the ini, or RECOMP_SAVE_DIR)
 *   data/                     partition images and caches; can be deleted ([game] data)
 *   shadercache/              can be deleted
 *   xbox_kernel.log, logs/    this play's log and the last 20
 *   screenshots/
 */
#ifndef DR_HOME_POSIX_H
#define DR_HOME_POSIX_H

#include <stddef.h>

/* That folder: the program's own, or ~/.local/share/exonerated where it is
 * read only (an AppImage, /usr). RECOMP_HOME_DIR names another. */
void dr_home_dir(char *out, size_t n);

/* The program's own folder, writable or not. 0 if it isn't known. */
int dr_program_dir(char *out, size_t n);

/* Makes the folders, moves into home, and hands the places to the toolkit;
 * data gets the data folder. Call it once the game is found and RECOMP_INI
 * is set. 0 if home can't be written or its path is too long. */
int dr_home_setup(const char *home, const char *game_dir, char *data, size_t n);

#endif /* DR_HOME_POSIX_H */
