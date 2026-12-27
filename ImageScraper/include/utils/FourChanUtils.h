#pragma once

#include "log/Logger.h"
#include "nlohmann/json.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace ImageScraper::FourChanUtils
{
    using Json = nlohmann::json;

    inline int GetPageCountForBoard( const std::string& boardId, const Json& response )
    {
        int pages = 0;

        if( !response.contains( "boards" ) )
        {
            return pages;
        }

        try
        {
            for( const auto& board : response[ "boards" ] )
            {
                if( !board.contains( "board" ) || board[ "board" ] != boardId )
                {
                    continue;
                }

                if( board.contains( "pages" ) )
                {
                    pages = board[ "pages" ];
                    break;
                }
            }
        }
        catch( const Json::exception& e )
        {
            LogError( "[%s] GetPageCountForBoard error parsing response, error: %s", __FUNCTION__, e.what( ) );
        }

        return pages;
    }

    // outHashes, when given, receives each file's MD5 keyed by file name.
    inline std::vector<std::string> GetFileNamesFromResponse( const Json& response, std::unordered_map<std::string, std::string>* outHashes = nullptr )
    {
        std::vector<std::string> filenames{ };

        if( !response.contains( "threads" ) )
        {
            return filenames;
        }

        try
        {
            for( const auto& thread : response[ "threads" ] )
            {
                if( !thread.contains( "posts" ) )
                {
                    continue;
                }

                for( const auto& post : thread[ "posts" ] )
                {
                    if( !post.contains( "tim" ) || !post.contains( "ext" ) )
                    {
                        continue;
                    }

                    const uint64_t time = post[ "tim" ].get<uint64_t>( );
                    const std::string ext = post[ "ext" ].get<std::string>( );

                    filenames.push_back( std::to_string( time ) + ext );
                    if( outHashes && post.contains( "md5" ) && post[ "md5" ].is_string( ) )
                    {
                        ( *outHashes )[ filenames.back( ) ] = post[ "md5" ].get<std::string>( );
                    }
                }
            }
        }
        catch( const Json::exception& e )
        {
            LogError( "[%s] GetFileNamesFromResponse error parsing response, error: %s", __FUNCTION__, e.what( ) );
        }

        return filenames;
    }
}
