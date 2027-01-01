// What every download has in common. Only for files built WITH_CURL.
#pragma once
#include <curl/curl.h>
#include <string>
namespace net
{
inline void prepare(CURL* c, const std::string& url, curl_write_callback take, void* to, curl_xferinfo_callback watch, void* watcher = nullptr)
{
    curl_easy_reset(c); curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, take); curl_easy_setopt(c, CURLOPT_WRITEDATA, to); curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 200L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, watch); curl_easy_setopt(c, CURLOPT_XFERINFODATA, watcher);
#ifdef __SWITCH__
    curl_easy_setopt(c, CURLOPT_CAPATH, "romfs:/certs"); // the console's own list of who to trust can be years old
#endif
}
}
