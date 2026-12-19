#pragma once

#include <QString>
#include <QVector>

namespace dater_gui {

// Mirrors DaTer's SetStatus labels. Do not invent new status names here.
enum class SetStatus { Correct, Misnamed, Bad, Missing };

struct AuditRow {
  SetStatus status = SetStatus::Missing;
  QString game;
  QString system;
  int files = 1;
  QString path;
  QString expected;
  QString suggested;
  QString crc;
  QString sha1;
  QString md5;
  QString size;
  QString detail;
};

QString statusName(SetStatus status);
QString statusKey(SetStatus status);
QVector<AuditRow> demoRows();

}  // namespace dater_gui
