# Client/server cross-check (2026-12-23)

Read-only comparison of the local Season 22 client, the current ClientDLL source build, server-side data and `Lang.mpr`.

## Main executable and server protocol

- `MuClient/main.exe` and `MuClient/unpacked_main.exe` both report PE `FileVersion=1.21.28.0`. The unpacked file is PE32 x86, 101,033,984 bytes, SHA-256 `1b800120470e9c8eddeec97ab4e2faa390014082cde1629607a00397d2701d71`, matching the value already recorded in `Main_EXE.md`.
- `MainSigMaker.py scan` resolved 954/957 signature entries: 936 exact, 3 backup, 6 derived, 9 delta, 1 ambiguous (`0x0115FBB5`) and 2 without signatures (`MAIN_BOID_OBJECTS`, `MAIN_AMBIENT_OBJECTS`). No offsets were applied.
- Comparing `unpacked_main_old.exe` (1.21.25.0) with `unpacked_main.exe` (1.21.28.0) found no protocol-head differences in 944 `CStreamPacketEngine::Init` callers, 63 `SetHeadSub` callers or 188 S2C `ProtocolCore` heads. This supports the existing S22 Part 1-3 to Part 1-1 server translation table for these checked paths.
- PE static imports include `IGC.dll` in packed `main.exe`; neither `unpacked_main.exe` nor `MuClient/IGC.dll` statically imports `PathEngine.dll`. A source search did not find `g_pCsPathEngine` in `zSources/ClientDLL/` or `zSources/GameServer/`. Dynamic loading is not ruled out by import inspection.
- **Unresolved scan-bound disagreement:** `.text` starts at `0x00401000`, has raw size `0x1950A00` and virtual size `0x1951000`. `MainSigMaker.py` computes `raw_end_minus_3=0x01D519FD`; `MainPatch.cpp` currently scans until `0x01D51FFD` (virtual end minus 3). The delta is `0x600`. Keep the current source value until the intended coverage of zero-filled virtual memory is confirmed.

## ClientDLL artifact comparison

- Workspace `MuClient/IGC.dll`: 1,805,824 bytes, SHA-256 `2b50296dbd08a2af8b7e464ac7f6a1a8ea38e4b3effd6bd7813050bf924be5b1`.
- Clean `Release|Win32` build from current `zSources/ClientDLL/IGC_DLL.vcxproj`, written to `D:\workspace\mu-client-check\IGC.dll`: SHA-256 `c56098d4c03619b0f5563d7cd70de36abfa9487dc16253c16875687f6996fd66`.
- Both report PE `FileVersion=22.1.1.0` and `ProductVersion=22.1.1.0 T4`. Their hashes differ from each other and from the `8f2238bb...` hash previously recorded in `INDEX.md`. The local DLL was not replaced. A deep function comparison remains pending because no PE analysis provider was available.

## Lang.mpr extraction and comparison

- `MuClient/Data/Lang.mpr` contains 145 entries. Its current SHA-256 is `64C5C17C8C802107C1B3777F7AD1954B522AD27D68A5185712F0968E042AA7DE`; the original archive was backed up to `D:\workspace\Lang_mpr_before_english.mpr`.
- Translated player-facing Korean in 11 entries: `Text(kor).txt`, `GuideQuest.txt`, `GuideQuestString(Kor).txt`, `Skill(kor).txt`, `Npcname(kor).txt`, `MapSearchInfo.txt`, `JPMapSearchInfo.txt`, `JPmovereq.txt`, `HuntingRecord.txt`, `MonsterSoulConversion.txt` and `Relationevent.txt`. English quest, skill, monster, map and warp labels were taken from the corresponding server/source tables. IDs, row counts and placeholders were preserved.
- The repacked archive passed the LangMprEditor integrity check and extracted back to 145 entries. A Hangul scan found no remaining player-facing Korean. Korean terms remain in `Filter(kor).txt` and `FilterName(kor).txt` because these are moderation dictionaries, not displayed text; `CharacterInfoSetup.txt` contains only Korean punctuation next to `SD` and `AG` labels.
- `CustomText.bmd` placeholders passed validation against `Lang.template`.
- The current editor comparison reports these key-index differences:
  - Skills: 970 client rows, 973 server rows; server-only IDs 336 (`Death Stab Strengthener`), 339 (`Death Stab Proficiency`) and 342 (`Death Stab Mastery`). No client-only skill IDs were found.
  - Buffs: 429 client rows, 439 server rows; server-only IDs 161 (`Bless`) and 196-204 (Master scroll buffs). No client-only buff IDs were found.
  - MoveReq: 76 client rows vs 77 server rows after the update. Server `MoveReq.xml` now enables Kalima warp indices 35-41, using the values already present in its commented entries; all client MoveReq indices have server counterparts.
  - Gate: 631 client rows vs 634 server XML entries; the editor reports client-only ID 0. Treat the count difference as a review lead.
- For the other paired tables, the editor compares MPR row counts to XML element counts, which are not necessarily equivalent. Count differences alone do not prove missing or incorrect content, so no server data was copied from the client archive.

`Tools/Sync-MuServer.ps1 -Build` completed cleanly with `950/950` data files matching SHA-256 (including `Data/Warps/MoveReq.xml` with active Kalima entries) and `10/10` executables valid in `C:\MuServer`.

## Local database status

SQL Server (`MSSQLSERVER` on `localhost:1433`) is reachable via SQL authentication (Windows integrated authentication `-E` failed). All 5 databases (`MuOnline`, `Me_MuOnline`, `BattleCore`, `Events`, `Ranking`) are `ONLINE` and updated via `Database/Install-Databases.ps1`. `C:\MuServer\` preserves local SQL credentials (`DataServer_BattleCore` unified to `AccountDB = MuOnline`) while the repository keeps template placeholders in `config.ini`.
