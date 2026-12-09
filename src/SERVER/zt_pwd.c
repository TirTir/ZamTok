#include "zt_inc.h"

#include <crypt.h>

#define PWD_PREFIX "$y$" /* yescrypt */

static bool pwd_equal(const char *a, const char *b)
{
	size_t la = strlen(a);
	size_t lb = strlen(b);
	size_t n = la > lb ? la : lb;
	unsigned char diff = (unsigned char)(la != lb);
	size_t i;

	/* Constant time over the longer string, so timing does not leak the match length. */
	for (i = 0; i < n; i++)
		diff |= (unsigned char)((i < la ? a[i] : 0) ^ (i < lb ? b[i] : 0));
	return diff == 0;
}

int pwd_hash(const char *plain, char *out, size_t size)
{
	char setting[CRYPT_GENSALT_OUTPUT_SIZE];
	struct crypt_data *data;
	const char *hash;
	int rc = ZT_RC_FAIL;

	if (plain == NULL || out == NULL || size == 0)
		return ZT_RC_ARG_INVALID;

	/* NULL entropy: libxcrypt reads it from the OS. */
	if (crypt_gensalt_rn(PWD_PREFIX, 0, NULL, 0, setting, sizeof(setting)) == NULL) {
		LOG_MSG("[pwd] gensalt fail <%d:%s>\n", errno, strerror(errno));
		return ZT_RC_FAIL;
	}

	data = calloc(1, sizeof(*data));
	if (data == NULL)
		return ZT_RC_FAIL;

	hash = crypt_rn(plain, setting, data, (int)sizeof(*data));
	if (hash == NULL || hash[0] != '$')
		LOG_MSG("[pwd] hash fail <%d:%s>\n", errno, strerror(errno));
	else if (strlen(hash) >= size)
		LOG_MSG("[pwd] hash fail: output buffer too small\n");
	else {
		snprintf(out, size, "%s", hash);
		rc = ZT_RC_OK;
	}

	explicit_bzero(data, sizeof(*data));
	free(data);
	return rc;
}

int pwd_verify(const char *plain, const char *stored, bool *legacy)
{
	struct crypt_data *data;
	const char *hash;
	int match;

	if (plain == NULL || stored == NULL || legacy == NULL)
		return ZT_RC_ARG_INVALID;

	/*
	 * Values saved before hashing are plaintext. Only our own prefix counts as a hash:
	 * older libxcrypt accepts any two-char string as a DES salt.
	 */
	*legacy = strncmp(stored, PWD_PREFIX, strlen(PWD_PREFIX)) != 0 ||
		  crypt_checksalt(stored) != CRYPT_SALT_OK;
	if (*legacy)
		return pwd_equal(plain, stored) ? 1 : 0;

	data = calloc(1, sizeof(*data));
	if (data == NULL)
		return ZT_RC_FAIL;

	hash = crypt_rn(plain, stored, data, (int)sizeof(*data));
	match = hash != NULL && pwd_equal(hash, stored);

	explicit_bzero(data, sizeof(*data));
	free(data);
	return match ? 1 : 0;
}

void pwd_burn(const char *plain)
{
	static char dummy[PWD_HASH_MAX_LEN];
	bool legacy;

	if (dummy[0] == '\0' && pwd_hash("zamtok-dummy", dummy, sizeof(dummy)) != ZT_RC_OK)
		return;
	(void)pwd_verify(plain ? plain : "", dummy, &legacy);
}
