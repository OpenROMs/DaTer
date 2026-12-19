#include "audit_model.h"

namespace dater_gui {

QString statusName(SetStatus status) {
  switch (status) {
    case SetStatus::Correct: return QStringLiteral("Correct");
    case SetStatus::Misnamed: return QStringLiteral("Misnamed");
    case SetStatus::Bad: return QStringLiteral("Bad");
    case SetStatus::Missing: return QStringLiteral("Missing");
  }
  return QStringLiteral("Missing");
}

QString statusKey(SetStatus status) {
  switch (status) {
    case SetStatus::Correct: return QStringLiteral("correct");
    case SetStatus::Misnamed: return QStringLiteral("misnamed");
    case SetStatus::Bad: return QStringLiteral("bad");
    case SetStatus::Missing: return QStringLiteral("missing");
  }
  return QStringLiteral("missing");
}

QVector<AuditRow> demoRows() {
  return {
      {SetStatus::Correct, QStringLiteral("Sonic the Hedgehog (USA, Europe)"),
       QStringLiteral("Sega Genesis"), 1,
       QStringLiteral("/roms/Genesis/Sonic the Hedgehog (USA, Europe).zip"),
       QStringLiteral("Sonic the Hedgehog (USA, Europe).bin"), QString(),
       QStringLiteral("8f5b1c9a"), QStringLiteral("4a1d2c3b4e5f60718293a4b5c6d7e8f901234567"),
       QStringLiteral("c3a1b2d4e5f60718293a4b5c6d7e8f90"),
       QStringLiteral("512 KiB"), QStringLiteral("archive matches")},
      {SetStatus::Misnamed, QStringLiteral("Streets of Rage 2 (USA)"),
       QStringLiteral("Sega Genesis"), 1,
       QStringLiteral("/roms/Genesis/Streets of Rage 2 (USA) [b1].zip"),
       QStringLiteral("Streets of Rage 2 (USA).bin"),
       QStringLiteral("Streets of Rage 2 (USA).zip"),
       QStringLiteral("f24e7d10"), QStringLiteral("2b9c8e7d6a5f40312233445566778899aabbccdd"),
       QStringLiteral("1a2b3c4d5e6f708192a3b4c5d6e7f809"),
       QStringLiteral("1.0 MiB"),
       QStringLiteral("checksums match; found as \"Streets of Rage 2 (USA) [b1]\"")},
      {SetStatus::Correct, QStringLiteral("Radiant Silvergun (Japan)"),
       QStringLiteral("Sega Saturn"), 1,
       QStringLiteral("/roms/Saturn/Radiant Silvergun (Japan).zip"),
       QStringLiteral("Radiant Silvergun (Japan).bin"), QString(),
       QStringLiteral("0a1b2c3d"), QStringLiteral("99887766554433221100ffeeddccbbaa99887766"),
       QStringLiteral("11223344556677889900aabbccddeeff"),
       QStringLiteral("48 MiB"), QStringLiteral("archive matches")},
      {SetStatus::Bad, QStringLiteral("Night Trap (USA)"),
       QStringLiteral("Sega CD"), 2,
       QStringLiteral("/roms/Sega CD/Night Trap (USA)"),
       QStringLiteral("Night Trap (USA) (Track 1).bin"),
       QStringLiteral("Night Trap (USA)"),
       QStringLiteral("d4c3b2a1"), QStringLiteral("66778899aabbccddeeff00112233445566778899"),
       QStringLiteral("ffeeddccbbaa99887766554433221100"),
       QStringLiteral("341 MiB"),
       QStringLiteral("\"Night Trap (USA) (Track 1).bin\" expected crc d4c3b2a1, found 16d207c6")},
      {SetStatus::Missing, QStringLiteral("Panzer Dragoon Saga (USA)"),
       QStringLiteral("Sega Saturn"), 4, QStringLiteral("—"),
       QStringLiteral("Panzer Dragoon Saga (USA) (Disc 1).bin"), QString(),
       QStringLiteral("a1b2c3d4"), QStringLiteral("00112233445566778899aabbccddeeff00112233"),
       QStringLiteral("abcdef0123456789abcdef0123456789"),
       QStringLiteral("2.1 GiB"), QStringLiteral("no matching file found")},
      {SetStatus::Correct, QStringLiteral("Castlevania: Symphony of the Night (USA)"),
       QStringLiteral("PlayStation"), 1,
       QStringLiteral("/roms/PSX/Castlevania - Symphony of the Night (USA).chd"),
       QStringLiteral("Castlevania - Symphony of the Night (USA).chd"), QString(),
       QStringLiteral("7e6d5c4b"), QStringLiteral("aabbccddeeff00112233445566778899aabbccdd"),
       QStringLiteral("0123456789abcdef0123456789abcdef"),
       QStringLiteral("512 MiB"), QStringLiteral("disc header matches")},
      {SetStatus::Misnamed, QStringLiteral("Metal Slug (Japan)"),
       QStringLiteral("Neo Geo CD"), 1,
       QStringLiteral("/roms/Neo Geo CD/metal-slug-jp.zip"),
       QStringLiteral("Metal Slug (Japan).cue"),
       QStringLiteral("Metal Slug (Japan).zip"),
       QStringLiteral("1f2e3d4c"), QStringLiteral("5566778899aabbccddeeff001122334455667788"),
       QStringLiteral("99887766554433221100ffeeddccbbaa"),
       QStringLiteral("71 MiB"), QStringLiteral("checksums match; found as \"metal-slug-jp\"")},
      {SetStatus::Correct, QStringLiteral("Super Mario World (USA)"),
       QStringLiteral("Super Nintendo"), 1,
       QStringLiteral("/roms/SNES/Super Mario World (USA).zip"),
       QStringLiteral("Super Mario World (USA).sfc"), QString(),
       QStringLiteral("b19ed489"), QStringLiteral("cdd3c8c4f8f4a2a4b3c2d1e0f9a8b7c6d5e4f3a2"),
       QStringLiteral("11223344556677889900aabbccddeeff"),
       QStringLiteral("512 KiB"), QStringLiteral("archive matches")},
      {SetStatus::Missing, QStringLiteral("Snatcher (USA)"),
       QStringLiteral("Sega CD"), 1, QStringLiteral("—"),
       QStringLiteral("Snatcher (USA).bin"), QString(),
       QStringLiteral("99887766"), QStringLiteral("00112233445566778899aabbccddeeff00112233"),
       QStringLiteral("abcdef0123456789abcdef0123456789"),
       QStringLiteral("390 MiB"), QStringLiteral("no matching file found")},
  };
}

}  // namespace dater_gui
