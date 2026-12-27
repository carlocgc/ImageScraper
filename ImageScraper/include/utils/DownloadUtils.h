#pragma once

#include "log/Logger.h"
#include "requests/RequestTypes.h"
#include "utils/FilesystemUtils.h"
#include "utils/StringUtils.h"
#include "nlohmann/json.hpp"

#include <string>
#include <algorithm>
#include <filesystem>

namespace ImageScraper::DownloadHelpers
{
    using Json = nlohmann::json;

    static std::string UrlToSafeString( const std::string& url )
    {
        // Remove scheme and colon
        std::string safeString = url;
        safeString.erase( 0, safeString.find( "://" ) + 3 );

        // Replace forward slashes with hyphens
        std::replace( safeString.begin( ), safeString.end( ), '/', '-' );

        // Remove query parameters and fragments, npos is returned for no match result
        std::size_t query_pos = safeString.find( '?' );
        if( query_pos != std::string::npos )
        {
            safeString.erase( query_pos );
        }

        std::size_t fragment_pos = safeString.find( '#' );
        if( fragment_pos != std::string::npos )
        {
            safeString.erase( fragment_pos );
        }

        InfoLog( "[%s] Successfully parsed url to safe string: %s", __FUNCTION__, safeString.c_str() );
        return safeString;
    }

    static std::string ExtractFileNameAndExtFromUrl( const std::string& url )
    {
        const std::string path = StringUtils::StripUrlQueryAndFragment( url );

        const std::size_t slashPos = path.find_last_of( "/" );
        if( slashPos == std::string::npos )
        {
            LogDebug( "[%s] %s did not contain a file name and ext", __FUNCTION__, url.c_str() );
            return "";
        }

        const std::string filename = path.substr( slashPos + 1 );

        const std::size_t dotPos = filename.find_last_of( "." );
        if( dotPos == std::string::npos )
        {
            LogDebug( "[%s] %s did not contain a file name and ext", __FUNCTION__, url.c_str( ) );
            return "";
        }

        return filename;
    }

    static std::string ExtractExtFromFile( const std::string& file )
    {
        const std::size_t dotPos = file.find_last_of( "." );
        if( dotPos == std::string::npos )
        {
            LogDebug( "[%s] %s did not contain a file name and ext", __FUNCTION__, file .c_str( ) );
            return "";
        }

        const std::string ext = file.substr( dotPos + 1 );

        return ext;
    }

    static std::string RedirectToPreferredFileTypeUrl( const std::string& url )
    {
        const std::string ext = ExtractExtFromFile( url );

        // TODO Add a map of unwanted types and preferred types
        if( ext != "gifv" )
        {
            return "";
        }

        const std::size_t dotPos = url.find_last_of( "." );
        if( dotPos == std::string::npos )
        {
            LogDebug( "[%s] %s did not contain a file name and ext", __FUNCTION__, url.c_str( ) );
            return "";
        }

        // TODO add mapping for preferred file ext
        const std::string newUrl = url.substr( 0, dotPos + 1 ) + "mp4";
        return newUrl;
    }

    static bool CreateDir( const std::string& dir )
    {
        const std::filesystem::path dirPath = FilesystemUtils::PathFromUtf8( dir );
        if( !std::filesystem::exists( dirPath ) )
        {
            if( !std::filesystem::create_directories( dirPath ) )
            {
                LogError( "[%s] Failed to create download folder, invalid path: %s", __FUNCTION__, dir );
                return false;
            }
        }

        InfoLog( "[%s] Created download folder: %s", __FUNCTION__, dir.c_str() );
        return true;
    }

    // shortcut: matches on file name only, compare a provider hash or size if names stop being unique per media item.
    static bool IsAlreadyDownloaded( const std::filesystem::path& filePath )
    {
        std::error_code ec;
        return std::filesystem::is_regular_file( filePath, ec ) && std::filesystem::file_size( filePath, ec ) > 0 && !ec;
    }

    static std::filesystem::path GetProviderRoot( const std::string& filepath, const std::filesystem::path& downloadsRoot )
    {
        if( !downloadsRoot.empty( ) )
        {
            const std::filesystem::path filePath = FilesystemUtils::PathFromUtf8( filepath );
            const std::filesystem::path relativePath = filePath.lexically_relative( downloadsRoot );
            if( relativePath.empty( ) || relativePath == std::filesystem::path( "." ) )
            {
                return { };
            }

            auto relativeIt = relativePath.begin( );
            if( relativeIt == relativePath.end( ) || *relativeIt == std::filesystem::path( ".." ) )
            {
                return { };
            }

            return downloadsRoot / *relativeIt;
        }

        std::filesystem::path result;
        bool foundDownloads = false;
        for( const auto& part : FilesystemUtils::PathFromUtf8( filepath ) )
        {
            result /= part;
            if( foundDownloads )
            {
                return result;
            }

            if( part == "Downloads" )
            {
                foundDownloads = true;
            }
        }

        return { };
    }

    static std::filesystem::path GetProviderRoot( const std::string& filepath )
    {
        return GetProviderRoot( filepath, { } );
    }

    static std::string GetProviderName( const std::string& filepath )
    {
        return FilesystemUtils::PathToUtf8( GetProviderRoot( filepath ).filename( ) );
    }

    static std::string GetProviderName( const std::string& filepath, const std::filesystem::path& downloadsRoot )
    {
        return FilesystemUtils::PathToUtf8( GetProviderRoot( filepath, downloadsRoot ).filename( ) );
    }

    static std::string GetSubfolderLabel( const std::string& filepath, const std::filesystem::path& downloadsRoot )
    {
        const auto providerRoot = GetProviderRoot( filepath, downloadsRoot );
        if( providerRoot.empty( ) )
        {
            return { };
        }

        const auto fileDir = FilesystemUtils::PathFromUtf8( filepath ).parent_path( );
        std::error_code ec;
        const auto relativePath = std::filesystem::relative( fileDir, providerRoot, ec );
        if( ec || relativePath.empty( ) || relativePath == std::filesystem::path( "." ) )
        {
            return { };
        }

        const std::string subfolderName = FilesystemUtils::PathToUtf8Generic( relativePath );
        const std::string providerName = FilesystemUtils::PathToUtf8( providerRoot.filename( ) );

        if( providerName == "4chan" )
        {
            return "/" + subfolderName + "/";
        }

        if( providerName == "Reddit" )
        {
            auto relativeIt = relativePath.begin( );
            if( relativeIt == relativePath.end( ) )
            {
                return { };
            }

            const std::string firstPart = FilesystemUtils::PathToUtf8( *relativeIt );
            if( firstPart == "Subreddit" )
            {
                ++relativeIt;
                if( relativeIt != relativePath.end( ) )
                {
                    return "r/" + FilesystemUtils::PathToUtf8( *relativeIt );
                }
            }

            if( firstPart == "User" )
            {
                ++relativeIt;
                if( relativeIt != relativePath.end( ) )
                {
                    return "u/" + FilesystemUtils::PathToUtf8( *relativeIt );
                }
            }

            return "r/" + subfolderName;
        }

        if( providerName == "Tumblr" )
        {
            return "@" + subfolderName;
        }

        if( providerName == "Bluesky" )
        {
            return "@" + subfolderName;
        }

        if( providerName == "Mastodon" )
        {
            return "@" + subfolderName;
        }

        return subfolderName;
    }

    static std::string GetSubfolderLabel( const std::string& filepath )
    {
        return GetSubfolderLabel( filepath, { } );
    }

    static std::string CreateQueryParamString( const std::vector<QueryParam>& params )
    {
        std::string paramString{ };

        if( !params.empty( ) )
        {
            paramString += '?';
        }

        int paramCount = 0;

        for( const auto& param : params )
        {
            if( paramCount++ > 0 )
            {
                paramString += '&';
            }

            paramString += param.m_Key;
            paramString += '=';
            paramString += param.m_Value;
        }

        return paramString;
    }

    namespace Detail
    {
        // Parses result.m_Response as JSON and forwards the payload to visit().
        // Returns visit(payload) on success, or true + InternalServerError on parse failure.
        template<typename Visitor>
        static bool ParseAndInspect( RequestResult& result, Visitor&& visit )
        {
            try
            {
                const Json payload = Json::parse( result.m_Response );
                return std::forward<Visitor>( visit )( payload );
            }
            catch( const Json::exception& ex )
            {
                result.m_Error.m_ErrorCode = ResponseErrorCode::InternalServerError;
                result.m_Error.m_ErrorString = ex.what( );
                return true;
            }
        }
    }

    // Checks for the standard { "error": <int>, "message": <string> } pattern
    // used by Reddit, Tumblr, and 4chan. Exposed so future providers with the
    // same format can reuse it directly.
    static bool IsStandardResponseError( RequestResult& result )
    {
        return Detail::ParseAndInspect( result, [ &result ]( const Json& payload ) -> bool
        {
            if( payload.contains( "error" ) )
            {
                const int errorCode = payload[ "error" ];
                result.m_Error.m_ErrorCode = ResponseErrorCodefromInt( errorCode );
                return true;
            }

            if( payload.contains( "message" ) )
            {
                result.m_Error.m_ErrorString = payload[ "message" ];
            }

            return false;
        } );
    }

    static bool IsMastodonResponseError( RequestResult& result )
    {
        return Detail::ParseAndInspect( result, [ &result ]( const Json& payload ) -> bool
        {
            if( payload.contains( "error" ) )
            {
                if( payload[ "error" ].is_string( ) )
                {
                    result.m_Error.m_ErrorCode = ResponseErrorCode::BadRequest;
                    result.m_Error.m_ErrorString = payload[ "error" ].get<std::string>( );
                }
                else if( payload[ "error" ].is_number_integer( ) )
                {
                    const int errorCode = payload[ "error" ];
                    result.m_Error.m_ErrorCode = ResponseErrorCodefromInt( errorCode );
                    result.m_Error.m_ErrorString = ResponseErrorCodeToString( result.m_Error.m_ErrorCode );
                }
                else
                {
                    result.m_Error.m_ErrorCode = ResponseErrorCode::BadRequest;
                    result.m_Error.m_ErrorString = "Mastodon API error";
                }

                return true;
            }

            return false;
        } );
    }
}
