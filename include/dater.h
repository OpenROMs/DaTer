#ifndef DATER_CORE_H
#define DATER_CORE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#  if defined(DATER_STATIC)
#    define DATER_API
#  elif defined(DATER_CORE_BUILD)
#    define DATER_API __declspec(dllexport)
#  else
#    define DATER_API __declspec(dllimport)
#  endif
#else
#  define DATER_API __attribute__((visibility("default")))
#endif

#define DATER_VERSION "0.5.0"

/* Options for dater_audit_json(). Zero-initialise the struct and override
 * what you need; `threads == 0` means one worker per CPU core. */
typedef struct DaTerAuditOptions {
  int hash_md5;      /* also compute MD5 */
  int hash_sha1;     /* also compute SHA1 */
  int no_recursive;  /* set to 1 to scan only the top folder */
  int threads;       /* worker count; 0 = one per CPU core */
} DaTerAuditOptions;

DATER_API const char* dater_version(void);

/* Most recent error for the calling thread. Never NULL. */
DATER_API const char* dater_last_error(void);

/* Runs an audit and returns a malloc'd JSON document, or NULL on failure.
 * Free the result with dater_free_string(). When `error_out` is non-NULL and
 * the call fails, it receives a malloc'd error message (also freeable with
 * dater_free_string()). `options` may be NULL for defaults. */
DATER_API char* dater_audit_json(const char* dat_path, const char* folder,
                                 const DaTerAuditOptions* options,
                                 char** error_out);

DATER_API void dater_free_string(char* value);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* DATER_CORE_H */
