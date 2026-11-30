#include "UpdateInstall.h"

#include "Signing.h"
#include "UpdateCheck.h"
#include "../Common/PhostideCommon.h"

#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "version.lib")

namespace phostide {
namespace {

namespace fs = std::filesystem;

constexpr std::wstring_view kReleaseDownloadPrefix =
    L"https://github.com/teamdoticca/Phostide/releases/download/";
constexpr uint64_t kMaxSetupBytes = 64ull * 1024 * 1024;
constexpr std::wstring_view kDoticcaPublisher = L"CN=Doticca SRL";

fs::path UpdateDir() {
  wchar_t temp[MAX_PATH]{};
  GetTempPathW(MAX_PATH, temp);
  return fs::path(temp) / L"Phostide" / L"update";
}

std::wstring LowerAscii(std::wstring_view s) {
  std::wstring out(s);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
  return out;
}

}  // namespace

bool IsScoopInstallPath(std::wstring_view exePath) {
  std::wstring path = LowerAscii(exePath);
  std::replace(path.begin(), path.end(), L'/', L'\\');
  std::vector<std::wstring> parts;
  size_t start = 0;
  while (start <= path.size()) {
    const size_t end = path.find(L'\\', start);
    const std::wstring part =
        path.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
    if (!part.empty()) parts.push_back(part);
    if (end == std::wstring::npos) break;
    start = end + 1;
  }
  // ...\apps\phostide\<version|current>\phostide.exe
  if (parts.size() < 5) return false;
  const size_t n = parts.size();
  return parts[n - 1] == L"phostide.exe" && parts[n - 3] == L"phostide" &&
         parts[n - 4] == L"apps" && !parts[n - 2].empty();
}

std::wstring ScoopRootFromExePath(std::wstring_view exePath) {
  if (!IsScoopInstallPath(exePath)) return {};
  std::wstring path(exePath);
  std::replace(path.begin(), path.end(), L'/', L'\\');
  while (!path.empty() && path.back() == L'\\') path.pop_back();
  // Drop \phostide.exe, \<version>, \phostide, \apps.
  for (int i = 0; i < 4; ++i) {
    const size_t slash = path.find_last_of(L'\\');
    if (slash == std::wstring::npos) return {};
    path.resize(slash);
    while (!path.empty() && path.back() == L'\\') path.pop_back();
  }
  return path;
}

namespace {

// 'text' as a PowerShell single-quoted literal.
std::wstring PsQuote(const std::wstring& text) {
  std::wstring out = L"'";
  for (wchar_t c : text) {
    out += c;
    if (c == L'\'' || c == L'‘' || c == L'’') out += c;
  }
  out += L"'";
  return out;
}

std::wstring ScoopScriptPath(const std::wstring& scoopRoot) {
  return scoopRoot + L"\\apps\\scoop\\current\\bin\\scoop.ps1";
}

}  // namespace

std::wstring BuildScoopUpdateScript(const std::wstring& scoopRoot, unsigned long pid,
                                    const std::wstring& logPath) {
  const std::wstring exe = scoopRoot + L"\\apps\\phostide\\current\\Phostide.exe";
  std::wstring s;
  s += L"$ErrorActionPreference = 'Continue'\n";
  s += L"Start-Transcript -Path " + PsQuote(logPath) + L" -Force | Out-Null\n";
  s += L"Wait-Process -Id " + std::to_wstring(pid) +
       L" -Timeout 60 -ErrorAction SilentlyContinue\n";
  s += L"try { & " + PsQuote(ScoopScriptPath(scoopRoot)) +
       L" update phostide } catch { Write-Output $_ }\n";
  s += L"Start-Process " + PsQuote(exe) + L"\n";
  s += L"Stop-Transcript | Out-Null\n";
  return s;
}

std::wstring ScoopScriptForRoot(const std::wstring& scoopRoot) {
  if (scoopRoot.empty()) return {};
  const std::wstring script = ScoopScriptPath(scoopRoot);
  std::error_code ec;
  return std::filesystem::is_regular_file(script, ec) ? script : std::wstring{};
}

namespace {

// Base64 of the script as UTF-16LE, for powershell -EncodedCommand.
std::wstring EncodePowerShellCommand(const std::wstring& script) {
  static constexpr wchar_t kAlphabet[] =
      L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<uint8_t> bytes;
  bytes.reserve(script.size() * 2);
  for (wchar_t c : script) {
    bytes.push_back(static_cast<uint8_t>(c & 0xFF));
    bytes.push_back(static_cast<uint8_t>((c >> 8) & 0xFF));
  }
  std::wstring out;
  out.reserve((bytes.size() + 2) / 3 * 4);
  for (size_t i = 0; i < bytes.size(); i += 3) {
    const uint32_t b0 = bytes[i];
    const uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0;
    const uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0;
    const uint32_t v = (b0 << 16) | (b1 << 8) | b2;
    out += kAlphabet[(v >> 18) & 63];
    out += kAlphabet[(v >> 12) & 63];
    out += i + 1 < bytes.size() ? kAlphabet[(v >> 6) & 63] : L'=';
    out += i + 2 < bytes.size() ? kAlphabet[v & 63] : L'=';
  }
  return out;
}

}  // namespace

bool LaunchScoopUpdate(const std::wstring& scoopRoot, std::wstring* error) {
  if (ScoopScriptForRoot(scoopRoot).empty()) {
    if (error) *error = L"Scoop was not found.";
    return false;
  }
  wchar_t temp[MAX_PATH]{};
  GetTempPathW(MAX_PATH, temp);
  const fs::path logDir = fs::path(temp) / L"Phostide";
  std::error_code ec;
  fs::create_directories(logDir, ec);
  const std::wstring script = BuildScoopUpdateScript(
      scoopRoot, GetCurrentProcessId(), (logDir / L"scoop-update.log").wstring());

  wchar_t system[MAX_PATH]{};
  GetSystemDirectoryW(system, MAX_PATH);
  const std::wstring ps =
      (fs::path(system) / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe").wstring();
  std::wstring cmd = L"\"" + ps +
                     L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden "
                     L"-EncodedCommand " +
                     EncodePowerShellCommand(script);

  // Our environment minus PSModulePath: one inherited from PowerShell 7 (Phostide
  // started from pwsh) makes Windows PowerShell load the wrong modules and Scoop
  // fails (Get-FileHash not found). Without it, powershell.exe uses its defaults.
  std::vector<wchar_t> env;
  if (wchar_t* block = GetEnvironmentStringsW()) {
    for (const wchar_t* p = block; *p; p += wcslen(p) + 1) {
      if (_wcsnicmp(p, L"PSModulePath=", 13) == 0) continue;
      env.insert(env.end(), p, p + wcslen(p) + 1);
    }
    FreeEnvironmentStringsW(block);
  }
  env.push_back(L'\0');
  if (env.size() == 1) env.push_back(L'\0');

  STARTUPINFOW si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  const DWORD flags = CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT;
  if (!CreateProcessW(ps.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                      flags | CREATE_BREAKAWAY_FROM_JOB, env.data(), nullptr, &si, &pi) &&
      !CreateProcessW(ps.c_str(), cmd.data(), nullptr, nullptr, FALSE, flags, env.data(),
                      nullptr, &si, &pi)) {
    if (error) *error = L"Could not start Scoop.";
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

namespace {

// "0.1.37" from the Setup's VS_FIXEDFILEINFO (Inno: VersionInfoVersion=x.y.z.0).
std::wstring FileVersionTriple(const std::wstring& path) {
  DWORD handle = 0;
  const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
  if (size == 0) return {};
  std::vector<BYTE> buf(size);
  if (!GetFileVersionInfoW(path.c_str(), 0, size, buf.data())) return {};
  VS_FIXEDFILEINFO* info = nullptr;
  UINT len = 0;
  if (!VerQueryValueW(buf.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info) {
    return {};
  }
  wchar_t out[64];
  swprintf_s(out, L"%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
             HIWORD(info->dwFileVersionLS));
  return out;
}

struct WinHttpHandles {
  HINTERNET session = nullptr;
  HINTERNET connect = nullptr;
  HINTERNET request = nullptr;
  ~WinHttpHandles() {
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    if (session) WinHttpCloseHandle(session);
  }
};

bool DownloadToFile(const std::wstring& url, const fs::path& dest, DownloadProgressFn progress,
                    void* context, std::wstring& error) {
  URL_COMPONENTS parts{sizeof(parts)};
  wchar_t host[256]{};
  wchar_t path[2048]{};
  parts.lpszHostName = host;
  parts.dwHostNameLength = ARRAYSIZE(host);
  parts.lpszUrlPath = path;
  parts.dwUrlPathLength = ARRAYSIZE(path);
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
    error = L"Invalid download link.";
    return false;
  }

  WinHttpHandles h;
  h.session = WinHttpOpen(L"Phostide", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                          WINHTTP_NO_PROXY_BYPASS, 0);
  if (!h.session) {
    error = L"Could not open an HTTP session.";
    return false;
  }
  WinHttpSetTimeouts(h.session, 15000, 15000, 15000, 30000);
  // GitHub redirects release assets to its CDN; never allow HTTPS -> HTTP.
  DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
  WinHttpSetOption(h.session, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));

  h.connect = WinHttpConnect(h.session, host, parts.nPort, 0);
  if (!h.connect) {
    error = L"Could not connect to GitHub.";
    return false;
  }
  h.request = WinHttpOpenRequest(h.connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                 WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
  if (!h.request ||
      !WinHttpSendRequest(h.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA,
                          0, 0, 0) ||
      !WinHttpReceiveResponse(h.request, nullptr)) {
    error = L"Download failed (network).";
    return false;
  }

  DWORD status = 0;
  DWORD statusSize = sizeof(status);
  WinHttpQueryHeaders(h.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                      WINHTTP_NO_HEADER_INDEX);
  if (status != 200) {
    error = L"Download failed (HTTP " + std::to_wstring(status) + L").";
    return false;
  }
  DWORD total = 0;
  DWORD totalSize = sizeof(total);
  if (!WinHttpQueryHeaders(h.request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                           WINHTTP_HEADER_NAME_BY_INDEX, &total, &totalSize,
                           WINHTTP_NO_HEADER_INDEX)) {
    total = 0;
  }
  if (total > kMaxSetupBytes) {
    error = L"Download is unexpectedly large.";
    return false;
  }

  HANDLE file = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    error = L"Could not write the download to %TEMP%.";
    return false;
  }

  uint64_t received = 0;
  int lastPercent = -2;
  std::vector<char> chunk(64 * 1024);
  bool ok = true;
  for (;;) {
    DWORD read = 0;
    if (!WinHttpReadData(h.request, chunk.data(), static_cast<DWORD>(chunk.size()), &read)) {
      error = L"Download interrupted.";
      ok = false;
      break;
    }
    if (read == 0) break;
    received += read;
    if (received > kMaxSetupBytes) {
      error = L"Download is unexpectedly large.";
      ok = false;
      break;
    }
    DWORD written = 0;
    if (!WriteFile(file, chunk.data(), read, &written, nullptr) || written != read) {
      error = L"Could not write the download to %TEMP%.";
      ok = false;
      break;
    }
    const int percent = total ? static_cast<int>(received * 100 / total) : -1;
    if (progress && percent != lastPercent) {
      lastPercent = percent;
      progress(context, percent);
    }
  }
  CloseHandle(file);
  if (ok && total && received != total) {
    error = L"Download incomplete.";
    ok = false;
  }
  if (!ok) {
    std::error_code ec;
    fs::remove(dest, ec);
  }
  return ok;
}

}  // namespace

bool IsTrustedSetupUrl(std::wstring_view url) {
  if (url.size() <= kReleaseDownloadPrefix.size()) return false;
  // No path tricks that could leave this repo's releases (signature is still checked).
  if (url.find(L"..") != std::wstring_view::npos || url.find(L'%') != std::wstring_view::npos ||
      url.find(L'\\') != std::wstring_view::npos) {
    return false;
  }
  if (LowerAscii(url.substr(0, kReleaseDownloadPrefix.size())) !=
      LowerAscii(kReleaseDownloadPrefix)) {
    return false;
  }
  const std::wstring name = SetupFileNameFromUrl(url);
  return !name.empty() && LowerAscii(name).rfind(L"phostide-setup-", 0) == 0;
}

std::wstring SetupFileNameFromUrl(std::wstring_view url) {
  const size_t query = url.find_first_of(L"?#");
  if (query != std::wstring_view::npos) url = url.substr(0, query);
  const size_t slash = url.rfind(L'/');
  if (slash == std::wstring_view::npos) return {};
  std::wstring name(url.substr(slash + 1));
  if (name.size() < 5 || name.size() > 100) return {};
  for (wchar_t c : name) {
    const bool safe = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                      (c >= L'0' && c <= L'9') || c == L'-' || c == L'_' || c == L'.';
    if (!safe) return {};
  }
  if (LowerAscii(name.substr(name.size() - 4)) != L".exe") return {};
  if (name.find(L"..") != std::wstring::npos) return {};
  return name;
}

bool IsAcceptedSetupSigner(std::wstring_view setupSigner, std::wstring_view hostSigner) {
  if (setupSigner.empty()) return false;
  if (!hostSigner.empty()) return setupSigner == hostSigner;
  return setupSigner.find(kDoticcaPublisher) != std::wstring_view::npos;
}

namespace {

bool VerifySetupFile(const fs::path& path, std::wstring& error) {
  if (!IsAcceptedSetupSigner(AuthenticodeSignerSubject(path.wstring()), HostSignerSubject())) {
    error = L"The download failed signature verification.";
    return false;
  }
  if (!IsVersionNewer(FileVersionTriple(path.wstring()), kAppVersion)) {
    error = L"The download is not newer than this version.";
    return false;
  }
  return true;
}

}  // namespace

SetupDownloadResult DownloadAndVerifySetup(const std::wstring& url, DownloadProgressFn progress,
                                           void* context) {
  SetupDownloadResult r;
  if (!IsTrustedSetupUrl(url)) {
    r.error = L"Not a Phostide release download.";
    return r;
  }
  const fs::path dir = UpdateDir();
  const fs::path dest = dir / SetupFileNameFromUrl(url);
  std::error_code ec;
  // Already downloaded (in the background, or before a restart): checked again,
  // since %TEMP% is writable by anything running as this user.
  if (fs::is_regular_file(dest, ec)) {
    std::wstring ignored;
    if (VerifySetupFile(dest, ignored)) {
      r.ok = true;
      r.fromCache = true;
      r.setupPath = dest.wstring();
      if (progress) progress(context, 100);
      return r;
    }
  }

  fs::create_directories(dir, ec);
  ClearUpdateDownloads();  // other versions, a failed or partial file

  // The Setup's own name only appears once the download is complete.
  fs::path partial = dest;
  partial += L".partial";
  if (!DownloadToFile(url, partial, progress, context, r.error)) return r;
  fs::rename(partial, dest, ec);
  if (ec) {
    fs::remove(partial, ec);
    r.error = L"Could not write the download to %TEMP%.";
    return r;
  }
  if (!VerifySetupFile(dest, r.error)) {
    fs::remove(dest, ec);
    return r;
  }
  r.ok = true;
  r.setupPath = dest.wstring();
  return r;
}

void ClearUpdateDownloads() {
  std::error_code ec;
  for (fs::directory_iterator it(UpdateDir(), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code rm;
    fs::remove(it->path(), rm);
  }
}

bool LaunchSetupForUpdate(const std::wstring& setupPath, std::wstring* error) {
  wchar_t temp[MAX_PATH]{};
  GetTempPathW(MAX_PATH, temp);
  const std::wstring log = (fs::path(temp) / L"Phostide" / L"setup.log").wstring();
  // /RELAUNCH=1: Setup starts Phostide again when it is done (installer [Code]).
  const std::wstring params =
      L"/SILENT /SUPPRESSMSGBOXES /NORESTART /RELAUNCH=1 /LOG=\"" + log + L"\"";
  SHELLEXECUTEINFOW sei{sizeof(sei)};
  sei.fMask = SEE_MASK_NOASYNC;
  sei.lpVerb = L"open";
  sei.lpFile = setupPath.c_str();
  sei.lpParameters = params.c_str();
  sei.nShow = SW_SHOWNORMAL;
  if (!ShellExecuteExW(&sei)) {
    if (error) *error = L"Could not start the installer.";
    return false;
  }
  return true;
}

}  // namespace phostide
