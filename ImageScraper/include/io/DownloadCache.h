#pragma once

#include "io/JsonFile.h"

#include <filesystem>
#include <string>
#include <unordered_map>

namespace ImageScraper
{
    // Remembers which provider hash and URL each file in one download folder came
    // from, so the same media is recognised under another name or URL. Hashes are
    // compared with each other, never with file contents, because CDNs can
    // re-encode a file without its API hash changing.
    class DownloadCache
    {
    public:
        DownloadCache( const std::filesystem::path& cacheDir, const std::filesystem::path& downloadDir );

        // Each download folder has its own file in cacheDir, named after a hash of the folder's path.
        static std::filesystem::path GetCacheFilePath( const std::filesystem::path& cacheDir, const std::filesystem::path& downloadDir );

        // Name the media has, or should get, in this folder. Differs from fileName
        // when the hash is already stored, or when other media owns that name.
        std::string ResolveFileName( const std::string& hash, const std::string& url, const std::string& fileName ) const;
        // True if this file is recorded as this media, so it needs no further check.
        bool IsKnown( const std::string& hash, const std::string& url, const std::string& fileName ) const;
        // True if the provider now reports a different hash for the URL this file came from.
        bool HasChanged( const std::string& hash, const std::string& url, const std::string& fileName ) const;
        void Record( const std::string& hash, const std::string& url, const std::string& fileName );
        void Save( );

    private:
        struct Entry
        {
            std::string m_Hash{ };
            std::string m_Url{ };
        };

        void Store( const std::string& hash, const std::string& url, const std::string& fileName );

        JsonFile m_File;
        bool m_Dirty{ false };
        std::unordered_map<std::string, std::string> m_NameByHash{ };
        std::unordered_map<std::string, Entry> m_EntryByLowerName{ };
    };
}
