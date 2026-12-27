#pragma once

#include "log/Logger.h"
#include "services/ServiceOptionTypes.h"
#include "nlohmann/json.hpp"
#include "utils/StringUtils.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>
#include <optional>
#include <unordered_map>

namespace ImageScraper::RedditUtils
{
    using Json = nlohmann::json;

    namespace Detail
    {
        inline void StripLeadingSlashes( std::string& text )
        {
            while( !text.empty( ) && text.front( ) == '/' )
            {
                text.erase( text.begin( ) );
            }
        }
    }

    struct AccessTokenData
    {
        std::string m_Token{ };
        int m_ExpireSeconds{ 0 };
    };

    struct MediaUrlsData
    {
        std::vector<std::string> m_Urls{ };
        std::unordered_map<std::string, std::string> m_ContentHashes{ }; // keyed by URL
        std::string m_AfterParam{ };
    };

    inline bool ShouldIncludePostForNsfwFilter( const Json& postData, RedditNsfwFilter filter )
    {
        if( filter == RedditNsfwFilter::AllPosts )
        {
            return true;
        }

        const bool hasNsfwFlag = postData.contains( "over_18" ) && postData[ "over_18" ].is_boolean( );
        const bool isNsfw = hasNsfwFlag && postData[ "over_18" ].get<bool>( );

        if( filter == RedditNsfwFilter::SfwOnly )
        {
            return !isNsfw;
        }

        return hasNsfwFlag && isNsfw;
    }

    inline std::string NormalizeUserName( std::string value )
    {
        value = StringUtils::Trim( value );
        if( value.empty( ) )
        {
            return { };
        }

        const std::string lowered = StringUtils::ToLower( value );
        const std::size_t redditPos = lowered.find( "reddit.com/" );
        if( redditPos != std::string::npos )
        {
            value = value.substr( redditPos + std::string{ "reddit.com/" }.size( ) );
        }

        Detail::StripLeadingSlashes( value );

        const std::string prefixLowered = StringUtils::ToLower( value );
        if( prefixLowered.rfind( "u/", 0 ) == 0 )
        {
            value.erase( 0, 2 );
        }
        else if( prefixLowered.rfind( "user/", 0 ) == 0 )
        {
            value.erase( 0, 5 );
        }

        Detail::StripLeadingSlashes( value );

        const std::size_t endPos = value.find_first_of( "/?#" );
        if( endPos != std::string::npos )
        {
            value = value.substr( 0, endPos );
        }

        const std::string finalLowered = StringUtils::ToLower( value );
        if( finalLowered == "u" || finalLowered == "user" )
        {
            return { };
        }

        return value;
    }

    inline std::string NormalizeSubredditName( std::string value )
    {
        value = StringUtils::Trim( value );
        if( value.empty( ) )
        {
            return { };
        }

        const std::string lowered = StringUtils::ToLower( value );
        const std::size_t redditPos = lowered.find( "reddit.com/" );
        if( redditPos != std::string::npos )
        {
            value = value.substr( redditPos + std::string{ "reddit.com/" }.size( ) );
        }

        Detail::StripLeadingSlashes( value );

        const std::string prefixLowered = StringUtils::ToLower( value );
        if( prefixLowered.rfind( "r/", 0 ) == 0 )
        {
            value.erase( 0, 2 );
        }

        Detail::StripLeadingSlashes( value );

        const std::size_t endPos = value.find_first_of( "/?#" );
        if( endPos != std::string::npos )
        {
            value = value.substr( 0, endPos );
        }

        if( StringUtils::ToLower( value ) == "r" )
        {
            return { };
        }

        return value;
    }

    inline std::optional<AccessTokenData> ParseAccessToken( const Json& response )
    {
        if( !response.contains( "access_token" ) )
        {
            LogError( "[%s] Response did not contain access token!", __FUNCTION__ );
            return std::nullopt;
        }

        if( !response.contains( "expires_in" ) )
        {
            LogError( "[%s] Response did not contain token expire seconds!", __FUNCTION__ );
            return std::nullopt;
        }

        try
        {
            AccessTokenData data;
            data.m_Token = response[ "access_token" ];
            data.m_ExpireSeconds = response[ "expires_in" ];
            return data;
        }
        catch( const Json::exception& ex )
        {
            LogError( "[%s] Could not parse access token response, error: %s", __FUNCTION__, ex.what( ) );
            return std::nullopt;
        }
    }

    inline std::optional<std::string> ParseRefreshToken( const Json& response )
    {
        if( !response.contains( "refresh_token" ) )
        {
            LogError( "[%s] Response did not contain refresh token!", __FUNCTION__ );
            return std::nullopt;
        }

        try
        {
            std::string token = response[ "refresh_token" ];
            return token;
        }
        catch( const Json::exception& ex )
        {
            LogError( "[%s] Could not parse refresh token response, error: %s", __FUNCTION__, ex.what( ) );
            return std::nullopt;
        }
    }

    // Reddit's preview ID is a hash of the image the preview was made from. For
    // still images that is the media itself. For anything else it may only be a
    // thumbnail, which different videos can share, so the file name is added.
    inline std::string GetContentHash( const Json& postData, const std::string& url )
    {
        if( !postData.contains( "preview" ) || !postData[ "preview" ].contains( "images" ) )
        {
            return { };
        }

        const Json& images = postData[ "preview" ][ "images" ];
        if( !images.is_array( ) || images.empty( ) || !images[ 0 ].contains( "id" ) || !images[ 0 ][ "id" ].is_string( ) )
        {
            return { };
        }

        const std::string id = images[ 0 ][ "id" ].get<std::string>( );
        const std::string path = StringUtils::ToLower( StringUtils::StripUrlQueryAndFragment( url ) );
        const std::string ext = path.substr( ( std::min )( path.find_last_of( '.' ), path.size( ) ) );
        if( id.empty( ) || ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".webp" )
        {
            return id;
        }

        return path.substr( path.find_last_of( '/' ) + 1 ) + "|" + id;
    }

    inline MediaUrlsData GetMediaUrls( const Json& response, RedditNsfwFilter filter = RedditNsfwFilter::AllPosts )
    {
        MediaUrlsData result;

        if( !response.contains( "data" ) )
        {
            return result;
        }

        try
        {
            const Json& data = response[ "data" ];

            if( !data.contains( "children" ) )
            {
                return result;
            }

            const std::vector<Json>& children = data[ "children" ];

            const std::vector<std::string> targetExts{ ".jpg", ".jpeg", ".png", ".webm", ".webp", ".gif", ".gifv", ".mp4" };

            // Hosts whose URLs do not carry a media extension but can still be
            // resolved to a direct media URL by a downstream resolver
            // (e.g. RedgifsResolver). Matched as a substring against the URL.
            const std::vector<std::string> resolvableHosts{ "redgifs.com" };

            for( const auto& post : children )
            {
                const Json& postData = post[ "data" ];

                if( !ShouldIncludePostForNsfwFilter( postData, filter ) )
                {
                    continue;
                }

                std::string contentKey{ };

                if( postData.contains( "url" ) )
                {
                    contentKey = "url";
                }
                else if( postData.contains( "url_overridden_by_dest" ) )
                {
                    contentKey = "url_overridden_by_dest";
                }
                else
                {
                    // Preserve original behaviour: bail on first post with no URL key
                    return result;
                }

                const std::string& url = postData[ contentKey ];

                bool added = false;
                for( const auto& ext : targetExts )
                {
                    if( url.find( ext ) != std::string::npos )
                    {
                        result.m_Urls.push_back( url );
                        const std::string contentHash = GetContentHash( postData, url );
                        if( !contentHash.empty( ) )
                        {
                            result.m_ContentHashes.emplace( url, contentHash );
                        }
                        added = true;
                        break;
                    }
                }

                if( !added )
                {
                    for( const auto& host : resolvableHosts )
                    {
                        if( url.find( host ) != std::string::npos )
                        {
                            result.m_Urls.push_back( url );
                            break;
                        }
                    }
                }
            }

            if( data.contains( "after" ) && !data[ "after" ].is_null( ) )
            {
                result.m_AfterParam = data[ "after" ];
            }
        }
        catch( const Json::exception& e )
        {
            LogError( "[%s] GetMediaUrls error parsing data, error: %s", __FUNCTION__, e.what( ) );
        }

        return result;
    }
}
