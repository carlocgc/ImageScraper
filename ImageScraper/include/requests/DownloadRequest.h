#pragma once
#include "requests/DownloadRequestTypes.h"
#include "requests/RequestTypes.h"
#include "services/IServiceSink.h"

#include <cstdint>
#include <fstream>
#include <optional>

namespace ImageScraper
{
    class DownloadRequest
    {
    public:
        DownloadRequest( std::shared_ptr<IServiceSink> sink );
        RequestResult Perform( const DownloadOptions& options );

        // Size the server reports for the media, without downloading it. Empty if
        // the request fails, no size is given, or the URL is a page and not a file.
        static std::optional<uintmax_t> GetRemoteFileSize( const DownloadOptions& options );
        size_t WriteCallback( char* contents, size_t size, size_t nmemb );
        int ProgressCallback( double dltotal, double dlnow, double ultotal, double ulnow );

    private:
        bool IsFloatZero( float value, float epsilon = 1e-6 );
        void CleanupPartialOutputFile( );

        std::ofstream m_OutputFile{ };
        std::filesystem::path m_OutputFilePath{ };
        RequestResult m_Result{ };
        std::shared_ptr<IServiceSink> m_Sink{ nullptr };
    };
}
