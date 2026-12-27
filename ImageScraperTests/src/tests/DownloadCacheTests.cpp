#include "CppUnitTest.h"
#include "io/DownloadCache.h"

#include <filesystem>
#include <fstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace ImageScraperTests
{
    using namespace ImageScraper;

    TEST_CLASS( DownloadCacheTests )
    {
        const std::filesystem::path m_Dir = std::filesystem::temp_directory_path( ) / "DownloadCacheTest";
        const std::filesystem::path m_DownloadDir = L"C:\\Downloads\\Reddit\\pics";
        const std::filesystem::path m_CacheFile = DownloadCache::GetCacheFilePath( m_Dir, m_DownloadDir );

    public:
        TEST_METHOD_INITIALIZE( CreateFolder )
        {
            std::filesystem::remove_all( m_Dir );
            std::filesystem::create_directories( m_Dir );
        }

        TEST_METHOD_CLEANUP( RemoveFolder )
        {
            std::filesystem::remove_all( m_Dir );
        }

        TEST_METHOD( ResolveFileName_Finds_Same_Hash_Under_Another_Name_After_Reload )
        {
            DownloadCache first{ m_Dir, m_DownloadDir };
            first.Record( "hash-a", "https://a.com/one.jpg", "one.jpg" );
            first.Save( );

            const DownloadCache second{ m_Dir, m_DownloadDir };
            Assert::IsTrue( second.ResolveFileName( "hash-a", "https://b.com/two.jpg", "two.jpg" ) == "one.jpg" );
            Assert::IsTrue( second.ResolveFileName( "hash-b", "https://b.com/two.jpg", "two.jpg" ) == "two.jpg" );
        }

        TEST_METHOD( ResolveFileName_Renames_Different_Media_With_The_Same_Name )
        {
            DownloadCache cache{ m_Dir, m_DownloadDir };
            cache.Record( "hash-a", "https://a.com/image.jpg", "image.jpg" );

            // '/' and '=' are valid in the MD5s 4chan sends but not wanted in a file name.
            Assert::IsTrue( cache.ResolveFileName( "abc/12345+678==", "https://b.com/image.jpg", "IMAGE.jpg" ) == "IMAGE_12345678.jpg" );
        }

        TEST_METHOD( ResolveFileName_Keeps_The_Name_For_The_Same_Url_Or_A_Missing_Hash )
        {
            DownloadCache cache{ m_Dir, m_DownloadDir };
            cache.Record( "hash-a", "https://a.com/image.jpg?s=1", "image.jpg" );

            Assert::IsTrue( cache.ResolveFileName( "hash-new", "https://a.com/image.jpg?s=2", "image.jpg" ) == "image.jpg" );
            Assert::IsTrue( cache.ResolveFileName( "", "https://b.com/image.jpg", "image.jpg" ) == "image.jpg" );
        }

        TEST_METHOD( IsKnown_Matches_Name_With_Url_Or_Hash_After_Reload )
        {
            DownloadCache first{ m_Dir, m_DownloadDir };
            first.Record( "hash-a", "https://a.com/a.jpg", "a.jpg" );
            first.Record( "", "https://a.com/b.jpg?s=1", "b.jpg" );
            first.Save( );

            const DownloadCache second{ m_Dir, m_DownloadDir };
            Assert::IsTrue( second.IsKnown( "hash-a", "https://other.com/a.jpg", "a.jpg" ) );
            Assert::IsTrue( second.IsKnown( "", "https://a.com/b.jpg?s=2", "b.jpg" ) );
            Assert::IsFalse( second.IsKnown( "", "https://other.com/b.jpg", "b.jpg" ) );
            Assert::IsFalse( second.IsKnown( "", "https://a.com/c.jpg", "c.jpg" ) );
        }

        TEST_METHOD( HasChanged_Is_True_Until_The_New_Hash_For_A_Url_Is_Recorded )
        {
            DownloadCache cache{ m_Dir, m_DownloadDir };
            cache.Record( "hash-old", "https://a.com/a.jpg", "a.jpg" );
            Assert::IsFalse( cache.HasChanged( "hash-old", "https://a.com/a.jpg", "a.jpg" ) );
            Assert::IsFalse( cache.HasChanged( "", "https://a.com/a.jpg", "a.jpg" ) );
            Assert::IsTrue( cache.HasChanged( "hash-new", "https://a.com/a.jpg", "a.jpg" ) );

            cache.Record( "hash-new", "https://a.com/a.jpg", "a.jpg" );
            Assert::IsFalse( cache.HasChanged( "hash-new", "https://a.com/a.jpg", "a.jpg" ) );
            // The replaced media is no longer on disk, so a repost of it is a new file.
            Assert::IsTrue( cache.ResolveFileName( "hash-old", "https://b.com/b.jpg", "b.jpg" ) == "b.jpg" );
        }

        TEST_METHOD( Each_Download_Folder_Has_Its_Own_Records )
        {
            DownloadCache pics{ m_Dir, m_DownloadDir };
            pics.Record( "hash-a", "https://a.com/a.jpg", "a.jpg" );
            pics.Save( );

            const DownloadCache samePath{ m_Dir, L"c:/downloads/Reddit/other/../pics" };
            const DownloadCache otherPath{ m_Dir, L"C:\\Downloads\\Reddit\\other" };
            Assert::IsTrue( samePath.IsKnown( "hash-a", "https://a.com/a.jpg", "a.jpg" ) );
            Assert::IsFalse( otherPath.IsKnown( "hash-a", "https://a.com/a.jpg", "a.jpg" ) );
        }

        TEST_METHOD( Save_Writes_No_File_When_Nothing_Was_Recorded )
        {
            DownloadCache cache{ m_Dir, m_DownloadDir };
            cache.Save( );

            Assert::IsFalse( std::filesystem::exists( m_CacheFile ) );
        }

        TEST_METHOD( Constructor_Recovers_From_An_Unreadable_Cache_File )
        {
            for( const char* content : { "{ not json", "[ ]", R"({ "a.jpg": 1 })" } )
            {
                std::ofstream{ m_CacheFile, std::ios::trunc } << content;

                DownloadCache cache{ m_Dir, m_DownloadDir };
                Assert::IsTrue( cache.ResolveFileName( "hash-a", "https://a.com/a.jpg", "a.jpg" ) == "a.jpg" );
                cache.Record( "hash-a", "https://a.com/a.jpg", "a.jpg" );
                cache.Save( );

                const DownloadCache reloaded{ m_Dir, m_DownloadDir };
                Assert::IsTrue( reloaded.ResolveFileName( "hash-a", "https://b.com/b.jpg", "b.jpg" ) == "a.jpg" );
            }
        }
    };
}
