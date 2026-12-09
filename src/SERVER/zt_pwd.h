#ifndef _ZT_PWD_H_
#define _ZT_PWD_H_

#include <stdbool.h>
#include <stddef.h>

/* yescrypt hashes are about 73 bytes. */
#define PWD_HASH_MAX_LEN 128

/* Salted one-way hash of plain into out. */
int pwd_hash(const char *plain, char *out, size_t size);

/*
 * Returns 1 on match, 0 on mismatch, ZT_RC_* (< 0) on error.
 * *legacy is set when stored is an old plaintext value, so the caller can rehash it.
 */
int pwd_verify(const char *plain, const char *stored, bool *legacy);

/* Hashes plain against a throwaway hash so a missing account takes as long as a wrong password. */
void pwd_burn(const char *plain);

#endif
