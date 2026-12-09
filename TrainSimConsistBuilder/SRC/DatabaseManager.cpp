#include "DatabaseManager.h"
#include "sqlite3/sqlite3.h"
#include "AppLogging.h"
#include <shlwapi.h>
#include <mutex>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace fs = std::filesystem;

#pragma comment(lib, "shlwapi.lib")

namespace DatabaseManager
{
    static sqlite3* g_db = nullptr;
    static std::recursive_mutex g_dbMutex;
    static bool g_isInitialized = false;

    static void SeedDefaultBlueprintRolesInternal();

    // Helper functions for string conversion
    static std::string WideToUtf8(const std::wstring& wstr)
    {
        if (wstr.empty()) return std::string();
        int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), NULL, 0, NULL, NULL);
        std::string str(sizeNeeded, 0);
        WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &str[0], sizeNeeded, NULL, NULL);
        return str;
    }

    static std::wstring Utf8ToWide(const char* utf8Str)
    {
        if (!utf8Str || utf8Str[0] == '\0') return std::wstring();
        int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, utf8Str, -1, NULL, 0);
        std::wstring wstr(sizeNeeded > 0 ? sizeNeeded - 1 : 0, 0);
        if (sizeNeeded > 1)
        {
            MultiByteToWideChar(CP_UTF8, 0, utf8Str, -1, &wstr[0], sizeNeeded);
        }
        return wstr;
    }

    std::wstring GetAppDirectory()
    {
        HMODULE hMod = GetModuleHandleW(L"TSCBCore64.dll");
        if (!hMod) hMod = GetModuleHandleW(L"TSCBCore32.dll");
        if (!hMod) hMod = GetModuleHandleW(NULL);

        wchar_t szPath[MAX_PATH] = { 0 };
        GetModuleFileNameW(hMod, szPath, MAX_PATH);
        PathRemoveFileSpecW(szPath);

        std::wstring dir = szPath;
        if (!dir.empty() && dir.back() != L'\\') dir += L'\\';

        std::wstring appData = dir + L"AppData";
        CreateDirectoryW(appData.c_str(), NULL);

        return dir;
    }

    std::wstring GetDatabaseFilePath()
    {
        return GetAppDirectory() + L"AppData\\TSCB_DATA.db";
    }

    bool Initialize()
    {
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);
        if (g_isInitialized && g_db) return true;

        std::wstring dbPath = GetDatabaseFilePath();

        int rc = sqlite3_open16(
            dbPath.c_str(),
            &g_db
        );

        if (rc != SQLITE_OK)
        {
            LOG_ERROR("DatabaseManager: Failed to open database '%ls', error: %s", dbPath.c_str(), sqlite3_errmsg(g_db));
            if (g_db)
            {
                sqlite3_close(g_db);
                g_db = nullptr;
            }
            return false;
        }

        // Optimize SQLite performance & concurrency with WAL mode
        char* err = nullptr;
        sqlite3_exec(g_db, "PRAGMA journal_mode = WAL;", NULL, NULL, &err);
        sqlite3_exec(g_db, "PRAGMA synchronous = NORMAL;", NULL, NULL, &err);
        sqlite3_exec(g_db, "PRAGMA temp_store = MEMORY;", NULL, NULL, &err);

        // 1. AppSettings table (replaces Windows Registry)
        const char* sqlSettings = 
            "CREATE TABLE IF NOT EXISTS AppSettings ("
            "    key TEXT PRIMARY KEY NOT NULL,"
            "    val TEXT NOT NULL"
            ");";
        sqlite3_exec(g_db, sqlSettings, NULL, NULL, &err);

        // 2. RollingStock table (stores scanned engines and wagons)
        const char* sqlStock = 
            "CREATE TABLE IF NOT EXISTS RollingStock ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    folder TEXT NOT NULL,"
            "    fileName TEXT NOT NULL,"
            "    extension TEXT NOT NULL,"
            "    category TEXT NOT NULL,"
            "    details TEXT NOT NULL,"
            "    lastWriteTime INTEGER DEFAULT 0,"
            "    UNIQUE(folder, fileName)"
            ");"
            "CREATE INDEX IF NOT EXISTS idx_stock_cat ON RollingStock(category);"
            "CREATE INDEX IF NOT EXISTS idx_stock_folder ON RollingStock(folder);";
        sqlite3_exec(g_db, sqlStock, NULL, NULL, &err);
        sqlite3_exec(g_db, "ALTER TABLE RollingStock ADD COLUMN lastWriteTime INTEGER DEFAULT 0;", NULL, NULL, NULL);

        // 3. PoolPresets table
        const char* sqlPoolPresets =
            "CREATE TABLE IF NOT EXISTS PoolPresets ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    name TEXT UNIQUE NOT NULL,"
            "    payload TEXT NOT NULL"
            ");";
        sqlite3_exec(g_db, sqlPoolPresets, NULL, NULL, &err);

        // 4. ReplacementGroups table
        const char* sqlReplGroups =
            "CREATE TABLE IF NOT EXISTS ReplacementGroups ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    name TEXT UNIQUE NOT NULL,"
            "    payload TEXT NOT NULL"
            ");";
        sqlite3_exec(g_db, sqlReplGroups, NULL, NULL, &err);

        // 5. PoolMutationSettings table
        const char* sqlMutation =
            "CREATE TABLE IF NOT EXISTS PoolMutationSettings ("
            "    id INTEGER PRIMARY KEY DEFAULT 1,"
            "    payload TEXT NOT NULL"
            ");";
        sqlite3_exec(g_db, sqlMutation, NULL, NULL, &err);

        // 6. BlueprintRoles table (stores built-in and user-custom role descriptors)
        const char* sqlRoles =
            "CREATE TABLE IF NOT EXISTS BlueprintRoles ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    role_name TEXT UNIQUE NOT NULL,"
            "    category TEXT NOT NULL,"
            "    is_default INTEGER DEFAULT 0"
            ");"
            "CREATE INDEX IF NOT EXISTS idx_roles_cat ON BlueprintRoles(category);";
        sqlite3_exec(g_db, sqlRoles, NULL, NULL, &err);

        // 7. SmsPoolPresets table (stores favorite and reusable SMS sound presets)
        const char* sqlSmsPools =
            "CREATE TABLE IF NOT EXISTS SmsPoolPresets ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    name TEXT UNIQUE NOT NULL,"
            "    category TEXT NOT NULL,"
            "    target_slot TEXT NOT NULL,"
            "    primary_sms TEXT NOT NULL,"
            "    secondary_sms TEXT DEFAULT '',"
            "    payload TEXT NOT NULL,"
            "    created_at DATETIME DEFAULT CURRENT_TIMESTAMP"
            ");"
            "CREATE INDEX IF NOT EXISTS idx_sms_pool_cat ON SmsPoolPresets(category);";
        sqlite3_exec(g_db, sqlSmsPools, NULL, NULL, &err);

        // 8. Consists table (metadata cache for instant cold-start loading; health is always evaluated live)
        const char* sqlConsists =
            "CREATE TABLE IF NOT EXISTS Consists ("
            "    file_name TEXT PRIMARY KEY,"
            "    units_count INTEGER NOT NULL,"
            "    last_write_time INTEGER NOT NULL,"
            "    file_size INTEGER NOT NULL,"
            "    modified_str TEXT DEFAULT ''"
            ");";
        sqlite3_exec(g_db, sqlConsists, NULL, NULL, &err);

        // Presets now operate purely as physical files in SoundStudio\SMS_Stream_Presets (drop legacy table if present)
        sqlite3_exec(g_db, "DROP TABLE IF EXISTS SmsStreamPresets;", NULL, NULL, &err);

        g_isInitialized = true;
        LOG_INFO("DatabaseManager: Successfully opened master database '%ls'", dbPath.c_str());

        // Ensure default seeded roles exist
        SeedDefaultBlueprintRolesInternal();

        // Ensure default seeded SMS presets exist
        SeedDefaultSmsPoolPresetsInternal();

        // Remove old legacy .dat cache files
        CleanupLegacyDatFiles();

        return true;
    }

    void Shutdown()
    {
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);
        if (g_db)
        {
            // Flush WAL log and switch back to DELETE mode so SQLite automatically removes WAL & SHM companion files
            sqlite3_exec(g_db, "PRAGMA journal_mode = DELETE;", NULL, NULL, NULL);
            sqlite3_close(g_db);
            g_db = nullptr;
        }
        g_isInitialized = false;

        // Clean up any remaining WAL or SHM temporary files
        std::wstring dbPath = GetDatabaseFilePath();
        DeleteFileW((dbPath + L"-wal").c_str());
        DeleteFileW((dbPath + L"-shm").c_str());
    }

    void CleanupLegacyDatFiles()
    {
        std::wstring appData = GetAppDirectory() + L"AppData\\";
        DeleteFileW((appData + L"stock_cache.dat").c_str());
        DeleteFileW((appData + L"PoolPreset.dat").c_str());
        DeleteFileW((appData + L"PoolMutation.dat").c_str());
        DeleteFileW((appData + L"ReplacementGroups.dat").c_str());
    }

    // -----------------------------------------------------------------------
    // AppSettings (Key-Value Store)
    // -----------------------------------------------------------------------
    std::wstring GetSetting(const std::wstring& key, const std::wstring& defaultVal)
    {
        if (!g_isInitialized && !Initialize()) return defaultVal;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT val FROM AppSettings WHERE key = ? LIMIT 1;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return defaultVal;

        std::string utfKey = WideToUtf8(key);
        sqlite3_bind_text(stmt, 1, utfKey.c_str(), -1, SQLITE_TRANSIENT);

        std::wstring result = defaultVal;
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            const char* valText = (const char*)sqlite3_column_text(stmt, 0);
            if (valText)
            {
                result = Utf8ToWide(valText);
            }
        }

        sqlite3_finalize(stmt);
        return result;
    }

    void SetSetting(const std::wstring& key, const std::wstring& val)
    {
        if (!g_isInitialized && !Initialize()) return;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "INSERT INTO AppSettings (key, val) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET val = excluded.val;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return;

        std::string utfKey = WideToUtf8(key);
        std::string utfVal = WideToUtf8(val);

        sqlite3_bind_text(stmt, 1, utfKey.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, utfVal.c_str(), -1, SQLITE_TRANSIENT);

        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    int GetSettingInt(const std::wstring& key, int defaultVal)
    {
        std::wstring strVal = GetSetting(key, L"");
        if (strVal.empty()) return defaultVal;
        try {
            return std::stoi(strVal);
        } catch (...) {
            return defaultVal;
        }
    }

    void SetSettingInt(const std::wstring& key, int val)
    {
        SetSetting(key, std::to_wstring(val));
    }

    // -----------------------------------------------------------------------
    // Rolling Stock Cache Persistence & Fast Kernel32 Incremental Sync
    // -----------------------------------------------------------------------
    static std::wstring MakeStockKey(const std::wstring& folder, const std::wstring& fileName, const std::wstring& ext)
    {
        std::wstring k = folder + L"|" + fileName + ext;
        for (auto& c : k) c = towlower(c);
        return k;
    }

    bool LoadStockCache(uint64_t currentSig, std::vector<StockItem>& outCache)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        // Verify Trainset signature stored in DB
        std::wstring sigStr = GetSetting(L"TrainsetSignature", L"0");
        uint64_t dbSig = 0;
        try {
            dbSig = std::stoull(sigStr);
        } catch (...) {
            dbSig = 0;
        }

        if (dbSig != currentSig || currentSig == 0)
        {
            return false; // Cache is stale or non-existent
        }

        const char* sql = "SELECT fileName, category, folder, extension, details, lastWriteTime FROM RollingStock ORDER BY id ASC;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

        std::vector<StockItem> temp;
        temp.reserve(10000);

        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            StockItem item;
            const char* fName = (const char*)sqlite3_column_text(stmt, 0);
            const char* cat   = (const char*)sqlite3_column_text(stmt, 1);
            const char* fol   = (const char*)sqlite3_column_text(stmt, 2);
            const char* ext   = (const char*)sqlite3_column_text(stmt, 3);
            const char* det   = (const char*)sqlite3_column_text(stmt, 4);
            int64_t     lwt   = sqlite3_column_int64(stmt, 5);

            if (fName) item.szFileName  = Utf8ToWide(fName);
            if (cat)   item.szCategory  = Utf8ToWide(cat);
            if (fol)   item.szFolder    = Utf8ToWide(fol);
            if (ext)   item.szExtension = Utf8ToWide(ext);
            if (det)   item.szDetails   = Utf8ToWide(det);
            item.lastWriteTime = (uint64_t)lwt;

            temp.push_back(std::move(item));
        }

        sqlite3_finalize(stmt);

        if (temp.empty()) return false;

        outCache = std::move(temp);
        LOG_INFO("DatabaseManager: Loaded %zu rolling stock items from SQLite master database.", outCache.size());
        return true;
    }

    void SaveStockCache(uint64_t currentSig, const std::vector<StockItem>& cache)
    {
        if (!g_isInitialized && !Initialize()) return;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        sqlite3_exec(g_db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
        sqlite3_exec(g_db, "DELETE FROM RollingStock;", NULL, NULL, NULL);

        const char* sql = "INSERT INTO RollingStock (folder, fileName, extension, category, details, lastWriteTime) VALUES (?, ?, ?, ?, ?, ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            for (const auto& item : cache)
            {
                std::string uFol = WideToUtf8(item.szFolder);
                std::string uName = WideToUtf8(item.szFileName);
                std::string uExt = WideToUtf8(item.szExtension);
                std::string uCat = WideToUtf8(item.szCategory);
                std::string uDet = WideToUtf8(item.szDetails);

                sqlite3_bind_text(stmt, 1, uFol.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, uName.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 3, uExt.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 4, uCat.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 5, uDet.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(stmt, 6, (sqlite3_int64)item.lastWriteTime);

                sqlite3_step(stmt);
                sqlite3_reset(stmt);
            }
            sqlite3_finalize(stmt);
        }

        sqlite3_exec(g_db, "COMMIT;", NULL, NULL, NULL);

        // Update signature in AppSettings
        SetSetting(L"TrainsetSignature", std::to_wstring(currentSig));
        LOG_INFO("DatabaseManager: Saved %zu rolling stock items to SQLite master database.", cache.size());
    }

    bool LoadStockMap(std::unordered_map<std::wstring, StockItem>& outMap)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT fileName, category, folder, extension, details, lastWriteTime FROM RollingStock;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

        outMap.clear();
        outMap.reserve(10000);

        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            StockItem item;
            const char* fName = (const char*)sqlite3_column_text(stmt, 0);
            const char* cat   = (const char*)sqlite3_column_text(stmt, 1);
            const char* fol   = (const char*)sqlite3_column_text(stmt, 2);
            const char* ext   = (const char*)sqlite3_column_text(stmt, 3);
            const char* det   = (const char*)sqlite3_column_text(stmt, 4);
            int64_t     lwt   = sqlite3_column_int64(stmt, 5);

            if (fName) item.szFileName  = Utf8ToWide(fName);
            if (cat)   item.szCategory  = Utf8ToWide(cat);
            if (fol)   item.szFolder    = Utf8ToWide(fol);
            if (ext)   item.szExtension = Utf8ToWide(ext);
            if (det)   item.szDetails   = Utf8ToWide(det);
            item.lastWriteTime = (uint64_t)lwt;

            std::wstring key = MakeStockKey(item.szFolder, item.szFileName, item.szExtension);
            outMap[key] = std::move(item);
        }

        sqlite3_finalize(stmt);
        return true;
    }

    bool SyncStockDiff(
        const std::vector<StockItem>& toInsert,
        const std::vector<StockItem>& toUpdate,
        const std::vector<std::pair<std::wstring, std::wstring>>& toDelete
    )
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        sqlite3_exec(g_db, "BEGIN TRANSACTION;", NULL, NULL, NULL);

        // 1. Process Deletions
        if (!toDelete.empty())
        {
            const char* sqlDel = "DELETE FROM RollingStock WHERE folder = ? AND fileName = ?;";
            sqlite3_stmt* stmtDel = nullptr;
            if (sqlite3_prepare_v2(g_db, sqlDel, -1, &stmtDel, NULL) == SQLITE_OK)
            {
                for (const auto& d : toDelete)
                {
                    std::string uFol = WideToUtf8(d.first);
                    std::string uName = WideToUtf8(d.second);
                    sqlite3_bind_text(stmtDel, 1, uFol.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtDel, 2, uName.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_step(stmtDel);
                    sqlite3_reset(stmtDel);
                }
                sqlite3_finalize(stmtDel);
            }
        }

        // 2. Process Updates
        if (!toUpdate.empty())
        {
            const char* sqlUpd = "UPDATE RollingStock SET category = ?, details = ?, lastWriteTime = ? WHERE folder = ? AND fileName = ?;";
            sqlite3_stmt* stmtUpd = nullptr;
            if (sqlite3_prepare_v2(g_db, sqlUpd, -1, &stmtUpd, NULL) == SQLITE_OK)
            {
                for (const auto& item : toUpdate)
                {
                    std::string uCat = WideToUtf8(item.szCategory);
                    std::string uDet = WideToUtf8(item.szDetails);
                    std::string uFol = WideToUtf8(item.szFolder);
                    std::string uName = WideToUtf8(item.szFileName);

                    sqlite3_bind_text(stmtUpd, 1, uCat.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtUpd, 2, uDet.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_int64(stmtUpd, 3, (sqlite3_int64)item.lastWriteTime);
                    sqlite3_bind_text(stmtUpd, 4, uFol.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtUpd, 5, uName.c_str(), -1, SQLITE_TRANSIENT);

                    sqlite3_step(stmtUpd);
                    sqlite3_reset(stmtUpd);
                }
                sqlite3_finalize(stmtUpd);
            }
        }

        // 3. Process Inserts
        if (!toInsert.empty())
        {
            const char* sqlIns = "INSERT INTO RollingStock (folder, fileName, extension, category, details, lastWriteTime) VALUES (?, ?, ?, ?, ?, ?);";
            sqlite3_stmt* stmtIns = nullptr;
            if (sqlite3_prepare_v2(g_db, sqlIns, -1, &stmtIns, NULL) == SQLITE_OK)
            {
                for (const auto& item : toInsert)
                {
                    std::string uFol = WideToUtf8(item.szFolder);
                    std::string uName = WideToUtf8(item.szFileName);
                    std::string uExt = WideToUtf8(item.szExtension);
                    std::string uCat = WideToUtf8(item.szCategory);
                    std::string uDet = WideToUtf8(item.szDetails);

                    sqlite3_bind_text(stmtIns, 1, uFol.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtIns, 2, uName.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtIns, 3, uExt.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtIns, 4, uCat.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(stmtIns, 5, uDet.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_int64(stmtIns, 6, (sqlite3_int64)item.lastWriteTime);

                    sqlite3_step(stmtIns);
                    sqlite3_reset(stmtIns);
                }
                sqlite3_finalize(stmtIns);
            }
        }

        sqlite3_exec(g_db, "COMMIT;", NULL, NULL, NULL);
        LOG_INFO("DatabaseManager: Incremental Sync Complete: +%zu inserted, ~%zu updated, -%zu deleted.",
            toInsert.size(), toUpdate.size(), toDelete.size());
        return true;
    }

    // -----------------------------------------------------------------------
    // Helper Serializers for Complex Pool & Mutation Objects
    // -----------------------------------------------------------------------
    static std::wstring SerializePoolPreset(const PoolManager::PoolPreset& preset)
    {
        std::wstringstream ss;
        ss << preset.presetName << L"\t" << preset.pools.size() << L"\n";
        for (const auto& pool : preset.pools)
        {
            ss << pool.name << L"\t" 
               << (int)pool.pickMode << L"\t"
               << pool.minCount << L"\t"
               << pool.maxCount << L"\t"
               << (pool.flipAllowed ? 1 : 0) << L"\t"
               << (int)pool.flipPolicy << L"\t"
               << (pool.isCollapsed ? 1 : 0) << L"\t"
               << pool.units.size() << L"\n";

            for (const auto& unit : pool.units)
            {
                ss << unit.szFileName << L"\t"
                   << unit.szFolder << L"\t"
                   << (unit.isEngine ? 1 : 0) << L"\t"
                   << (int)unit.flipMode << L"\n";
            }
        }
        return ss.str();
    }

    static bool DeserializePoolPreset(const std::wstring& data, PoolManager::PoolPreset& outPreset)
    {
        if (data.empty()) return false;
        std::wstringstream ss(data);
        std::wstring line;

        if (!std::getline(ss, line)) return false;
        size_t tab = line.find(L'\t');
        if (tab == std::wstring::npos) return false;
        outPreset.presetName = line.substr(0, tab);
        int poolCount = std::stoi(line.substr(tab + 1));

        outPreset.pools.clear();
        for (int p = 0; p < poolCount; ++p)
        {
            if (!std::getline(ss, line)) break;
            std::wstringstream pss(line);
            PoolManager::ConsistPool pool;
            int pickMode = 0, flipAllowed = 0, flipPolicy = 0, isCollapsed = 0, unitCount = 0;

            std::getline(pss, pool.name, L'\t');
            pss >> pickMode >> pool.minCount >> pool.maxCount >> flipAllowed >> flipPolicy >> isCollapsed >> unitCount;
            pool.pickMode = (PoolManager::PoolPickMode)pickMode;
            pool.flipAllowed = (flipAllowed != 0);
            pool.flipPolicy = (PoolManager::PoolFlipPolicy)flipPolicy;
            pool.isCollapsed = (isCollapsed != 0);

            for (int u = 0; u < unitCount; ++u)
            {
                if (!std::getline(ss, line)) break;
                std::wstringstream uss(line);
                PoolManager::PoolUnit unit;
                int isEng = 1, flipMode = 0;
                std::getline(uss, unit.szFileName, L'\t');
                std::getline(uss, unit.szFolder, L'\t');
                uss >> isEng >> flipMode;
                unit.isEngine = (isEng != 0);
                unit.flipMode = (PoolManager::UnitFlipMode)flipMode;
                pool.units.push_back(std::move(unit));
            }
            outPreset.pools.push_back(std::move(pool));
        }
        return true;
    }

    // -----------------------------------------------------------------------
    // Pool Presets Persistence
    // -----------------------------------------------------------------------
    bool LoadPoolPresets(std::vector<PoolManager::PoolPreset>& outPresets)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT name, payload FROM PoolPresets ORDER BY id ASC;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

        std::vector<PoolManager::PoolPreset> temp;
        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            const char* payload = (const char*)sqlite3_column_text(stmt, 1);
            if (payload)
            {
                std::wstring wPayload = Utf8ToWide(payload);
                PoolManager::PoolPreset preset;
                if (DeserializePoolPreset(wPayload, preset))
                {
                    temp.push_back(std::move(preset));
                }
            }
        }
        sqlite3_finalize(stmt);

        if (temp.empty()) return false;
        outPresets = std::move(temp);
        return true;
    }

    bool SavePoolPresets(const std::vector<PoolManager::PoolPreset>& presets)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        sqlite3_exec(g_db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
        sqlite3_exec(g_db, "DELETE FROM PoolPresets;", NULL, NULL, NULL);

        const char* sql = "INSERT INTO PoolPresets (name, payload) VALUES (?, ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            for (const auto& preset : presets)
            {
                std::string uName = WideToUtf8(preset.presetName);
                std::wstring wPayload = SerializePoolPreset(preset);
                std::string uPayload = WideToUtf8(wPayload);

                sqlite3_bind_text(stmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, uPayload.c_str(), -1, SQLITE_TRANSIENT);

                sqlite3_step(stmt);
                sqlite3_reset(stmt);
            }
            sqlite3_finalize(stmt);
        }

        sqlite3_exec(g_db, "COMMIT;", NULL, NULL, NULL);
        return true;
    }

    // -----------------------------------------------------------------------
    // Replacement Groups Persistence
    // -----------------------------------------------------------------------
    static std::wstring SerializeReplacementGroup(const PoolManager::ReplacementGroup& group)
    {
        std::wstringstream ss;
        std::wstring cat = group.category.empty() ? L"General" : group.category;
        ss << group.name << L"\t" << (group.isCollapsed ? 1 : 0) << L"\t" << group.units.size() << L"\t" << cat << L"\t"
           << (int)group.pickMode << L"\t" << (int)group.flipPolicy << L"\n";
        for (const auto& unit : group.units)
        {
            ss << unit.szFileName << L"\t"
               << unit.szFolder << L"\t"
               << (unit.isEngine ? 1 : 0) << L"\t"
               << (int)unit.flipMode << L"\n";
        }
        return ss.str();
    }

    static bool DeserializeReplacementGroup(const std::wstring& data, PoolManager::ReplacementGroup& outGroup)
    {
        if (data.empty()) return false;
        std::wstringstream ss(data);
        std::wstring line;

        if (!std::getline(ss, line)) return false;
        std::wstringstream lss(line);
        int isCollapsed = 0, unitCount = 0;
        std::getline(lss, outGroup.name, L'\t');
        std::wstring sCol, sCnt;
        std::getline(lss, sCol, L'\t');
        std::getline(lss, sCnt, L'\t');
        isCollapsed = _wtoi(sCol.c_str());
        unitCount = _wtoi(sCnt.c_str());
        outGroup.isCollapsed = (isCollapsed != 0);

        if (!std::getline(lss, outGroup.category, L'\t'))
        {
            outGroup.category = L"";
        }

        std::wstring sPickMode, sFlipPolicy;
        if (std::getline(lss, sPickMode, L'\t') && !sPickMode.empty())
        {
            outGroup.pickMode = (PoolManager::PoolPickMode)_wtoi(sPickMode.c_str());
        }
        else
        {
            outGroup.pickMode = PoolManager::PoolPickMode::Random;
        }

        if (std::getline(lss, sFlipPolicy, L'\t') && !sFlipPolicy.empty())
        {
            outGroup.flipPolicy = (PoolManager::PoolFlipPolicy)_wtoi(sFlipPolicy.c_str());
        }
        else
        {
            outGroup.flipPolicy = PoolManager::PoolFlipPolicy::ForwardOnly;
        }

        outGroup.units.clear();
        for (int u = 0; u < unitCount; ++u)
        {
            if (!std::getline(ss, line)) break;
            std::wstringstream uss(line);
            PoolManager::PoolUnit unit;
            int isEng = 1, flipMode = 0;
            std::getline(uss, unit.szFileName, L'\t');
            std::getline(uss, unit.szFolder, L'\t');
            uss >> isEng >> flipMode;
            unit.isEngine = (isEng != 0);
            unit.flipMode = (PoolManager::UnitFlipMode)flipMode;
            outGroup.units.push_back(std::move(unit));
        }
        return true;
    }

    bool LoadReplacementGroups(std::vector<PoolManager::ReplacementGroup>& outGroups)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT name, payload FROM ReplacementGroups ORDER BY id ASC;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

        std::vector<PoolManager::ReplacementGroup> temp;
        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            const char* payload = (const char*)sqlite3_column_text(stmt, 1);
            if (payload)
            {
                std::wstring wPayload = Utf8ToWide(payload);
                PoolManager::ReplacementGroup group;
                if (DeserializeReplacementGroup(wPayload, group))
                {
                    temp.push_back(std::move(group));
                }
            }
        }
        sqlite3_finalize(stmt);

        if (temp.empty()) return false;
        outGroups = std::move(temp);
        return true;
    }

    bool SaveReplacementGroups(const std::vector<PoolManager::ReplacementGroup>& groups)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        sqlite3_exec(g_db, "BEGIN TRANSACTION;", NULL, NULL, NULL);
        sqlite3_exec(g_db, "DELETE FROM ReplacementGroups;", NULL, NULL, NULL);

        const char* sql = "INSERT INTO ReplacementGroups (name, payload) VALUES (?, ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            for (const auto& group : groups)
            {
                std::string uName = WideToUtf8(group.category + L"\x1F" + group.name);
                std::wstring wPayload = SerializeReplacementGroup(group);
                std::string uPayload = WideToUtf8(wPayload);

                sqlite3_bind_text(stmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, uPayload.c_str(), -1, SQLITE_TRANSIENT);

                sqlite3_step(stmt);
                sqlite3_reset(stmt);
            }
            sqlite3_finalize(stmt);
        }

        sqlite3_exec(g_db, "COMMIT;", NULL, NULL, NULL);
        return true;
    }

    // -----------------------------------------------------------------------
    // Pool Mutation Settings Persistence
    // -----------------------------------------------------------------------
    bool LoadMutationSettings(PoolMutator::MutatorSavedSettings& outSettings)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT payload FROM PoolMutationSettings WHERE id = 1 LIMIT 1;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

        bool found = false;
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            const char* payload = (const char*)sqlite3_column_text(stmt, 0);
            if (payload)
            {
                std::wstring wData = Utf8ToWide(payload);
                std::wstringstream ss(wData);
                int createClones = 0;

                ss >> outSettings.activeTab
                   >> outSettings.selectedPresetIdx
                   >> outSettings.countMode
                   >> outSettings.customCount
                   >> createClones
                   >> outSettings.insertSource
                   >> outSettings.selectedGroupIdx
                   >> outSettings.insertCount
                   >> outSettings.posMode;

                outSettings.createClones = (createClones != 0);

                ss >> outSettings.cloneSuffix;
                if (outSettings.cloneSuffix == L"-") outSettings.cloneSuffix.clear();

                ss >> outSettings.positionIndexText;
                if (outSettings.positionIndexText == L"-") outSettings.positionIndexText.clear();

                int pCount = 0;
                if (ss >> pCount)
                {
                    outSettings.selectedPoolIndices.clear();
                    for (int i = 0; i < pCount; ++i) {
                        int val = 0;
                        ss >> val;
                        outSettings.selectedPoolIndices.push_back(val);
                    }
                }

                int prCount = 0;
                if (ss >> prCount)
                {
                    outSettings.selectedPresetIndices.clear();
                    for (int i = 0; i < prCount; ++i) {
                        int val = 0;
                        ss >> val;
                        outSettings.selectedPresetIndices.push_back(val);
                    }
                }

                int grpCount = 0;
                if (ss >> grpCount)
                {
                    outSettings.selectedGroupIndices.clear();
                    for (int i = 0; i < grpCount; ++i) {
                        int val = 0;
                        ss >> val;
                        outSettings.selectedGroupIndices.push_back(val);
                    }
                }

                found = true;
            }
        }
        sqlite3_finalize(stmt);
        return found;
    }

    bool SaveMutationSettings(const PoolMutator::MutatorSavedSettings& settings)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        std::wstringstream ss;
        ss << settings.activeTab << L" "
           << settings.selectedPresetIdx << L" "
           << settings.countMode << L" "
           << settings.customCount << L" "
           << (settings.createClones ? 1 : 0) << L" "
           << settings.insertSource << L" "
           << settings.selectedGroupIdx << L" "
           << settings.insertCount << L" "
           << settings.posMode << L" "
           << (settings.cloneSuffix.empty() ? L"-" : settings.cloneSuffix) << L" "
           << (settings.positionIndexText.empty() ? L"-" : settings.positionIndexText) << L" ";

        ss << settings.selectedPoolIndices.size() << L" ";
        for (int v : settings.selectedPoolIndices) ss << v << L" ";

        ss << settings.selectedPresetIndices.size() << L" ";
        for (int v : settings.selectedPresetIndices) ss << v << L" ";

        ss << settings.selectedGroupIndices.size() << L" ";
        for (int v : settings.selectedGroupIndices) ss << v << L" ";

        std::wstring wPayload = ss.str();
        std::string uPayload = WideToUtf8(wPayload);

        const char* sql = "INSERT INTO PoolMutationSettings (id, payload) VALUES (1, ?) ON CONFLICT(id) DO UPDATE SET payload = excluded.payload;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            sqlite3_bind_text(stmt, 1, uPayload.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            return true;
        }

        return false;
    }

    // -----------------------------------------------------------------------
    // Blueprint Roles Management (Train Config Studio)
    // -----------------------------------------------------------------------

    static void SeedDefaultBlueprintRolesInternal()
    {
        if (!g_db) return;

        // Check if any roles exist
        sqlite3_stmt* stmt = nullptr;
        int count = 0;
        if (sqlite3_prepare_v2(g_db, "SELECT COUNT(*) FROM BlueprintRoles;", -1, &stmt, NULL) == SQLITE_OK)
        {
            if (sqlite3_step(stmt) == SQLITE_ROW)
            {
                count = sqlite3_column_int(stmt, 0);
            }
            sqlite3_finalize(stmt);
        }

        if (count == 0)
        {
            struct SeedRole {
                const wchar_t* name;
                const wchar_t* category;
            };

            const SeedRole defaults[] = {
                // Locomotives & Cabs
                { L"LeadLoco", L"Locomotives & Cabs" },
                { L"EndLoco", L"Locomotives & Cabs" },
                { L"DrivingCab", L"Locomotives & Cabs" },
                { L"Banker", L"Locomotives & Cabs" },

                // Passenger & Coaches
                { L"Passenger", L"Coaches" },
                { L"ChairCar", L"Coaches" },
                { L"ExecutiveChairCar", L"Coaches" },
                { L"Sleeper", L"Coaches" },
                { L"FirstAC", L"Coaches" },
                { L"ThirdAC", L"Coaches" },
                { L"PantryCar", L"Coaches" },
                { L"LuggageRake", L"Coaches" },
                { L"BrakeVan", L"Coaches" },

                // Freight
                { L"Freight", L"Freight" },
                { L"BoxN", L"Freight" },
                { L"BCN", L"Freight" },
                { L"Tanker", L"Freight" },
                { L"FlatCar", L"Freight" },
                { L"Container", L"Freight" },
            };

            const char* insSql = "INSERT OR IGNORE INTO BlueprintRoles (role_name, category, is_default) VALUES (?, ?, 1);";
            for (const auto& sr : defaults)
            {
                sqlite3_stmt* insStmt = nullptr;
                if (sqlite3_prepare_v2(g_db, insSql, -1, &insStmt, NULL) == SQLITE_OK)
                {
                    std::string uName = WideToUtf8(sr.name);
                    std::string uCat = WideToUtf8(sr.category);
                    sqlite3_bind_text(insStmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(insStmt, 2, uCat.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_step(insStmt);
                    sqlite3_finalize(insStmt);
                }
            }
        }
    }

    bool LoadBlueprintRoles(std::vector<BlueprintRoleItem>& outRoles)
    {
        outRoles.clear();
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT id, role_name, category, is_default FROM BlueprintRoles ORDER BY category ASC, role_name ASC;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            while (sqlite3_step(stmt) == SQLITE_ROW)
            {
                BlueprintRoleItem item;
                item.id = sqlite3_column_int(stmt, 0);
                const char* uName = (const char*)sqlite3_column_text(stmt, 1);
                const char* uCat = (const char*)sqlite3_column_text(stmt, 2);
                item.roleName = uName ? Utf8ToWide(uName) : L"";
                item.category = uCat ? Utf8ToWide(uCat) : L"Custom";
                item.isDefault = (sqlite3_column_int(stmt, 3) != 0);

                if (!item.roleName.empty())
                {
                    outRoles.push_back(item);
                }
            }
            sqlite3_finalize(stmt);
            return true;
        }

        return false;
    }

    bool AddBlueprintRole(const std::wstring& roleName, const std::wstring& category, bool isDefault)
    {
        if (roleName.empty()) return false;
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "INSERT OR IGNORE INTO BlueprintRoles (role_name, category, is_default) VALUES (?, ?, ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            std::string uName = WideToUtf8(roleName);
            std::string uCat = WideToUtf8(!category.empty() ? category : L"Custom");
            sqlite3_bind_text(stmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 2, uCat.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 3, isDefault ? 1 : 0);
            int rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            return (rc == SQLITE_DONE || rc == SQLITE_OK);
        }

        return false;
    }

    bool DeleteBlueprintRole(const std::wstring& roleName)
    {
        if (roleName.empty()) return false;
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "DELETE FROM BlueprintRoles WHERE role_name = ?;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) == SQLITE_OK)
        {
            std::string uName = WideToUtf8(roleName);
            sqlite3_bind_text(stmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
            int rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            return (rc == SQLITE_DONE || rc == SQLITE_OK);
        }

        return false;
    }

    bool RestoreDefaultBlueprintRoles()
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        struct SeedRole {
            const wchar_t* name;
            const wchar_t* category;
        };

        const SeedRole defaults[] = {
            // Locomotives & Cabs
            { L"LeadLoco", L"Locomotives & Cabs" },
            { L"EndLoco", L"Locomotives & Cabs" },
            { L"DrivingCab", L"Locomotives & Cabs" },
            { L"Banker", L"Locomotives & Cabs" },

            // Passenger & Coaches
            { L"Passenger", L"Coaches" },
            { L"ChairCar", L"Coaches" },
            { L"ExecutiveChairCar", L"Coaches" },
            { L"Sleeper", L"Coaches" },
            { L"FirstAC", L"Coaches" },
            { L"ThirdAC", L"Coaches" },
            { L"PantryCar", L"Coaches" },
            { L"LuggageRake", L"Coaches" },
            { L"BrakeVan", L"Coaches" },

            // Freight
            { L"Freight", L"Freight" },
            { L"BoxN", L"Freight" },
            { L"BCN", L"Freight" },
            { L"Tanker", L"Freight" },
            { L"FlatCar", L"Freight" },
            { L"Container", L"Freight" },
        };

        const char* insSql = "INSERT OR IGNORE INTO BlueprintRoles (role_name, category, is_default) VALUES (?, ?, 1);";
        for (const auto& sr : defaults)
        {
            sqlite3_stmt* insStmt = nullptr;
            if (sqlite3_prepare_v2(g_db, insSql, -1, &insStmt, NULL) == SQLITE_OK)
            {
                std::string uName = WideToUtf8(sr.name);
                std::string uCat = WideToUtf8(sr.category);
                sqlite3_bind_text(insStmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(insStmt, 2, uCat.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_step(insStmt);
                sqlite3_finalize(insStmt);
            }
        }
        return true;
    }

    // -----------------------------------------------------------------------
    // SMS Pool Presets Persistence
    // -----------------------------------------------------------------------

    void SeedDefaultSmsPoolPresetsInternal()
    {
        if (!g_db) return;
        // User requested: do NOT create or seed default/existing presets.
        // Clean up previously seeded default presets if present.
        const char* cleanSql = "DELETE FROM SmsPoolPresets WHERE name IN ("
            "'LHB AC Passenger Coach Sound',"
            "'ICF Passenger Coach Sound',"
            "'Freight Wagon (BOXN / BCN) Sound',"
            "'WAP-7 / WAG-9 3-Phase Electric Loco',"
            "'WDM-3A / WDG-3A Alco Diesel Loco',"
            "'ORTS 3D Cab Ambience & Horn'"
            ");";
        sqlite3_exec(g_db, cleanSql, NULL, NULL, NULL);
    }

    bool LoadSmsPoolPresets(std::vector<SmsPoolPresetItem>& outPresets)
    {
        outPresets.clear();
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* sql = "SELECT id, name, category, target_slot, primary_sms, secondary_sms, payload, created_at FROM SmsPoolPresets ORDER BY category ASC, name ASC;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            SmsPoolPresetItem item;
            item.id = sqlite3_column_int(stmt, 0);

            const char* name = (const char*)sqlite3_column_text(stmt, 1);
            if (name) item.name = Utf8ToWide(name);

            const char* cat = (const char*)sqlite3_column_text(stmt, 2);
            if (cat) item.category = Utf8ToWide(cat);

            const char* slot = (const char*)sqlite3_column_text(stmt, 3);
            if (slot) item.targetSlot = Utf8ToWide(slot);

            const char* pri = (const char*)sqlite3_column_text(stmt, 4);
            if (pri) item.primarySms = Utf8ToWide(pri);

            const char* sec = (const char*)sqlite3_column_text(stmt, 5);
            if (sec) item.secondarySms = Utf8ToWide(sec);

            const char* pay = (const char*)sqlite3_column_text(stmt, 6);
            if (pay) item.payload = Utf8ToWide(pay);

            const char* cr = (const char*)sqlite3_column_text(stmt, 7);
            if (cr) item.createdAt = Utf8ToWide(cr);

            outPresets.push_back(std::move(item));
        }
        sqlite3_finalize(stmt);
        return true;
    }

    bool SaveSmsPoolPreset(SmsPoolPresetItem& preset)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        std::string uName = WideToUtf8(preset.name);
        std::string uCat = WideToUtf8(preset.category);
        std::string uSlot = WideToUtf8(preset.targetSlot);
        std::string uPri = WideToUtf8(preset.primarySms);
        std::string uSec = WideToUtf8(preset.secondarySms);
        std::string uPay = WideToUtf8(preset.payload);

        if (preset.id <= 0)
        {
            const char* insSql = "INSERT INTO SmsPoolPresets (name, category, target_slot, primary_sms, secondary_sms, payload) VALUES (?, ?, ?, ?, ?, ?);";
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(g_db, insSql, -1, &stmt, NULL) == SQLITE_OK)
            {
                sqlite3_bind_text(stmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, uCat.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 3, uSlot.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 4, uPri.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 5, uSec.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 6, uPay.c_str(), -1, SQLITE_TRANSIENT);

                int rc = sqlite3_step(stmt);
                sqlite3_finalize(stmt);
                if (rc == SQLITE_DONE)
                {
                    preset.id = (int)sqlite3_last_insert_rowid(g_db);
                    return true;
                }
            }
        }
        else
        {
            const char* updSql = "UPDATE SmsPoolPresets SET name = ?, category = ?, target_slot = ?, primary_sms = ?, secondary_sms = ?, payload = ? WHERE id = ?;";
            sqlite3_stmt* stmt = nullptr;
            if (sqlite3_prepare_v2(g_db, updSql, -1, &stmt, NULL) == SQLITE_OK)
            {
                sqlite3_bind_text(stmt, 1, uName.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, uCat.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 3, uSlot.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 4, uPri.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 5, uSec.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 6, uPay.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int(stmt, 7, preset.id);

                int rc = sqlite3_step(stmt);
                sqlite3_finalize(stmt);
                return (rc == SQLITE_DONE);
            }
        }
        return false;
    }

    bool DeleteSmsPoolPreset(int id)
    {
        if (!g_isInitialized && !Initialize()) return false;
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);

        const char* delSql = "DELETE FROM SmsPoolPresets WHERE id = ?;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, delSql, -1, &stmt, NULL) == SQLITE_OK)
        {
            sqlite3_bind_int(stmt, 1, id);
            int rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            return (rc == SQLITE_DONE);
        }
        return false;
    }

    static std::wstring SerializeStreamPresetCard(const StreamPresetCard& card)
    {
        std::wstringstream ss;
        ss << (card.isCollapsed ? 1 : 0) << L"\n";
        ss << card.streams.size() << L"\n";

        for (const auto& st : card.streams)
        {
            ss << (st.name.empty() ? L"-" : st.name) << L"\t"
               << (st.category.empty() ? L"-" : st.category) << L"\t"
               << st.priority << L"\t"
               << st.volume << L"\t"
               << (st.isStereo ? 1 : 0) << L"\t"
               << (st.primaryWav.empty() ? L"-" : st.primaryWav) << L"\n";

            ss << st.triggers.size() << L"\n";
            for (const auto& tr : st.triggers)
            {
                ss << (tr.triggerType.empty() ? L"-" : tr.triggerType) << L"\t"
                   << tr.triggerId << L"\t"
                   << (tr.variableCondition.empty() ? L"-" : tr.variableCondition) << L"\t"
                   << (tr.actionType.empty() ? L"-" : tr.actionType) << L"\t"
                   << tr.actionParam << L"\t"
                   << tr.declaredFiles << L"\t"
                   << tr.files.size() << L"\n";

                for (const auto& f : tr.files)
                {
                    ss << (f.fileName.empty() ? L"-" : f.fileName) << L"\t"
                       << f.flag << L"\t"
                       << (f.resolvedDiskPath.empty() ? L"-" : f.resolvedDiskPath) << L"\n";
                }
            }

            ss << st.curves.size() << L"\n";
            for (const auto& cv : st.curves)
            {
                ss << (cv.curveType.empty() ? L"-" : cv.curveType) << L"\t"
                   << (cv.controlType.empty() ? L"-" : cv.controlType) << L"\t"
                   << cv.granularity << L"\t"
                   << cv.points.size() << L"\n";

                for (const auto& pt : cv.points)
                {
                    ss << pt.x << L"\t" << pt.y << L"\n";
                }
            }
        }
        return ss.str();
    }

    static bool DeserializeStreamPresetCard(const std::wstring& wPayload, StreamPresetCard& outCard)
    {
        std::wstringstream ss(wPayload);
        std::wstring line;

        if (!std::getline(ss, line)) return false;
        outCard.isCollapsed = (_wtoi(line.c_str()) != 0);

        if (!std::getline(ss, line)) return false;
        int streamCount = _wtoi(line.c_str());

        outCard.streams.clear();
        for (int s = 0; s < streamCount; ++s)
        {
            if (!std::getline(ss, line)) break;
            std::wstringstream lss(line);
            StreamPresetItem st;
            st.id = s + 1;
            std::getline(lss, st.name, L'\t');
            if (st.name == L"-") st.name.clear();
            std::getline(lss, st.category, L'\t');
            if (st.category == L"-") st.category.clear();

            std::wstring sPri, sVol, sStereo, sWav;
            std::getline(lss, sPri, L'\t'); st.priority = _wtoi(sPri.c_str());
            std::getline(lss, sVol, L'\t'); st.volume = (float)_wtof(sVol.c_str());
            std::getline(lss, sStereo, L'\t'); st.isStereo = (_wtoi(sStereo.c_str()) != 0);
            std::getline(lss, st.primaryWav, L'\t');
            if (st.primaryWav == L"-") st.primaryWav.clear();

            if (std::getline(ss, line))
            {
                int trCount = _wtoi(line.c_str());
                for (int t = 0; t < trCount; ++t)
                {
                    if (!std::getline(ss, line)) break;
                    std::wstringstream trss(line);
                    SmsTrigger tr;
                    std::getline(trss, tr.triggerType, L'\t'); if (tr.triggerType == L"-") tr.triggerType.clear();
                    std::wstring sId, sCond, sAct, sParam, sDecl, sNumF;
                    std::getline(trss, sId, L'\t'); tr.triggerId = _wtoi(sId.c_str());
                    std::getline(trss, sCond, L'\t'); tr.variableCondition = (sCond == L"-") ? L"" : sCond;
                    std::getline(trss, sAct, L'\t'); tr.actionType = (sAct == L"-") ? L"" : sAct;
                    std::getline(trss, sParam, L'\t'); tr.actionParam = (float)_wtof(sParam.c_str());
                    std::getline(trss, sDecl, L'\t'); tr.declaredFiles = _wtoi(sDecl.c_str());
                    std::getline(trss, sNumF, L'\t'); int numF = _wtoi(sNumF.c_str());

                    for (int f = 0; f < numF; ++f)
                    {
                        if (!std::getline(ss, line)) break;
                        std::wstringstream fss(line);
                        SmsFileRef fRef;
                        std::getline(fss, fRef.fileName, L'\t'); if (fRef.fileName == L"-") fRef.fileName.clear();
                        std::wstring sFlag;
                        std::getline(fss, sFlag, L'\t'); fRef.flag = _wtoi(sFlag.c_str());
                        std::wstring sResolved;
                        if (std::getline(fss, sResolved, L'\t'))
                        {
                            if (sResolved != L"-" && !sResolved.empty())
                            {
                                fRef.resolvedDiskPath = sResolved;
                                fRef.existsOnDisk = (GetFileAttributesW(sResolved.c_str()) != INVALID_FILE_ATTRIBUTES);
                            }
                        }
                        tr.files.push_back(fRef);
                    }
                    st.triggers.push_back(tr);
                }
            }

            if (std::getline(ss, line))
            {
                int cvCount = _wtoi(line.c_str());
                for (int cv = 0; cv < cvCount; ++cv)
                {
                    if (!std::getline(ss, line)) break;
                    std::wstringstream cvss(line);
                    SmsCurve curve;
                    std::getline(cvss, curve.curveType, L'\t'); if (curve.curveType == L"-") curve.curveType.clear();
                    std::getline(cvss, curve.controlType, L'\t'); if (curve.controlType == L"-") curve.controlType.clear();
                    std::wstring sGran, sNumPts;
                    std::getline(cvss, sGran, L'\t'); curve.granularity = (float)_wtof(sGran.c_str());
                    std::getline(cvss, sNumPts, L'\t'); int numPts = _wtoi(sNumPts.c_str());

                    for (int pt = 0; pt < numPts; ++pt)
                    {
                        if (!std::getline(ss, line)) break;
                        std::wstringstream ptss(line);
                        SmsCurvePoint p;
                        std::wstring sX, sY;
                        std::getline(ptss, sX, L'\t'); p.x = (float)_wtof(sX.c_str());
                        std::getline(ptss, sY, L'\t'); p.y = (float)_wtof(sY.c_str());
                        curve.points.push_back(p);
                    }
                    st.curves.push_back(curve);
                }
            }

            outCard.streams.push_back(st);
        }
        return true;
    }

    std::wstring GetSmsPresetsRootDir()
    {
        return GetAppDirectory() + L"SoundStudio\\SMS_Stream_Presets";
    }

    std::wstring SanitizePresetFileName(const std::wstring& name)
    {
        std::wstring result = name;
        for (auto& ch : result)
        {
            if (ch == L'/' || ch == L'\\' || ch == L':' || ch == L'*' || ch == L'?' || ch == L'\"' || ch == L'<' || ch == L'>' || ch == L'|')
            {
                ch = L'_';
            }
        }
        return result;
    }

    static bool SaveStreamPresetCardToFile(const StreamPresetCard& card, const std::wstring& filePath)
    {
        try
        {
            fs::path p(filePath);
            if (!fs::exists(p.parent_path()))
            {
                fs::create_directories(p.parent_path());
            }

            std::ofstream ofs(filePath, std::ios::out | std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return false;

            std::wstringstream ss;
            ss << L"[Preset]\n";
            ss << L"Name=" << card.name << L"\n";
            ss << L"Category=" << card.category << L"\n";
            ss << L"IsCollapsed=" << (card.isCollapsed ? 1 : 0) << L"\n";
            ss << L"\n[StreamsPayload]\n";
            ss << SerializeStreamPresetCard(card);

            std::string u8 = WideToUtf8(ss.str());
            ofs.write(u8.data(), u8.size());
            ofs.close();
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    static bool LoadStreamPresetCardFromFile(const std::wstring& filePath, StreamPresetCard& outCard, const std::wstring& rootDir)
    {
        try
        {
            std::ifstream ifs(filePath, std::ios::in | std::ios::binary);
            if (!ifs.is_open()) return false;

            std::string u8((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            ifs.close();

            std::wstring wContent = Utf8ToWide(u8.c_str());
            if (wContent.empty()) return false;

            outCard = StreamPresetCard();
            outCard.filePath = filePath;
            try
            {
                outCard.relativePath = fs::relative(filePath, rootDir).wstring();
            }
            catch (...)
            {
                outCard.relativePath = fs::path(filePath).filename().wstring();
            }

            // Determine category from folder structure
            try
            {
                fs::path parentRel = fs::relative(fs::path(filePath).parent_path(), rootDir);
                std::wstring catRel = parentRel.wstring();
                if (!catRel.empty() && catRel != L".")
                {
                    outCard.category = catRel;
                }
                else
                {
                    outCard.category = L"AI_HORNS";
                }
            }
            catch (...)
            {
                outCard.category = L"AI_HORNS";
            }

            std::wstringstream ss(wContent);
            std::wstring line;
            bool inPayload = false;
            std::wstringstream payloadSs;

            while (std::getline(ss, line))
            {
                if (!line.empty() && line.back() == L'\r') line.pop_back();

                if (line == L"[StreamsPayload]")
                {
                    inPayload = true;
                    continue;
                }

                if (!inPayload)
                {
                    if (line.rfind(L"Name=", 0) == 0)
                    {
                        outCard.name = line.substr(5);
                    }
                    else if (line.rfind(L"Category=", 0) == 0)
                    {
                        if (outCard.category.empty() || outCard.category == L"Custom")
                        {
                            outCard.category = line.substr(9);
                        }
                    }
                    else if (line.rfind(L"IsCollapsed=", 0) == 0)
                    {
                        outCard.isCollapsed = (_wtoi(line.substr(12).c_str()) != 0);
                    }
                }
                else
                {
                    payloadSs << line << L"\n";
                }
            }

            if (outCard.name.empty())
            {
                outCard.name = fs::path(filePath).stem().wstring();
            }

            std::wstring pStr = payloadSs.str();
            if (!pStr.empty())
            {
                DeserializeStreamPresetCard(pStr, outCard);
            }
            else
            {
                DeserializeStreamPresetCard(wContent, outCard);
            }

            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    std::vector<std::wstring> GetSmsPresetCategories()
    {
        std::vector<std::wstring> cats;
        std::wstring root = GetSmsPresetsRootDir();
        try
        {
            if (fs::exists(root))
            {
                for (const auto& entry : fs::directory_iterator(root))
                {
                    if (entry.is_directory())
                    {
                        std::wstring catName = entry.path().filename().wstring();
                        if (!catName.empty() && std::find(cats.begin(), cats.end(), catName) == cats.end())
                        {
                            cats.push_back(catName);
                        }
                    }
                }
            }
        }
        catch (...) {}

        if (std::find(cats.begin(), cats.end(), L"AI_HORNS") == cats.end())
        {
            cats.insert(cats.begin(), L"AI_HORNS");
        }
        std::sort(cats.begin(), cats.end());
        return cats;
    }

    bool DeleteStreamPresetFile(const StreamPresetCard& card)
    {
        try
        {
            if (!card.filePath.empty() && fs::exists(card.filePath))
            {
                fs::remove(card.filePath);
                return true;
            }
            std::wstring root = GetSmsPresetsRootDir();
            std::wstring cat = !card.category.empty() ? SanitizePresetFileName(card.category) : L"AI_HORNS";
            std::wstring fName = !card.name.empty() ? SanitizePresetFileName(card.name) : L"Preset";
            std::wstring targetPath = root + L"\\" + cat + L"\\" + fName + L".smspreset";
            if (fs::exists(targetPath))
            {
                fs::remove(targetPath);
                return true;
            }
        }
        catch (...) {}
        return false;
    }

    bool LoadStreamPresets(std::vector<StreamPresetCard>& outCards)
    {
        std::wstring root = GetSmsPresetsRootDir();
        try
        {
            if (!fs::exists(root))
            {
                std::wstring legacyRoot = GetAppDirectory() + L"SoundData\\SMS_Presets";
                if (fs::exists(legacyRoot))
                {
                    try { fs::copy(legacyRoot, root, fs::copy_options::recursive | fs::copy_options::overwrite_existing); } catch (...) {}
                }
                if (!fs::exists(root))
                {
                    fs::create_directories(root);
                }
            }
        }
        catch (...) {}

        outCards.clear();
        try
        {
            if (fs::exists(root))
            {
                for (const auto& entry : fs::recursive_directory_iterator(root))
                {
                    if (entry.is_regular_file())
                    {
                        std::wstring ext = entry.path().extension().wstring();
                        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
                        if (ext == L".smspreset" || ext == L".preset")
                        {
                            StreamPresetCard card;
                            if (LoadStreamPresetCardFromFile(entry.path().wstring(), card, root))
                            {
                                outCards.push_back(std::move(card));
                            }
                        }
                    }
                }
            }
        }
        catch (...) {}

        // Sort by category then by name
        std::sort(outCards.begin(), outCards.end(), [](const StreamPresetCard& a, const StreamPresetCard& b) {
            if (a.category != b.category) return a.category < b.category;
            return a.name < b.name;
        });

        for (size_t i = 0; i < outCards.size(); ++i)
        {
            outCards[i].id = (int)i + 1;
        }

        return true;
    }

    bool SaveStreamPresets(std::vector<StreamPresetCard>& cards)
    {
        std::wstring root = GetSmsPresetsRootDir();
        try { if (!fs::exists(root)) fs::create_directories(root); } catch (...) {}

        for (auto& card : cards)
        {
            if (card.category.empty()) card.category = L"AI_HORNS";
            std::wstring catClean = SanitizePresetFileName(card.category);
            std::wstring nameClean = SanitizePresetFileName(card.name.empty() ? L"Preset" : card.name);

            std::wstring catDir = root + L"\\" + catClean;
            std::wstring targetPath = catDir + L"\\" + nameClean + L".smspreset";

            // If path changed (e.g. renamed or category changed), remove old file
            if (!card.filePath.empty() && _wcsicmp(card.filePath.c_str(), targetPath.c_str()) != 0)
            {
                try { if (fs::exists(card.filePath)) fs::remove(card.filePath); } catch (...) {}
            }

            SaveStreamPresetCardToFile(card, targetPath);
            card.filePath = targetPath;
            card.relativePath = catClean + L"\\" + nameClean + L".smspreset";
        }

        return true;
    }

    bool LoadConsistMap(std::unordered_map<std::wstring, ConsistCacheEntry>& outMap)
    {
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);
        if (!g_db) return false;
        outMap.clear();

        const char* sql = "SELECT file_name, units_count, last_write_time, file_size, modified_str FROM Consists;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            ConsistCacheEntry e;
            const unsigned char* fn = sqlite3_column_text(stmt, 0);
            if (fn) e.fileName = Utf8ToWide((const char*)fn);
            e.unitsCount = sqlite3_column_int(stmt, 1);
            e.lastWriteTime = (uint64_t)sqlite3_column_int64(stmt, 2);
            e.fileSize = (uint64_t)sqlite3_column_int64(stmt, 3);
            const unsigned char* ms = sqlite3_column_text(stmt, 4);
            if (ms) e.modifiedStr = Utf8ToWide((const char*)ms);
            if (!e.fileName.empty())
            {
                std::wstring key = e.fileName;
                for (wchar_t& c : key) c = towlower(c);
                outMap[key] = std::move(e);
            }
        }
        sqlite3_finalize(stmt);
        return true;
    }

    void SaveConsistCache(const std::vector<ConsistCacheEntry>& entries)
    {
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);
        if (!g_db) return;

        sqlite3_exec(g_db, "BEGIN TRANSACTION;", nullptr, nullptr, nullptr);
        sqlite3_exec(g_db, "DELETE FROM Consists;", nullptr, nullptr, nullptr);

        const char* sql = "INSERT OR REPLACE INTO Consists (file_name, units_count, last_write_time, file_size, modified_str) VALUES (?, ?, ?, ?, ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, nullptr) == SQLITE_OK)
        {
            for (const auto& e : entries)
            {
                std::string fnUtf8 = WideToUtf8(e.fileName);
                std::string msUtf8 = WideToUtf8(e.modifiedStr);
                sqlite3_bind_text(stmt, 1, fnUtf8.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int(stmt, 2, e.unitsCount);
                sqlite3_bind_int64(stmt, 3, (sqlite3_int64)e.lastWriteTime);
                sqlite3_bind_int64(stmt, 4, (sqlite3_int64)e.fileSize);
                sqlite3_bind_text(stmt, 5, msUtf8.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_step(stmt);
                sqlite3_reset(stmt);
            }
            sqlite3_finalize(stmt);
        }
        sqlite3_exec(g_db, "COMMIT;", nullptr, nullptr, nullptr);
    }

    void UpsertConsistCache(const ConsistCacheEntry& entry)
    {
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);
        if (!g_db || entry.fileName.empty()) return;

        const char* sql = "INSERT OR REPLACE INTO Consists (file_name, units_count, last_write_time, file_size, modified_str) VALUES (?, ?, ?, ?, ?);";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, nullptr) == SQLITE_OK)
        {
            std::string fnUtf8 = WideToUtf8(entry.fileName);
            std::string msUtf8 = WideToUtf8(entry.modifiedStr);
            sqlite3_bind_text(stmt, 1, fnUtf8.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 2, entry.unitsCount);
            sqlite3_bind_int64(stmt, 3, (sqlite3_int64)entry.lastWriteTime);
            sqlite3_bind_int64(stmt, 4, (sqlite3_int64)entry.fileSize);
            sqlite3_bind_text(stmt, 5, msUtf8.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    void DeleteConsistCache(const std::wstring& fileName)
    {
        std::lock_guard<std::recursive_mutex> lock(g_dbMutex);
        if (!g_db || fileName.empty()) return;

        const char* sql = "DELETE FROM Consists WHERE file_name = ? COLLATE NOCASE;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, nullptr) == SQLITE_OK)
        {
            std::string fnUtf8 = WideToUtf8(fileName);
            sqlite3_bind_text(stmt, 1, fnUtf8.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }
}
