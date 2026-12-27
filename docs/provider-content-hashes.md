# Provider Content Hashes

Which provider APIs identify media by content, and how `DownloadCache` uses it to avoid downloading the same file twice. Checked against live APIs in December 2026, except Reddit (see below).

| Provider | API field | Checked against real files |
| -------- | --------- | -------------------------- |
| 4chan | `md5` (base64), also `fsize` | Matched 8 of 9. Cloudflare had re-compressed the other one (`cf-polished` header). |
| Danbooru | `md5` (hex), also `file_size` | Matched 4 of 4. |
| Bluesky | Blob CID (SHA-256) for images and videos | Matches the original upload, never the CDN copy we download, which is re-encoded. |
| Reddit | `preview.images[0].id` (base64url SHA-256) | Matched 34 of 34 image links on other sites, using saved posts from 2020 to 2023. Not checked for `i.redd.it` uploads. For videos it is the thumbnail's hash. |
| Mastodon | None. `blurhash` is only a blurred placeholder. | The `ETag` header was the MD5, but it needs a request per file. |
| Tumblr | None. The media URL path and `ETag` are IDs, not file hashes. | No match. |
| Redgifs | None. The slug is already a unique ID. | Not applicable. |

## How the cache works

- Each download folder has a file in `%LOCALAPPDATA%\ImageScraper\download-cache\`, mapping file name to provider hash and source URL. It is named after a hash of the folder's path, and nothing is written to the download folder.
- Moving a download folder, or opening it from another PC, starts a new cache. Its files are then matched by name and size once, as below.
- Hashes are only compared with hashes stored from an earlier run, never with file contents. A CDN re-encoding a file would otherwise cause a download on every run.
- Same hash as a stored file that still exists: skipped, even under another name or URL. If the file was deleted, it is downloaded again.
- Same URL but a different hash: the remote file changed, so it is downloaded again and replaces the local one.
- Same name but a different hash and URL: two different remote files, so the second is saved as `name_<hash suffix>.ext`.
- No hash: matched by file name and source URL. A change at the same URL is not noticed, because that would need a request per file.
- A file with a matching name but no record, such as one saved by an older version, has its size compared with the server's using one HEAD request. If it matches, it is recorded and not checked again. If it differs, it is downloaded again and replaced. If the server gives no size, the name decides.
- HLS videos have no single file size, and Redgifs links on Reddit are skipped before the media URL is known, so both rely on the name when there is no record.
- Reddit videos and GIFs combine the hash with the file name, because different videos can share a thumbnail.
- Records are never removed, but there is only one per file name, about 160 bytes each. A folder with 100,000 records is 16 MB and takes about 0.3 s to load and 0.1 s to save (Release build).
- Deleting the `download-cache` folder is safe. Files are matched by name and size again on the next run.

## Bundled curlpp getters

`curlpp::infos::ContentLengthDownload` returns a garbage number with the bundled build, and `curlpp::infos::ContentType` crashes when the header is missing. Use `curl_easy_getinfo` with `CURLINFO_CONTENT_LENGTH_DOWNLOAD_T` or `CURLINFO_CONTENT_TYPE` on `request.getHandle( )` instead.
