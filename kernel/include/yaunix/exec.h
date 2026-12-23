#ifndef YAUNIX_EXEC_H
#define YAUNIX_EXEC_H

#define EXEC_MAX_ARGS 8

/* Load the program at path in the RAM filesystem, give it argv on its stack and
 * run it until it exits or is killed. Returns its exit status (0 to 255; a kill
 * is 0x80 | vector >> 8), or a negative errno: -ENOENT, -ENOEXEC (not a file in
 * the RAM filesystem or not an acceptable executable), -ENOMEM, -E2BIG. */
int exec_run(const char *path, int argc, const char *const *argv);

#endif
