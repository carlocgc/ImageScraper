#include "services/Service.h"
#include "utils/FilesystemUtils.h"
#include "requests/DownloadRequest.h"
#include "requests/VideoDownloadRequest.h"
#include "requests/DownloadRequestTypes.h"
#include "network/CurlHttpClient.h"
#include "network/IUrlResolver.h"
#include "network/RateLimitedHttpClient.h"
#include "network/RetryHttpClient.h"
#include "utils/DownloadUtils.h"
#include "log/Logger.h"

#include <chrono>
#include <thread>

namespace
{
    const char* ContentProviderName( ImageScraper::ContentProvider provider )
    {
        switch( provider )
        {
            case ImageScraper::ContentProvider::Reddit:    return "Reddit";
            case ImageScraper::ContentProvider::Tumblr:    return "Tumblr";
            case ImageScraper::ContentProvider::FourChan:  return "4chan";
            case ImageScraper::ContentProvider::Bluesky:   return "Bluesky";
            case ImageScraper::ContentProvider::Mastodon:  return "Mastodon";
            case ImageScraper::ContentProvider::Redgifs:   return "Redgifs";
            case ImageScraper::ContentProvider::Danbooru:  return "Danbooru";
            default:                                       return "Service";
        }
    }
}

ImageScraper::Service::Service( ContentProvider provider, std::shared_ptr<JsonFile> appConfig, std::shared_ptr<JsonFile> userConfig, const std::string& caBundle, const std::string& outputDir, std::shared_ptr<IServiceSink> sink, RateLimitTable rateLimits, std::shared_ptr<IUrlResolver> urlResolver )
    : m_ContentProvider{ provider }
    , m_AppConfig{ appConfig }
    , m_UserConfig{ userConfig }
    , m_CaBundle{ caBundle }
    , m_OutputDir{ outputDir }
    , m_Sink{ sink }
    , m_HttpClient{ }
    , m_UrlResolver{ std::move( urlResolver ) }
{
    auto retry = std::make_shared<RetryHttpClient>( std::make_shared<CurlHttpClient>( ) );

    auto cancelPredicate = [ this ]( ) -> bool
    {
        return m_Sink ? m_Sink->IsCancelled( ) : false;
    };

    m_HttpClient = std::make_shared<RateLimitedHttpClient>(
        std::move( retry ),
        std::move( rateLimits ),
        std::move( cancelPredicate ),
        m_Sink,
        ContentProviderName( provider ) );
}

ImageScraper::Service::Service( ContentProvider provider, std::shared_ptr<JsonFile> appConfig, std::shared_ptr<JsonFile> userConfig, const std::string& caBundle, const std::string& outputDir, std::shared_ptr<IServiceSink> sink, std::shared_ptr<IHttpClient> httpClient, std::shared_ptr<IUrlResolver> urlResolver )
    : m_ContentProvider{ provider }
    , m_AppConfig{ appConfig }
    , m_UserConfig{ userConfig }
    , m_CaBundle{ caBundle }
    , m_OutputDir{ outputDir }
    , m_Sink{ sink }
    , m_HttpClient{ std::move( httpClient ) }
    , m_UrlResolver{ std::move( urlResolver ) }
{
}

void ImageScraper::Service::SetDownloadRoot( const std::filesystem::path& downloadRoot )
{
    m_OutputDir = ImageScraper::FilesystemUtils::PathToUtf8Generic( downloadRoot );
}

std::optional<int> ImageScraper::Service::DownloadMedia( const std::vector<MediaDownload>& downloads, const std::filesystem::path& dir )
{
    const std::string providerName = GetProviderDisplayName( );

    InfoLog( "[%s] Started downloading %s content, urls: %i", __FUNCTION__, providerName.c_str( ), static_cast<int>( downloads.size( ) ) );

    int filesDownloaded = 0;
    int filesSkipped = 0;
    const int totalDownloads = static_cast<int>( downloads.size( ) );

    for( const MediaDownload& download : downloads )
    {
        if( IsCancelled( ) )
        {
            InfoLog( "[%s] User cancelled %s download operation!", __FUNCTION__, providerName.c_str( ) );
            return std::nullopt;
        }

        if( download.m_FileName.empty( ) )
        {
            LogError( "[%s] No file name for url, skipping: %s", __FUNCTION__, download.m_SourceUrl.c_str( ) );
            continue;
        }

        const std::filesystem::path filepath = dir / download.m_FileName;
        const std::string filepathStr = ImageScraper::FilesystemUtils::PathToUtf8Generic( filepath );

        if( !m_RedownloadExisting && DownloadHelpers::IsAlreadyDownloaded( filepath ) )
        {
            LogDebug( "[%s] Already downloaded, skipping: %s", __FUNCTION__, filepathStr.c_str( ) );
            ++filesSkipped;
            m_Sink->OnTotalDownloadProgress( filesDownloaded + filesSkipped, totalDownloads );
            continue;
        }

        std::this_thread::sleep_for( std::chrono::seconds{ 1 } );

        // Only a complete file gets the final name, or a crash mid-download would be skipped forever.
        // The extension stays last because FFmpeg picks the container from it.
        std::filesystem::path partialPath = filepath;
        partialPath.replace_extension( L".part" + filepath.extension( ).wstring( ) );

        DownloadOptions downloadOptions{ };
        downloadOptions.m_CaBundle = m_CaBundle;
        downloadOptions.m_Url = download.m_SourceUrl;
        downloadOptions.m_UserAgent = m_UserAgent;
        downloadOptions.m_OutputFilePath = partialPath;

        RequestResult result{ };
        if( download.m_Method == DownloadMethod::HlsVideo )
        {
            VideoDownloadRequest request{ m_Sink };
            result = request.Perform( downloadOptions );
        }
        else
        {
            DownloadRequest request{ m_Sink };
            result = request.Perform( downloadOptions );
        }

        if( !result.m_Success )
        {
            if( !IsCancelled( ) )
            {
                LogError( "[%s] Download failed, error: %s, url: %s", __FUNCTION__, result.m_Error.m_ErrorString.c_str( ), download.m_SourceUrl.c_str( ) );
            }
            continue;
        }

        std::error_code ec;
        std::filesystem::rename( partialPath, filepath, ec );
        if( ec )
        {
            LogError( "[%s] Could not save download: %s, error: %s", __FUNCTION__, filepathStr.c_str( ), ec.message( ).c_str( ) );
            std::filesystem::remove( partialPath, ec );
            continue;
        }

        m_Sink->OnFileDownloaded( filepathStr, download.m_SourceUrl );

        ++filesDownloaded;

        m_Sink->OnTotalDownloadProgress( filesDownloaded + filesSkipped, totalDownloads );

        SuccessLog( "[%s] (%i/%i) Download complete: %s", __FUNCTION__, filesDownloaded + filesSkipped, totalDownloads, filepathStr.c_str( ) );
    }

    InfoLog( "[%s] %s downloads finished, new: %i, already downloaded: %i", __FUNCTION__, providerName.c_str( ), filesDownloaded, filesSkipped );

    return filesDownloaded;
}

std::optional<int> ImageScraper::Service::DownloadMediaUrls( std::vector<std::string>& mediaUrls, const std::filesystem::path& dir )
{
    std::vector<MediaDownload> downloads{ };
    downloads.reserve( mediaUrls.size( ) );
    int resolvedUrls = 0;
    int skippedUrls = 0;

    for( std::string& url : mediaUrls )
    {
        if( m_UrlResolver && m_UrlResolver->CanHandle( url ) )
        {
            // Lookups are rate limited, so leave files we already have for DownloadMedia to skip.
            const std::string expectedFileName = m_UrlResolver->GetExpectedFileName( url );
            if( !m_RedownloadExisting && DownloadHelpers::IsAlreadyDownloaded( dir / expectedFileName ) )
            {
                downloads.push_back( { url, expectedFileName, DownloadMethod::DirectFile } );
                continue;
            }

            const std::optional<std::string> resolved = m_UrlResolver->Resolve( url );
            if( !resolved )
            {
                LogError( "[%s] URL resolution failed, skipping: %s", __FUNCTION__, url.c_str( ) );
                ++skippedUrls;
                continue;
            }

            ++resolvedUrls;
            url = *resolved;
        }

        const std::string newUrl = DownloadHelpers::RedirectToPreferredFileTypeUrl( url );
        if( !newUrl.empty( ) )
        {
            url = newUrl;
        }

        downloads.push_back( { url, DownloadHelpers::ExtractFileNameAndExtFromUrl( url ), DownloadMethod::DirectFile } );
    }

    InfoLog( "[%s] Prepared %i downloads from %i urls (%i resolved, %i skipped).", __FUNCTION__, static_cast<int>( downloads.size( ) ), static_cast<int>( mediaUrls.size( ) ), resolvedUrls, skippedUrls );

    return DownloadMedia( downloads, dir );
}
