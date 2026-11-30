// Covers the guards in front of in-app "Update now": which URLs may be downloaded,
// how the local file name is derived, and which Setup signers are accepted.
#include "../Host/Signing.cpp"
#include "../Host/UpdateInstall.cpp"
#include "TestHarness.h"

using namespace phostide;

TEST(IsTrustedSetupUrl_OnlyOurReleaseSetup) {
  CHECK(IsTrustedSetupUrl(
      L"https://github.com/teamdoticca/Phostide/releases/download/v0.1.37/"
      L"Phostide-Setup-0.1.37-win-x64.exe"));
  CHECK(IsTrustedSetupUrl(
      L"HTTPS://GitHub.com/TeamDoticca/Phostide/releases/download/v0.1.37/"
      L"Phostide-Setup-0.1.37-win-x64.exe"));
  // Wrong scheme, repo, asset or a release page.
  CHECK(!IsTrustedSetupUrl(
      L"http://github.com/teamdoticca/Phostide/releases/download/v0.1.37/"
      L"Phostide-Setup-0.1.37-win-x64.exe"));
  CHECK(!IsTrustedSetupUrl(
      L"https://github.com/someone/Phostide/releases/download/v0.1.37/"
      L"Phostide-Setup-0.1.37-win-x64.exe"));
  CHECK(!IsTrustedSetupUrl(
      L"https://github.com/teamdoticca/Phostide/releases/download/v0.1.37/"
      L"Phostide-0.1.37-win-x64.zip"));
  CHECK(!IsTrustedSetupUrl(L"https://github.com/teamdoticca/Phostide/releases/tag/v0.1.37"));
  CHECK(!IsTrustedSetupUrl(
      L"https://github.com/teamdoticca/Phostide/releases/download/v0.1.37/"
      L"Phostide-Setup-0.1.37-win-x64.exe.evil.com/x.exe"));
  CHECK(!IsTrustedSetupUrl(
      L"https://github.com/teamdoticca/Phostide/releases/download/../../../other/repo/"
      L"releases/download/v1/Phostide-Setup-1.0.0-win-x64.exe"));
  CHECK(!IsTrustedSetupUrl(
      L"https://github.com/teamdoticca/Phostide/releases/download/%2e%2e/"
      L"Phostide-Setup-1.0.0-win-x64.exe"));
  CHECK(!IsTrustedSetupUrl(L""));
}

TEST(SetupFileNameFromUrl_SafeNamesOnly) {
  CHECK(SetupFileNameFromUrl(L"https://x/y/Phostide-Setup-0.1.37-win-x64.exe") ==
        L"Phostide-Setup-0.1.37-win-x64.exe");
  CHECK(SetupFileNameFromUrl(L"https://x/y/Phostide-Setup-0.1.37-win-x64.exe?raw=1") ==
        L"Phostide-Setup-0.1.37-win-x64.exe");
  CHECK(SetupFileNameFromUrl(L"https://x/y/setup.zip").empty());
  CHECK(SetupFileNameFromUrl(L"https://x/y/a%20b.exe").empty());
  CHECK(SetupFileNameFromUrl(L"https://x/y/..exe").empty());
  CHECK(SetupFileNameFromUrl(L"no-slash.exe").empty());
}

TEST(IsAcceptedSetupSigner_Rules) {
  const std::wstring doticca =
      L"C=RO, S=Cluj, L=Cluj-Napoca, O=Doticca SRL, CN=Doticca SRL";
  // Signed host: exact same subject only.
  CHECK(IsAcceptedSetupSigner(doticca, doticca));
  CHECK(!IsAcceptedSetupSigner(L"CN=Someone Else", doticca));
  CHECK(!IsAcceptedSetupSigner(L"", doticca));
  // Unsigned dev host: Doticca publisher required.
  CHECK(IsAcceptedSetupSigner(doticca, L""));
  CHECK(!IsAcceptedSetupSigner(L"CN=Someone Else", L""));
  CHECK(!IsAcceptedSetupSigner(L"", L""));
}

TEST(IsScoopInstallPath_DetectsScoopLayout) {
  CHECK(IsScoopInstallPath(LR"(C:\Users\a\scoop\apps\phostide\current\Phostide.exe)"));
  CHECK(IsScoopInstallPath(LR"(C:\Users\a\scoop\apps\phostide\0.1.39\Phostide.exe)"));
  CHECK(IsScoopInstallPath(LR"(C:\ProgramData\scoop\apps\Phostide\current\PHOSTIDE.EXE)"));
  CHECK(IsScoopInstallPath(L"D:/tools/scoop/apps/phostide/current/Phostide.exe"));
  // Setup / zip / dev locations are not Scoop.
  CHECK(!IsScoopInstallPath(LR"(C:\Users\a\AppData\Local\Programs\Phostide\Phostide.exe)"));
  CHECK(!IsScoopInstallPath(LR"(Z:\Doticca\Phostide\out\Release\Phostide.exe)"));
  CHECK(!IsScoopInstallPath(LR"(C:\scoop\apps\other\current\Phostide.exe)"));
  CHECK(!IsScoopInstallPath(LR"(C:\apps\phostide\Phostide.exe)"));
  CHECK(!IsScoopInstallPath(L""));
}

TEST(ScoopRootFromExePath_StripsAppLayout) {
  CHECK(ScoopRootFromExePath(LR"(C:\Users\a\scoop\apps\phostide\current\Phostide.exe)") ==
        LR"(C:\Users\a\scoop)");
  CHECK(ScoopRootFromExePath(LR"(C:\ProgramData\scoop\apps\Phostide\0.1.39\PHOSTIDE.EXE)") ==
        LR"(C:\ProgramData\scoop)");
  CHECK(ScoopRootFromExePath(L"D:/tools/scoop/apps/phostide/current/Phostide.exe") ==
        LR"(D:\tools\scoop)");
  CHECK(ScoopRootFromExePath(LR"(C:\Users\a\AppData\Local\Programs\Phostide\Phostide.exe)")
            .empty());
  CHECK(ScoopRootFromExePath(L"").empty());
}

TEST(BuildScoopUpdateScript_WaitsUpdatesRelaunches) {
  const std::wstring s =
      BuildScoopUpdateScript(LR"(C:\Users\o'neil\scoop)", 1234, LR"(C:\T\scoop-update.log)");
  // Quotes in paths are doubled inside PowerShell single-quoted literals.
  CHECK(s.find(LR"(Wait-Process -Id 1234)") != std::wstring::npos);
  CHECK(s.find(LR"(& 'C:\Users\o''neil\scoop\apps\scoop\current\bin\scoop.ps1' update phostide)") !=
        std::wstring::npos);
  CHECK(s.find(LR"(Start-Process 'C:\Users\o''neil\scoop\apps\phostide\current\Phostide.exe')") !=
        std::wstring::npos);
  CHECK(s.find(LR"(Start-Transcript -Path 'C:\T\scoop-update.log')") != std::wstring::npos);
  // Order: wait, update, relaunch.
  CHECK(s.find(L"Wait-Process") < s.find(L"update phostide"));
  CHECK(s.find(L"update phostide") < s.find(L"Start-Process"));
}
