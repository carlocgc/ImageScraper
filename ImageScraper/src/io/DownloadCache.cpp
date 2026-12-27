#include "io/DownloadCache.h"
#include "log/Logger.h"
#include "utils/FilesystemUtils.h"
#include "utils/StringUtils.h"

#include <algorithm>
#include <cctype>
#include <functional>

std::filesystem::path ImageScraper::DownloadCache::GetCacheFilePath( const std::filesystem::path& cacheDir, const std::filesystem::path& downloadDir )
{
    // A different hash after a compiler change only means that sizes are checked once more.
    const std::string folder = StringUtils::ToLower( FilesystemUtils::PathToUtf8Generic( downloadDir.lexically_normal( ) ) );
    return cacheDir / ( std::to_string( std::hash<std::string>{ }( folder ) ) + ".json" );
}

ImageScraper::DownloadCache::DownloadCache( const std::filesystem::path& cacheDir, const std::filesystem::path& downloadDir )
    : m_File{ FilesystemUtils::PathToUtf8( GetCacheFilePath( cacheDir, downloadDir ) ) }
{
    try
    {
        // Deserialise would create a missing file, which is left to Save.
        if( !std::filesystem::exists( FilesystemUtils::PathFromUtf8( m_File.GetFilePath( ) ) ) || !m_File.Deserialise( ) )
        {
            return;
        }

        for( const auto& [ fileName, value ] : m_File.GetJson( ).get_ref<const Json::object_t&>( ) )
        {
            Store( value.at( "hash" ).get<std::string>( ), value.at( "url" ).get<std::string>( ), fileName );
        }
    }
    catch( const std::exception& ex )
    {
        WarningLog( "[%s] Could not read download cache, falling back to file names: %s, error: %s", __FUNCTION__, m_File.GetFilePath( ).c_str( ), ex.what( ) );
        m_File = JsonFile{ m_File.GetFilePath( ) };
    }
}

std::string ImageScraper::DownloadCache::ResolveFileName( const std::string& hash, const std::string& url, const std::string& fileName ) const
{
    if( hash.empty( ) )
    {
        return fileName;
    }

    const auto known = m_NameByHash.find( hash );
    if( known != m_NameByHash.end( ) )
    {
        return known->second;
    }

    // New media at the same URL replaces the old file, so it keeps the name.
    const auto owner = m_EntryByLowerName.find( StringUtils::ToLower( fileName ) );
    if( owner == m_EntryByLowerName.end( ) || owner->second.m_Url == StringUtils::StripUrlQueryAndFragment( url ) )
    {
        return fileName;
    }

    // Base64 hashes can contain '/', and content IDs share a prefix, so use the last alphanumerics.
    std::string suffix = hash;
    suffix.erase( std::remove_if( suffix.begin( ), suffix.end( ), []( unsigned char c ) { return std::isalnum( c ) == 0; } ), suffix.end( ) );
    suffix = suffix.substr( suffix.size( ) > 8 ? suffix.size( ) - 8 : 0 );

    const std::size_t dotPos = fileName.find_last_of( '.' );
    const std::string ext = dotPos == std::string::npos ? std::string{ } : fileName.substr( dotPos );
    return fileName.substr( 0, dotPos ) + "_" + suffix + ext;
}

bool ImageScraper::DownloadCache::IsKnown( const std::string& hash, const std::string& url, const std::string& fileName ) const
{
    const auto entry = m_EntryByLowerName.find( StringUtils::ToLower( fileName ) );
    return entry != m_EntryByLowerName.end( )
        && ( entry->second.m_Url == StringUtils::StripUrlQueryAndFragment( url ) || ( !hash.empty( ) && entry->second.m_Hash == hash ) );
}

bool ImageScraper::DownloadCache::HasChanged( const std::string& hash, const std::string& url, const std::string& fileName ) const
{
    const auto entry = m_EntryByLowerName.find( StringUtils::ToLower( fileName ) );
    return entry != m_EntryByLowerName.end( )
        && entry->second.m_Url == StringUtils::StripUrlQueryAndFragment( url )
        && !hash.empty( ) && !entry->second.m_Hash.empty( ) && entry->second.m_Hash != hash;
}

void ImageScraper::DownloadCache::Record( const std::string& hash, const std::string& url, const std::string& fileName )
{
    if( IsKnown( hash, url, fileName ) && !HasChanged( hash, url, fileName ) )
    {
        return;
    }

    const std::string plainUrl = StringUtils::StripUrlQueryAndFragment( url );
    Store( hash, plainUrl, fileName );
    m_File.SetValue<Json>( fileName, { { "hash", hash }, { "url", plainUrl } } );
    m_Dirty = true;
}

void ImageScraper::DownloadCache::Save( )
{
    if( !m_Dirty )
    {
        return;
    }

    try
    {
        m_Dirty = !m_File.Serialise( );
    }
    catch( const std::exception& ex )
    {
        WarningLog( "[%s] Could not save download cache: %s, error: %s", __FUNCTION__, m_File.GetFilePath( ).c_str( ), ex.what( ) );
    }
}

void ImageScraper::DownloadCache::Store( const std::string& hash, const std::string& url, const std::string& fileName )
{
    Entry& entry = m_EntryByLowerName[ StringUtils::ToLower( fileName ) ];
    m_NameByHash.erase( entry.m_Hash ); // The media this file held before is gone.
    entry = { hash, url };

    if( !hash.empty( ) )
    {
        m_NameByHash[ hash ] = fileName;
    }
}
