#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "savebackuplogic.h"

using namespace savebackuplogic;

TEST_CASE("savebackup: slot files") {
    CHECK(SlotOf(L"dssave0.dsav") == 0);
    CHECK(SlotOf(L"C:\\Users\\x\\Documents/My Games/Darksiders2/223282310/dssave2.dsav") == 2);
    CHECK(SlotOf(L"DSSAVE12.DSAV") == 12);
    CHECK(SlotOf(L"dssave.dsav") == -1);
    CHECK(SlotOf(L"dssave0.dsav.tmp") == -1);
    CHECK(SlotOf(L"dssaveX.dsav") == -1);
    CHECK(SlotOf(L"Debug Saves\\Prototype.dsav") == -1);
    CHECK(SlotOf(L"dssave0 2026-11-30 21-15-07 lvl24.dsav") == -1);  // a backup is not a slot
    CHECK(SlotOf(L"") == -1);
}

TEST_CASE("savebackup: write modes") {
    CHECK(IsWriteMode("wb"));
    CHECK(IsWriteMode("ab"));
    CHECK(IsWriteMode("r+b"));
    CHECK(IsWriteMode(L"wb"));
    CHECK_FALSE(IsWriteMode("rb"));
    CHECK_FALSE(IsWriteMode(L"r"));
    CHECK_FALSE(IsWriteMode(static_cast<const char*>(nullptr)));
}

TEST_CASE("savebackup: level from the header") {
    std::vector<uint8_t> d(0x40, 0);
    const uint8_t head[] = {'D', 'S', 'A', 'V', 0, 0x0D, 0, 0, 0x80, 6};
    std::copy(std::begin(head), std::end(head), d.begin());
    d[0x23] = 24;
    CHECK(LevelOf(d.data(), d.size()) == 24);
    CHECK(LevelOf(d.data(), 0x26) == 0);  // too short
    d[0x23] = 0;
    CHECK(LevelOf(d.data(), d.size()) == 0);  // out of range
    d[0x23] = 30;
    d[5] = 0x0C;
    CHECK(LevelOf(d.data(), d.size()) == 0);  // other version
    d[5] = 0x0D;
    d[4] = 1;
    CHECK(LevelOf(d.data(), d.size()) == 0);  // big endian
    d[4] = 0;
    d[0] = 'X';
    CHECK(LevelOf(d.data(), d.size()) == 0);
    CHECK(LevelOf(nullptr, 100) == 0);
}

TEST_CASE("savebackup: names") {
    Stamp t{2026, 11, 30, 21, 5, 7};
    CHECK(BackupName(0, t, 24) == L"dssave0 2026-11-30 21-05-07 lvl24.dsav");
    CHECK(BackupName(1, t, 0) == L"dssave1 2026-11-30 21-05-07.dsav");
    CHECK(BackupName(0, t, 24, 2) == L"dssave0 2026-11-30 21-05-07 lvl24 (2).dsav");

    int slot = -1;
    std::wstring st;
    CHECK(ParseBackupName(BackupName(3, t, 24, 2), &slot, &st));
    CHECK(slot == 3);
    CHECK(st == L"2026-11-30 21-05-07");
    CHECK(ParseBackupName(L"DSSAVE0 2026-11-30 21-05-07.DSAV", &slot, &st));
    CHECK_FALSE(ParseBackupName(L"dssave0.dsav", &slot, &st));
    CHECK_FALSE(ParseBackupName(L"dssave0_lvl24_1837.dsav", &slot, &st));  // the user's own backup naming
    CHECK_FALSE(ParseBackupName(L"dssave0 2026-11-30 21-05.dsav", &slot, &st));
    CHECK_FALSE(ParseBackupName(L"dssave0 2026-11-30 21-05-07 lvl24.dsav.tmp", &slot, &st));
    CHECK_FALSE(ParseBackupName(L"notes.txt", &slot, &st));
}

TEST_CASE("savebackup: newest first and pruning") {
    std::vector<Entry> v = {
        {L"dssave0 2026-11-30 21-05-07 lvl24.dsav", 5},
        {L"dssave0 2026-11-29 08-00-00 lvl23.dsav", 9},  // older stamp wins over a later creation time
        {L"dssave0 2026-11-30 21-05-07 lvl25 (2).dsav", 6},  // same second: later creation is newer
        {L"dssave0 2026-12-01 00-00-00.dsav", 1},
    };
    auto sorted = v;
    SortNewestFirst(sorted);
    CHECK(sorted[0].name == L"dssave0 2026-12-01 00-00-00.dsav");
    CHECK(sorted[1].name == L"dssave0 2026-11-30 21-05-07 lvl25 (2).dsav");
    CHECK(sorted[2].name == L"dssave0 2026-11-30 21-05-07 lvl24.dsav");
    CHECK(sorted[3].name == L"dssave0 2026-11-29 08-00-00 lvl23.dsav");

    auto p = ToPrune(v, 2);
    REQUIRE(p.size() == 2);
    CHECK(p[0] == L"dssave0 2026-11-29 08-00-00 lvl23.dsav");  // oldest first
    CHECK(p[1] == L"dssave0 2026-11-30 21-05-07 lvl24.dsav");
    CHECK(ToPrune(v, 4).empty());
    CHECK(ToPrune(v, 20).empty());
    CHECK(ToPrune(v, 0).size() == 3);    // clamped to keep 1
    CHECK(ToPrune(v, 500).empty());      // clamped to 100
    CHECK(ToPrune({}, 1).empty());
}

TEST_CASE("savebackup: backup folder") {
    CHECK(BackupDirFor(L"C:\\Users\\x\\Documents\\My Games\\Darksiders2\\223282310\\dssave0.dsav") ==
          L"C:\\Users\\x\\Documents\\My Games\\Darksiders2\\DS2Fix backups");
    CHECK(BackupDirFor(L"C:\\Users\\x\\Documents/My Games/Darksiders2/223282310/dssave0.dsav") ==
          L"C:\\Users\\x\\Documents/My Games/Darksiders2\\DS2Fix backups");
    CHECK(BackupDirFor(L"D:\\Games\\Darksiders2\\dssave0.dsav") == L"D:\\Games\\Darksiders2\\DS2Fix backups");
    CHECK(BackupDirFor(L"D:\\x\\dssave0.dsav") == L"D:\\DS2Fix backups");
    CHECK(BackupDirFor(L"D:\\dssave0.dsav") == L"D:\\DS2Fix backups");
}
