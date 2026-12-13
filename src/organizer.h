#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "dedup.h"

namespace dater {

struct AuditReport;

enum class OrganizeStatus {
  Planned,
  AlreadyOrganized,
  Conflict,
  MissingSource,
  Applied,
  Failed,
};

const char* organize_status_name(OrganizeStatus status);

struct OrganizeAction {
  std::string game;
  std::string source;
  std::string target;
  uint64_t bytes = 0;
  FixOp op = FixOp::Copy;
  ContentKey expected;
  OrganizeStatus status = OrganizeStatus::Planned;
  std::string strategy;
  std::string error;
  bool applied = false;
  bool verified = false;
};

struct OrganizePlan {
  bool enabled = false;
  std::string root;
  std::string system;
  std::vector<OrganizeAction> actions;
  size_t planned = 0;
  size_t already_organized = 0;
  size_t conflicts = 0;
  size_t missing_sources = 0;
  size_t applied = 0;
  size_t failed = 0;
  uint64_t planned_bytes = 0;
  uint64_t applied_bytes = 0;
};

// Builds a dry-run layout plan from Correct/Misnamed game results. Disc units
// are excluded, matching the read-only disc policy.
OrganizePlan plan_organize(const AuditReport& report, const std::string& root,
                           bool prefer_hardlink, bool allow_move,
                           const std::vector<std::string>* only_paths = nullptr);

// Reuses apply_fixes() for copy/hardlink/move. When `apply` is false, only
// logs the actions and leaves the filesystem untouched.
bool apply_organize(OrganizePlan& plan, bool apply, std::vector<std::string>& log,
                    std::string& error);

}  // namespace dater
