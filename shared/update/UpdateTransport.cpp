#include "UpdateChecker.h"

#include <curl/curl.h>

#include <memory>

namespace gett1::updates
{
namespace
{
struct CurlRuntime
{
    const CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
    ~CurlRuntime() { if (result == CURLE_OK) curl_global_cleanup(); }
};

struct Body
{
    std::string bytes;
    bool tooLarge = false;
};

size_t receive(char* data, size_t size, size_t count, void* context) noexcept
{
    auto& body = *static_cast<Body*>(context);
    if (size != 0 && count > (manifestLimit - body.bytes.size()) / size)
    {
        body.tooLarge = true;
        return 0;
    }

    try
    {
        body.bytes.append(data, size * count);
        return size * count;
    }
    catch (...)
    {
        return 0;
    }
}
}

Response fetchHttps(const std::atomic_bool& stop, std::string_view endpoint)
{
    if (!endpoint.starts_with("https://raw.githubusercontent.com/") || stop.load(std::memory_order_relaxed))
        return {};

    const CurlRuntime runtime;
    if (runtime.result != CURLE_OK || !(curl_version_info(CURLVERSION_NOW)->features & CURL_VERSION_ASYNCHDNS))
        return {};

    Body body;
    const std::string url(endpoint);
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> easy(curl_easy_init(), curl_easy_cleanup);
    const std::unique_ptr<CURLM, decltype(&curl_multi_cleanup)> multi(curl_multi_init(), curl_multi_cleanup);
    if (!easy || !multi)
        return {};

    const auto set = [&](CURLoption option, auto value) {
        return curl_easy_setopt(easy.get(), option, value) == CURLE_OK;
    };
    // Older versions of the system libcurl on macOS use the protocol bitmask.
    constexpr auto legacyProtocols = static_cast<CURLoption>(CURLOPTTYPE_LONG + 181);
   #if LIBCURL_VERSION_NUM >= 0x075500
    const auto httpsOnly = curl_version_info(CURLVERSION_NOW)->version_num >= 0x075500
        ? set(CURLOPT_PROTOCOLS_STR, "https")
        : set(legacyProtocols, static_cast<long>(CURLPROTO_HTTPS));
   #else
    const auto httpsOnly = set(legacyProtocols, static_cast<long>(CURLPROTO_HTTPS));
   #endif
    if (!httpsOnly || !set(CURLOPT_URL, url.c_str())
        || !set(CURLOPT_FOLLOWLOCATION, 0L)
        || !set(CURLOPT_SSL_VERIFYPEER, 1L) || !set(CURLOPT_SSL_VERIFYHOST, 2L)
        || !set(CURLOPT_NETRC, static_cast<long>(CURL_NETRC_IGNORED))
        || !set(CURLOPT_NOSIGNAL, 1L) || !set(CURLOPT_CONNECTTIMEOUT_MS, 2500L)
        || !set(CURLOPT_TIMEOUT_MS, 4500L)
        || !set(CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(manifestLimit))
        || !set(CURLOPT_WRITEFUNCTION, &receive) || !set(CURLOPT_WRITEDATA, &body)
        || curl_multi_add_handle(multi.get(), easy.get()) != CURLM_OK)
        return {};

    auto result = CURLE_ABORTED_BY_CALLBACK;
    int running = 1;
    while (running && !stop.load(std::memory_order_relaxed))
    {
        if (curl_multi_perform(multi.get(), &running) != CURLM_OK)
            break;
        if (running && curl_multi_poll(multi.get(), nullptr, 0, 50, nullptr) != CURLM_OK)
            break;
    }
    int messages = 0;
    if (const auto* message = curl_multi_info_read(multi.get(), &messages))
        if (message->msg == CURLMSG_DONE)
            result = message->data.result;

    long status = 0;
    curl_easy_getinfo(easy.get(), CURLINFO_RESPONSE_CODE, &status);
    curl_multi_remove_handle(multi.get(), easy.get());

    if (body.tooLarge || result == CURLE_FILESIZE_EXCEEDED)
        return { State::invalidResponse, {} };
    if (result == CURLE_COULDNT_RESOLVE_HOST || result == CURLE_COULDNT_RESOLVE_PROXY)
        return { State::offline, {} };
    if (result != CURLE_OK || status != 200)
        return {};
    return { State::idle, std::move(body.bytes) };
}
}
