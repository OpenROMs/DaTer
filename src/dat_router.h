#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "auditor.h"

namespace dater {

struct DatRouteSummary {
  std::string path;
  std::string name;
  size_t matched = 0;
  size_t misnamed = 0;
  size_t bad = 0;
  size_t missing = 0;
  size_t routed = 0;
};

struct AmbiguousRoute {
  std::string path;
  std::vector<std::string> candidates;
  std::string platform_hint;
};

struct HintResolvedRoute {
  std::string path;
  std::string dat;
  std::string platform_hint;
};

struct RoutingReport {
  std::vector<DatRouteSummary> dats;
  std::vector<AmbiguousRoute> ambiguous;
  std::vector<HintResolvedRoute> hint_resolved;
  std::vector<std::string> unmatched;
  size_t routed = 0;
};

struct MultiAuditReport {
  std::string dat_dir;
  std::string folder;
  AuditOptions options;
  unsigned threads_used = 1;
  std::vector<AuditReport> reports;
  std::vector<std::vector<std::string>> routed_paths_by_dat;
  RoutingReport routing;
  OrganizePlan organize;
};

bool audit_multi(const std::string& dat_dir, const std::string& folder,
                 const AuditOptions& options, MultiAuditReport& report,
                 std::string& error);

void plan_multi_organize(MultiAuditReport& report, const std::string& root,
                         bool prefer_hardlink, bool allow_move);
bool apply_multi_organize(MultiAuditReport& report, bool apply,
                          std::vector<std::string>& log, std::string& error);

std::string render_multi_text(const MultiAuditReport& report);
std::string render_multi_json(const MultiAuditReport& report);

}  // namespace dater
