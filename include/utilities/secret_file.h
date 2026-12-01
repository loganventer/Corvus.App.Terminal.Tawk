#ifndef APP_UTILITIES_SECRET_FILE_H
#define APP_UTILITIES_SECRET_FILE_H

/* Replaces the file at `path` with `text` and a newline, readable by you
 * alone. It is written beside itself and renamed, so a reader never sees
 * half of it. Returns 0 on success. */
int secret_file_write(const char *path, const char *text);

/* Reads the first line of the file at `path` into `out` without its newline.
 * Returns 0 when there was a line, -1 when the file is missing or empty. */
int secret_file_read(const char *path, char *out, unsigned long size);

#endif
