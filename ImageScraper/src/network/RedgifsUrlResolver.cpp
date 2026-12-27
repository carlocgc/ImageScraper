#include "network/RedgifsUrlResolver.h"

#include "log/Logger.h"
#include "requests/RequestTypes.h"
#include "requests/redgifs/GetGifRequest.h"
#include "utils/RedgifsUtils.h"

ImageScraper::RedgifsUrlResolver::RedgifsUrlResolver( std::shared_ptr<IHttpClient> client,
                                                      std::string caBundle,
                                                      std::string userAgent )
    : m_HttpClient{ std::move( client ) }
    , m_CaBundle{ std::move( caBundle ) }
    , m_UserAgent{ std::move( userAgent ) }
    , m_TokenCache{ m_HttpClient, m_CaBundle, m_UserAgent }
{
}

bool ImageScraper::RedgifsUrlResolver::CanHandle( const std::string& url ) const
{
    return RedgifsUtils::IsRedgifsUrl( url );
}

std::string ImageScraper::RedgifsUrlResolver::GetExpectedFileName( const std::string& url ) const
{
    // The CDN name is the slug in mixed case, which Windows paths match case-insensitively.
    const std::string slug = RedgifsUtils::ExtractSlug( url );
    return slug.empty( ) ? std::string{ } : slug + ".mp4";
}

std::optional<std::string> ImageScraper::RedgifsUrlResolver::Resolve( const std::string& url )
{
    std::lock_guard<std::mutex> lock{ m_Mutex };

    const std::string slug = RedgifsUtils::ExtractSlug( url );
    if( slug.empty( ) )
    {
        LogError( "[%s] Could not parse slug from redgifs URL: %s", __FUNCTION__, url.c_str( ) );
        return std::nullopt;
    }

    const auto cached = m_ResolvedUrlCache.find( slug );
    if( cached != m_ResolvedUrlCache.end( ) )
    {
        LogDebug( "[%s] Redgifs cache hit for slug '%s'.", __FUNCTION__, slug.c_str( ) );
        return cached->second;
    }

    Redgifs::GetGifRequest request{ m_HttpClient };

    auto performLookup = [ & ]( ) -> std::optional<std::string>
    {
        if( !m_TokenCache.EnsureToken( ) )
        {
            LogError( "[%s] Could not acquire redgifs token for: %s", __FUNCTION__, url.c_str( ) );
            return std::nullopt;
        }

        RequestOptions options{ };
        options.m_CaBundle = m_CaBundle;
        options.m_UserAgent = m_UserAgent;
        options.m_AccessToken = m_TokenCache.Token( );
        options.m_UrlExt = slug;

        const RequestResult result = request.Perform( options );
        if( result.m_Success )
        {
            return result.m_Response;
        }

        if( result.m_Error.m_ErrorCode == ResponseErrorCode::Unauthorized )
        {
            WarningLog( "[%s] Redgifs returned 401 for slug '%s'. Refreshing token and retrying once.", __FUNCTION__, slug.c_str( ) );
            m_TokenCache.Invalidate( );
            if( !m_TokenCache.EnsureToken( ) )
            {
                LogError( "[%s] Could not reacquire redgifs token for slug '%s'", __FUNCTION__, slug.c_str( ) );
                return std::nullopt;
            }

            options.m_AccessToken = m_TokenCache.Token( );
            const RequestResult retry = request.Perform( options );
            if( retry.m_Success )
            {
                InfoLog( "[%s] Redgifs lookup succeeded for slug '%s' after token refresh.", __FUNCTION__, slug.c_str( ) );
                return retry.m_Response;
            }

            LogError( "[%s] redgifs lookup failed for slug '%s' after reauth: %s", __FUNCTION__, slug.c_str( ), retry.m_Error.m_ErrorString.c_str( ) );
            return std::nullopt;
        }

        LogError( "[%s] redgifs lookup failed for slug '%s': %s", __FUNCTION__, slug.c_str( ), result.m_Error.m_ErrorString.c_str( ) );
        return std::nullopt;
    };

    const std::optional<std::string> response = performLookup( );
    if( !response.has_value( ) )
    {
        return std::nullopt;
    }

    const std::string resolved = RedgifsUtils::ExtractMediaUrlFromGifResponse( *response );
    if( resolved.empty( ) )
    {
        LogError( "[%s] redgifs response had no usable URL for slug '%s'", __FUNCTION__, slug.c_str( ) );
        return std::nullopt;
    }

    m_ResolvedUrlCache[ slug ] = resolved;
    LogDebug( "[%s] Cached resolved Redgifs media URL for slug '%s'.", __FUNCTION__, slug.c_str( ) );
    return resolved;
}
