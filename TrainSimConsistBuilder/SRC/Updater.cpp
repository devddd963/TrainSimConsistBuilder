#include "Updater.h"
#include <windows.h>
#include <shlwapi.h>
#include <shellapi.h>
#ifndef CURL_STATICLIB
#define CURL_STATICLIB
#endif
#include <curl/curl.h>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <thread>
#include <mutex>
#include "../UI/ModernMessageBox.h"
#include "AppLogging.h"

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace Updater
{
    static const wchar_t VERSION_JSON_PRIMARY_URL[] = L"https://devddd963.github.io/TrainSimConsistBuilder/Version.json";
    static const wchar_t VERSION_JSON_FALLBACK_URL1[] = L"https://cdn.jsdelivr.net/gh/devddd963/TrainSimConsistBuilder@main/Version.json";
    static const wchar_t VERSION_JSON_FALLBACK_URL2[] = L"https://raw.githubusercontent.com/devddd963/TrainSimConsistBuilder/main/Version.json";

    int GetCurrentBuildNumber()
    {
        return TSCB_BUILD_NUMBER;
    }

    std::wstring GetCurrentVersion()
    {
        return TSCB_VERSION_WSTR;
    }

    static std::wstring GetAppDirectory()
    {
        wchar_t szExe[MAX_PATH] = { 0 };
        if (GetModuleFileNameW(NULL, szExe, MAX_PATH) > 0)
        {
            std::wstring path = szExe;
            size_t lastSlash = path.find_last_of(L"\\/");
            if (lastSlash != std::wstring::npos)
            {
                return path.substr(0, lastSlash + 1);
            }
        }
        return L"";
    }

    static std::wstring GetAppTempDirectory()
    {
        std::wstring appDir = GetAppDirectory();
        std::wstring appData = appDir + L"AppData";
        CreateDirectoryW(appData.c_str(), NULL);
        std::wstring tempDir = appData + L"\\Temp";
        CreateDirectoryW(tempDir.c_str(), NULL);
        // Mark AppData\Temp as HIDDEN + SYSTEM so Windows Explorer conceals it
        SetFileAttributesW(tempDir.c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
        return tempDir;
    }

    static std::wstring ToWide(const std::string& str)
    {
        if (str.empty()) return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), NULL, 0);
        if (len <= 0) return std::wstring(str.begin(), str.end());
        std::wstring ws(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &ws[0], len);
        return ws;
    }

    static std::string ExtractJsonString(const std::string& json, const std::string& key)
    {
        std::string searchKey = "\"" + key + "\":";
        size_t pos = json.find(searchKey);
        if (pos == std::string::npos) return "";

        pos += searchKey.length();
        while (pos < json.length() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) pos++;
        if (pos >= json.length() || json[pos] != '"') return "";

        pos++; // skip opening quote
        size_t start = pos;
        while (pos < json.length())
        {
            if (json[pos] == '\\' && pos + 1 < json.length())
            {
                pos += 2;
                continue;
            }
            if (json[pos] == '"') break;
            pos++;
        }
        return json.substr(start, pos - start);
    }

    static int ExtractJsonInt(const std::string& json, const std::string& key)
    {
        std::string searchKey = "\"" + key + "\":";
        size_t pos = json.find(searchKey);
        if (pos == std::string::npos) return 0;

        pos += searchKey.length();
        while (pos < json.length() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n' || json[pos] == '"')) pos++;
        if (pos >= json.length()) return 0;

        int num = 0;
        while (pos < json.length() && isdigit((unsigned char)json[pos]))
        {
            num = num * 10 + (json[pos] - '0');
            pos++;
        }
        return num;
    }

    static std::string UnescapeJsonString(const std::string& str)
    {
        std::string result;
        result.reserve(str.length());
        for (size_t i = 0; i < str.length(); ++i)
        {
            if (str[i] == '\\' && i + 1 < str.length())
            {
                if (str[i + 1] == 'n') { result += '\n'; i++; }
                else if (str[i + 1] == 'r') { result += '\r'; i++; }
                else if (str[i + 1] == 't') { result += '\t'; i++; }
                else if (str[i + 1] == '"') { result += '"'; i++; }
                else if (str[i + 1] == '\\') { result += '\\'; i++; }
                else { result += str[i]; }
            }
            else
            {
                result += str[i];
            }
        }
        return result;
    }

    static void EnsureCurlGlobalInit()
    {
        static std::once_flag initFlag;
        std::call_once(initFlag, []() {
            curl_global_init(CURL_GLOBAL_DEFAULT);
        });
    }

    static std::string WideToUtf8(const std::wstring& w)
    {
        if (w.empty()) return std::string();
        int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        if (len <= 0) return std::string();
        std::string out(len, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], len, nullptr, nullptr);
        return out;
    }

    static size_t CurlWriteStringCallback(void* contents, size_t size, size_t nmemb, void* userp)
    {
        size_t totalBytes = size * nmemb;
        std::string* out = static_cast<std::string*>(userp);
        out->append(static_cast<const char*>(contents), totalBytes);
        return totalBytes;
    }

    struct CurlFileWriteContext
    {
        HANDLE hFile = INVALID_HANDLE_VALUE;
        ULONGLONG totalDownloaded = 0;
        bool writeError = false;
    };

    static size_t CurlWriteFileCallback(void* contents, size_t size, size_t nmemb, void* userp)
    {
        size_t totalBytes = size * nmemb;
        CurlFileWriteContext* ctx = static_cast<CurlFileWriteContext*>(userp);
        if (!ctx || ctx->hFile == INVALID_HANDLE_VALUE || totalBytes == 0)
            return totalBytes;

        const BYTE* ptr = static_cast<const BYTE*>(contents);
        size_t remaining = totalBytes;
        while (remaining > 0)
        {
            DWORD chunk = (remaining > 0x7FFFFFFFu) ? 0x7FFFFFFFu : static_cast<DWORD>(remaining);
            DWORD written = 0;
            if (!WriteFile(ctx->hFile, ptr, chunk, &written, NULL) || written != chunk)
            {
                ctx->writeError = true;
                return 0;
            }
            ptr += written;
            remaining -= written;
            ctx->totalDownloaded += written;
        }
        return totalBytes;
    }

    static bool DownloadStringCurl(const std::wstring& url, std::string& outContent)
    {
        outContent.clear();
        EnsureCurlGlobalInit();

        CURL* curl = curl_easy_init();
        if (!curl) return false;

        std::string utf8Url = WideToUtf8(url);
        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Cache-Control: no-cache, no-store, must-revalidate");
        headers = curl_slist_append(headers, "Pragma: no-cache");
        headers = curl_slist_append(headers, "Accept: application/json, */*");

        curl_easy_setopt(curl, CURLOPT_URL, utf8Url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "TrainSimConsistBuilder-Updater/2.0");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
        curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWriteStringCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outContent);

        CURLcode res = curl_easy_perform(curl);
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);

        if (res != CURLE_OK)
        {
            LOG_WARN("curl_easy_perform failed (%d: %s) for %ls", (int)res, curl_easy_strerror(res), url.c_str());
            outContent.clear();
            return false;
        }
        if (httpCode != 200)
        {
            LOG_WARN("Download HTTP status code: %ld for %ls", httpCode, url.c_str());
            outContent.clear();
            return false;
        }
        return !outContent.empty();
    }

    struct CurlProgressContext
    {
        ModernProgressController* ctrl = nullptr;
        ULONGLONG lastUiTick = 0;
        bool switchedToDeterminate = false;
    };

    static int CurlXferInfoCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t /*ultotal*/, curl_off_t /*ulnow*/)
    {
        CurlProgressContext* pCtx = static_cast<CurlProgressContext*>(clientp);
        if (!pCtx || !pCtx->ctrl) return 0;

        if (ModernProgress_IsCancelled(pCtx->ctrl))
        {
            return 1; // Non-zero aborts curl transfer immediately
        }

        ULONGLONG now = GetTickCount64();
        if (now - pCtx->lastUiTick >= 60)
        {
            pCtx->lastUiTick = now;
            if (dltotal > 0)
            {
                double ratio = static_cast<double>(dlnow) / static_cast<double>(dltotal);
                if (!pCtx->switchedToDeterminate)
                {
                    pCtx->switchedToDeterminate = true;
                    ModernProgress_SetStatus(pCtx->ctrl, L"Downloading update package...");
                }
                ModernProgress_SetProgress(pCtx->ctrl, ratio);

                double dlMB = static_cast<double>(dlnow) / (1024.0 * 1024.0);
                double totMB = static_cast<double>(dltotal) / (1024.0 * 1024.0);
                int pct = static_cast<int>(ratio * 100.0 + 0.5);
                wchar_t szDetail[128];
                swprintf_s(szDetail, 128, L"%.1f MB / %.1f MB (%d%%)", dlMB, totMB, pct);
                ModernProgress_SetDetail(pCtx->ctrl, szDetail);
            }
            else if (dlnow > 0)
            {
                double dlMB = static_cast<double>(dlnow) / (1024.0 * 1024.0);
                wchar_t szDetail[128];
                swprintf_s(szDetail, 128, L"Downloaded %.1f MB...", dlMB);
                ModernProgress_SetDetail(pCtx->ctrl, szDetail);
            }
        }
        return 0;
    }

    static bool DownloadFileCurlOnce(const std::wstring& url, const std::wstring& destFilePath, ModernProgressController* ctrl = nullptr)
    {
        EnsureCurlGlobalInit();

        HANDLE hFile = CreateFileW(destFilePath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile == INVALID_HANDLE_VALUE)
        {
            LOG_ERROR("CreateFileW failed (err=%lu) for %ls", GetLastError(), destFilePath.c_str());
            return false;
        }

        CURL* curl = curl_easy_init();
        if (!curl)
        {
            CloseHandle(hFile);
            DeleteFileW(destFilePath.c_str());
            return false;
        }

        std::string utf8Url = WideToUtf8(url);
        CurlFileWriteContext writeCtx;
        writeCtx.hFile = hFile;

        CurlProgressContext progCtx;
        progCtx.ctrl = ctrl;

        struct curl_slist* headers = nullptr;
        headers = curl_slist_append(headers, "Accept: */*");

        curl_easy_setopt(curl, CURLOPT_URL, utf8Url.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) TrainSimConsistBuilder-Updater/2.0");
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
        curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWriteFileCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &writeCtx);
        if (ctrl)
        {
            curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
            curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, CurlXferInfoCallback);
            curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &progCtx);
        }

        CURLcode res = curl_easy_perform(curl);
        long httpCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        curl_off_t expectedSize = -1;
        curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &expectedSize);

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        CloseHandle(hFile);

        bool success = true;
        if (res != CURLE_OK)
        {
            LOG_WARN("curl_easy_perform failed (%d: %s, downloaded=%llu) for %ls",
                (int)res, curl_easy_strerror(res), writeCtx.totalDownloaded, url.c_str());
            success = false;
        }
        else if (writeCtx.writeError)
        {
            LOG_WARN("WriteFile failed midway (downloaded=%llu)", writeCtx.totalDownloaded);
            success = false;
        }
        else if (httpCode != 200)
        {
            LOG_WARN("Download HTTP status code: %ld for %ls", httpCode, url.c_str());
            success = false;
        }
        else if (expectedSize > 0 && writeCtx.totalDownloaded != static_cast<ULONGLONG>(expectedSize))
        {
            LOG_WARN("Download size mismatch: got %llu, expected %lld", writeCtx.totalDownloaded, (long long)expectedSize);
            success = false;
        }

        if (!success)
        {
            DeleteFileW(destFilePath.c_str());
            return false;
        }
        return true;
    }

    static bool DownloadFileCurl(const std::wstring& url, const std::wstring& destFilePath, ModernProgressController* ctrl = nullptr)
    {
        constexpr int MAX_RETRIES = 3;
        for (int attempt = 1; attempt <= MAX_RETRIES; ++attempt)
        {
            if (ModernProgress_IsCancelled(ctrl)) return false;
            LOG_INFO("Update download attempt %d/%d...", attempt, MAX_RETRIES);
            if (ctrl)
            {
                ModernProgress_SetIndeterminate(ctrl, true);
                if (attempt == 1)
                {
                    ModernProgress_SetStatus(ctrl, L"Connecting to download server...");
                    ModernProgress_SetDetail(ctrl, L"Preparing download...");
                }
                else
                {
                    wchar_t szRetry[96];
                    swprintf_s(szRetry, 96, L"Retrying download (attempt %d of %d)...", attempt, MAX_RETRIES);
                    ModernProgress_SetStatus(ctrl, szRetry);
                    ModernProgress_SetDetail(ctrl, L"Reconnecting...");
                }
            }
            if (DownloadFileCurlOnce(url, destFilePath, ctrl))
            {
                return true;
            }
            if (ModernProgress_IsCancelled(ctrl)) return false;
            if (attempt < MAX_RETRIES)
            {
                Sleep(1000 * attempt);
            }
        }
        return false;
    }

    static bool ParseVersionJsonString(const std::string& json, UpdateInfo& outInfo)
    {
        if (json.empty()) return false;

        std::string version = ExtractJsonString(json, "version");
        int build = ExtractJsonInt(json, "build");
        std::string changelog = ExtractJsonString(json, "changelog");
        std::string downloadUrl = ExtractJsonString(json, "download_url");
        if (downloadUrl.empty()) downloadUrl = ExtractJsonString(json, "download");
        if (downloadUrl.empty()) downloadUrl = ExtractJsonString(json, "download_zip");

        if (version.empty() && build == 0) return false;

        outInfo.remoteVersion = ToWide(version);
        outInfo.remoteBuild = build;
        outInfo.releaseNotes = ToWide(UnescapeJsonString(changelog));
        outInfo.releaseTitle = L"Train Sim Consist Builder v" + outInfo.remoteVersion;

        if (!downloadUrl.empty())
        {
            outInfo.downloadUrl = ToWide(downloadUrl);
        }
        else
        {
            outInfo.downloadUrl = L"https://github.com/devddd963/TrainSimConsistBuilder/releases/latest/download/TrainSimConsistBuilder.zip";
        }

        // Direct, pure build integer comparison against inbuilt compile-time constant
        if (outInfo.remoteBuild > TSCB_BUILD_NUMBER)
        {
            outInfo.isUpdateAvailable = true;
        }
        else
        {
            outInfo.isUpdateAvailable = false;
        }

        return true;
    }

    static bool ParseVersionJsonFile(const std::wstring& filePath, UpdateInfo& outInfo)
    {
        std::ifstream file(filePath, std::ios::in | std::ios::binary);
        if (!file.is_open()) return false;

        std::stringstream ss;
        ss << file.rdbuf();
        file.close();

        return ParseVersionJsonString(ss.str(), outInfo);
    }

    void CleanupOldUpdateFiles()
    {
        std::wstring appDir = GetAppDirectory();
        std::wstring appData = appDir + L"AppData\\";

        DeleteFileW((appData + L"ApplyUpdate.cmd").c_str());

        // Remove entire Temp folder if leftover from previous sessions
        std::wstring tempDir = appData + L"Temp";
        if (PathFileExistsW(tempDir.c_str()))
        {
            std::wstring cmd = L"/c rmdir /s /q \"" + tempDir + L"\"";
            ShellExecuteW(NULL, L"open", L"cmd.exe", cmd.c_str(), NULL, SW_HIDE);
        }

        // Clean up any leftover .old / .tmp files in root directory
        WIN32_FIND_DATAW fd;
        HANDLE hFind = FindFirstFileW((appDir + L"*.old").c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE)
        {
            do {
                DeleteFileW((appDir + fd.cFileName).c_str());
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
        hFind = FindFirstFileW((appDir + L"*.tmp").c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE)
        {
            do {
                DeleteFileW((appDir + fd.cFileName).c_str());
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
    }

    static bool ExtractZipArchive(const std::wstring& zipPath, const std::wstring& destDir)
    {
        CreateDirectoryW(destDir.c_str(), NULL);

        // 1. Try native tar.exe (included in Windows 10 build 17063+ & Windows 11)
        std::wstring tarCmd = L"/c tar.exe -xf \"" + zipPath + L"\" -C \"" + destDir + L"\"";
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"open";
        sei.lpFile = L"cmd.exe";
        sei.lpParameters = tarCmd.c_str();
        sei.nShow = SW_HIDE;

        if (ShellExecuteExW(&sei) && sei.hProcess)
        {
            WaitForSingleObject(sei.hProcess, 30000);
            DWORD exitCode = 1;
            GetExitCodeProcess(sei.hProcess, &exitCode);
            CloseHandle(sei.hProcess);
            if (exitCode == 0) return true;
        }

        // 2. Fallback to PowerShell Expand-Archive
        std::wstring psCmd = L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"Expand-Archive -LiteralPath '" +
            zipPath + L"' -DestinationPath '" + destDir + L"' -Force\"";

        sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"open";
        sei.lpFile = L"powershell.exe";
        sei.lpParameters = psCmd.c_str();
        sei.nShow = SW_HIDE;

        if (ShellExecuteExW(&sei) && sei.hProcess)
        {
            WaitForSingleObject(sei.hProcess, 60000);
            DWORD exitCode = 1;
            GetExitCodeProcess(sei.hProcess, &exitCode);
            CloseHandle(sei.hProcess);
            return (exitCode == 0);
        }

        return false;
    }

    bool DownloadAndApplyUpdate(HWND hWndParent, const UpdateInfo& info)
    {
        if (info.downloadUrl.empty()) return false;

        std::wstring appDir = GetAppDirectory();
        std::wstring tempDir = GetAppTempDirectory();

        std::wstring szZipDownload = tempDir + L"\\TrainSimConsistBuilder_Update.zip";
        std::wstring szStagingDir = tempDir + L"\\UpdateStaging";
        std::wstring szHelperCmd = appDir + L"AppData\\ApplyUpdate.cmd";

        DeleteFileW(szZipDownload.c_str());
        DeleteFileW(szHelperCmd.c_str());

        LOG_INFO("Downloading update package from: %ls", info.downloadUrl.c_str());
        LOG_INFO("Destination zip package: %ls", szZipDownload.c_str());

        bool downloadOk = false;
        bool invalidZip = false;
        bool extractOk = false;
        bool userCancelled = false;

        RunModernProgressDialog(
            hWndParent,
            L"Updating Train Sim Consist Builder",
            L"Connecting to download server...",
            [&](ModernProgressController* ctrl) -> bool {
                downloadOk = DownloadFileCurl(info.downloadUrl, szZipDownload, ctrl);
                if (ModernProgress_IsCancelled(ctrl))
                {
                    userCancelled = true;
                    DeleteFileW(szZipDownload.c_str());
                    return false;
                }
                if (!downloadOk) return false;

                ModernProgress_SetIndeterminate(ctrl, true);
                ModernProgress_SetStatus(ctrl, L"Verifying update archive...");
                ModernProgress_SetDetail(ctrl, L"Checking package integrity...");

                HANDLE hCheck = CreateFileW(szZipDownload.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
                if (hCheck != INVALID_HANDLE_VALUE)
                {
                    DWORD zipHeader = 0;
                    DWORD read = 0;
                    ReadFile(hCheck, &zipHeader, 4, &read, NULL);
                    CloseHandle(hCheck);
                    if ((zipHeader & 0xFFFF) != 0x4B50) // 'PK'
                    {
                        invalidZip = true;
                        DeleteFileW(szZipDownload.c_str());
                        return false;
                    }
                }

                ModernProgress_SetStatus(ctrl, L"Extracting update files...");
                ModernProgress_SetDetail(ctrl, L"Preparing installer staging folder...");
                LOG_INFO("Extracting update archive into staging directory: %ls", szStagingDir.c_str());
                extractOk = ExtractZipArchive(szZipDownload, szStagingDir);
                return extractOk;
            });

        if (userCancelled)
        {
            return false;
        }

        if (!downloadOk)
        {
            int res = ShowModernMessageBox(
                hWndParent,
                L"Unable to download the update package automatically after multiple attempts.\n\n"
                L"Would you like to open the GitHub Releases page in your browser to download it manually?",
                L"Update Download Failed",
                MB_YESNO | MB_ICONERROR
            );
            if (res == IDYES)
            {
                ShellExecuteW(NULL, L"open", L"https://github.com/devddd963/TrainSimConsistBuilder/releases/latest", NULL, NULL, SW_SHOWNORMAL);
            }
            return false;
        }

        if (invalidZip)
        {
            ShowModernMessageBox(hWndParent, L"Downloaded file is not a valid update archive. Update aborted.", L"Security Check", MB_OK | MB_ICONERROR);
            return false;
        }

        if (!extractOk)
        {
            DeleteFileW(szZipDownload.c_str());
            ShowModernMessageBox(hWndParent, L"Failed to extract update files from downloaded archive.", L"Extraction Error", MB_OK | MB_ICONERROR);
            return false;
        }

        // Determine whether current caller process is 64-bit or 32-bit
#if defined(_WIN64)
        bool isCaller64Bit = true;
#else
        bool isCaller64Bit = false;
#endif

        std::wstring targetExeName;
        std::wstring exe64, exe32;
        WIN32_FIND_DATAW fd;
        HANDLE hFind = FindFirstFileW((szStagingDir + L"\\*.exe").c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE)
        {
            do {
                std::wstring name = fd.cFileName;
                if (name.find(L"32.exe") != std::wstring::npos || name.find(L"32") != std::wstring::npos)
                {
                    exe32 = name;
                }
                else
                {
                    exe64 = name;
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }

        if (isCaller64Bit)
        {
            targetExeName = !exe64.empty() ? exe64 : (!exe32.empty() ? exe32 : L"TrainSimConsistBuilder.exe");
        }
        else
        {
            targetExeName = !exe32.empty() ? exe32 : (!exe64.empty() ? exe64 : L"TrainSimConsistBuilder32.exe");
        }

        // Create atomic PID-guarded update batch script:
        // 1. Loops until the specific application PID has completely exited (guarantees zero file-lock errors!)
        // 2. Deletes existing .exe and .dll files in root directory
        // 3. Copies new binaries and assets from UpdateStaging into root
        // 4. Completely deletes the entire Temp directory (rmdir /s /q "%~dp0Temp")
        // 5. Starts the new executable
        // 6. Deletes the batch script itself
        std::ofstream cmdFile(szHelperCmd, std::ios::out | std::ios::trunc);
        if (!cmdFile.is_open())
        {
            ShowModernMessageBox(hWndParent, L"Could not prepare update script.", L"Update Error", MB_OK | MB_ICONERROR);
            return false;
        }

        char szNarrowTarget[MAX_PATH] = { 0 };
        WideCharToMultiByte(CP_ACP, 0, targetExeName.c_str(), -1, szNarrowTarget, MAX_PATH, NULL, NULL);

        cmdFile << "@echo off\r\n";
        cmdFile << "set TARGET_PID=%1\r\n";
        cmdFile << "if \"%TARGET_PID%\"==\"\" goto start_copy\r\n";
        cmdFile << ":wait_loop\r\n";
        cmdFile << "tasklist /fi \"PID eq %TARGET_PID%\" 2>nul | find \"%TARGET_PID%\" >nul\r\n";
        cmdFile << "if not errorlevel 1 (\r\n";
        cmdFile << "    timeout /t 1 /nobreak >nul\r\n";
        cmdFile << "    goto wait_loop\r\n";
        cmdFile << ")\r\n";
        cmdFile << ":start_copy\r\n";
        cmdFile << "timeout /t 1 /nobreak >nul\r\n";
        cmdFile << "del /f /q \"%~dp0..\\*.exe\" >nul 2>&1\r\n";
        cmdFile << "del /f /q \"%~dp0..\\*.dll\" >nul 2>&1\r\n";
        cmdFile << "xcopy /s /e /y /q \"%~dp0Temp\\UpdateStaging\\*\" \"%~dp0..\\\" >nul\r\n";
        cmdFile << "rmdir /s /q \"%~dp0Temp\" >nul 2>&1\r\n";
        cmdFile << "start \"\" \"%~dp0..\\" << szNarrowTarget << "\"\r\n";
        cmdFile << "(goto) 2>nul & del \"%~f0\"\r\n";
        cmdFile.close();

        DWORD curPid = GetCurrentProcessId();
        std::wstring cmdParams = std::to_wstring(curPid) + L" " + targetExeName;

        LOG_INFO("Update package ready. Target executable: %ls. Launching script '%ls' with PID %u...", targetExeName.c_str(), szHelperCmd.c_str(), curPid);

        ShellExecuteW(NULL, L"open", szHelperCmd.c_str(), cmdParams.c_str(), NULL, SW_HIDE);
        ExitProcess(0);
        return true;
    }

    void CheckForUpdates(HWND hWndParent, bool silent)
    {
        std::thread([hWndParent, silent]()
        {
            // Build micro-timestamp cache-buster
            std::wstring cacheBuster = L"?t=" + std::to_wstring(GetTickCount64());

            std::string jsonContent;
            // 1. Primary: Direct GitHub Pages CDN edge (devddd963.github.io)
            bool downloaded = DownloadStringCurl(std::wstring(VERSION_JSON_PRIMARY_URL) + cacheBuster, jsonContent);

            // 2. Secondary: jsDelivr Edge CDN
            if (!downloaded || jsonContent.empty())
            {
                downloaded = DownloadStringCurl(std::wstring(VERSION_JSON_FALLBACK_URL1) + cacheBuster, jsonContent);
            }

            // 3. Tertiary: Direct GitHub Raw
            if (!downloaded || jsonContent.empty())
            {
                downloaded = DownloadStringCurl(std::wstring(VERSION_JSON_FALLBACK_URL2) + cacheBuster, jsonContent);
            }

            if (!downloaded || jsonContent.empty())
            {
                if (!silent)
                {
                    ShowModernMessageBox(hWndParent,
                        L"Unable to check for updates. Please verify your internet connection or try again later.",
                        L"Check for Updates", MB_OK | MB_ICONWARNING);
                }
                return;
            }

            // Read and parse directly from memory buffer
            UpdateInfo info;
            bool parsed = ParseVersionJsonString(jsonContent, info);

            if (!parsed)
            {
                if (!silent)
                {
                    ShowModernMessageBox(hWndParent,
                        L"Unable to parse update information from server.",
                        L"Check for Updates", MB_OK | MB_ICONWARNING);
                }
                return;
            }

            LOG_INFO("Update Check: Local Build %d, Remote Build %d (v%ls)",
                TSCB_BUILD_NUMBER, info.remoteBuild, info.remoteVersion.c_str());

            if (info.isUpdateAvailable)
            {
                std::wstring msg = L"A new update is available!\n\n"
                    L"Current Version: " + std::wstring(TSCB_VERSION_WSTR) + L" (Build " + std::to_wstring(TSCB_BUILD_NUMBER) + L")\n"
                    L"Latest Version: " + (info.remoteVersion.empty() ? std::wstring(TSCB_VERSION_WSTR) : info.remoteVersion) +
                    L" (Build " + std::to_wstring(info.remoteBuild) + L")\n\n";

                if (!info.releaseNotes.empty())
                {
                    msg += L"Changelog: " + info.releaseNotes + L"\n\n";
                }

                msg += L"Would you like to download and install this update now?";

                int result = ShowModernMessageBox(hWndParent, msg.c_str(), L"Update Available", MB_YESNO | MB_ICONINFORMATION);
                if (result == IDYES)
                {
                    DownloadAndApplyUpdate(hWndParent, info);
                }
            }
            else
            {
                if (!silent)
                {
                    std::wstring msg = L"You are using the latest version of " + std::wstring(APP_TITLE) + L".\n\n"
                        L"Version: " + std::wstring(TSCB_VERSION_WSTR) + L"\n"
                        L"Build: " + std::to_wstring(TSCB_BUILD_NUMBER) + L"\n"
                        L"Architecture: " + std::wstring(APP_ARCH);

                    ShowModernMessageBox(hWndParent, msg.c_str(), L"Check for Updates", MB_OK | MB_ICONINFORMATION);
                }
            }
        }).detach();
    }

    void ShowAboutDialog(HWND hWndParent)
    {
        std::wstring msg = std::wstring(APP_TITLE) + L"\n\n" +
            L"Version: " + std::wstring(TSCB_VERSION_WSTR) + L" (Build " + std::to_wstring(TSCB_BUILD_NUMBER) + L")\n" +
            L"Architecture: " + std::wstring(APP_ARCH) + L"\n\n" +
            L"A modern, high-performance visual consist editor and management suite for Open Rails.\n\n" +
            L"Would you like to check for online updates now?";

        int result = ShowModernMessageBox(hWndParent, msg.c_str(), L"About Train Sim Consist Builder", MB_YESNO | MB_ICONINFORMATION);
        if (result == IDYES)
        {
            CheckForUpdates(hWndParent, false /* non-silent */);
        }
    }
}
