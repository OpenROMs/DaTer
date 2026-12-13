#include "dater.h"

#include <cstdlib>
#include <cstring>
#include <string>

#include "auditor.h"

namespace {

thread_local std::string g_last_error;

char* copy_string(const std::string& value) {
  char* out = static_cast<char*>(std::malloc(value.size() + 1));
  if (out == nullptr) return nullptr;
  std::memcpy(out, value.c_str(), value.size() + 1);
  return out;
}

}  // namespace

extern "C" {

const char* dater_version(void) { return DATER_VERSION; }

const char* dater_last_error(void) { return g_last_error.c_str(); }

char* dater_audit_json(const char* dat_path, const char* folder,
                       const DaTerAuditOptions* options, char** error_out) {
  if (error_out != nullptr) *error_out = nullptr;
  g_last_error.clear();
  if (dat_path == nullptr || folder == nullptr) {
    g_last_error = "dat_path and folder are required";
    if (error_out != nullptr) *error_out = copy_string(g_last_error);
    return nullptr;
  }

  dater::AuditOptions resolved;
  if (options != nullptr) {
    resolved.hash_md5 = options->hash_md5 != 0;
    resolved.hash_sha1 = options->hash_sha1 != 0;
    resolved.recursive = options->no_recursive == 0;
    resolved.threads = options->threads > 0
                           ? static_cast<unsigned>(options->threads)
                           : 0u;
  }

  dater::AuditReport report;
  std::string error;
  if (!dater::audit(dat_path, folder, resolved, report, error)) {
    g_last_error = error;
    if (error_out != nullptr) *error_out = copy_string(g_last_error);
    return nullptr;
  }
  return copy_string(dater::render_json(report));
}

void dater_free_string(char* value) { std::free(value); }

}  // extern "C"
