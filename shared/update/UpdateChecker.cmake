function(gett1_add_update_checker target)
    set(update_directory "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")

    if(NOT EXISTS "${update_directory}/vendor/json.hpp")
        set(json_include_dir "${CMAKE_CURRENT_BINARY_DIR}/gett1-update-dependencies")
        file(MAKE_DIRECTORY "${json_include_dir}/vendor")
        file(DOWNLOAD
            https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp
            "${json_include_dir}/vendor/json.hpp"
            EXPECTED_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63
            TLS_VERIFY ON)
        target_include_directories(${target} PRIVATE "${json_include_dir}")
    endif()
    if(WIN32)
        include(FetchContent)
        set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
        set(CARES_STATIC ON)
        set(CARES_SHARED OFF)
        set(CARES_BUILD_TOOLS OFF)
        set(CARES_INSTALL OFF)
        FetchContent_Declare(gett1_cares
            URL https://github.com/c-ares/c-ares/releases/download/v1.34.9/c-ares-1.34.9.tar.gz
            URL_HASH SHA256=9364b70a12eb59a06830fb488d9357f90100dff0d98b23ea3593a183d43e6f2f
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(gett1_cares)
        set(CARES_INCLUDE_DIR "${gett1_cares_SOURCE_DIR}/include")
        set(CARES_LIBRARY c-ares::cares_static)
        set(CARES_USE_STATIC_LIBS ON)
        set(ENABLE_ARES ON)
        set(ENABLE_THREADED_RESOLVER OFF)

        set(BUILD_CURL_EXE OFF)
        set(BUILD_SHARED_LIBS OFF)
        set(BUILD_STATIC_LIBS ON)
        set(BUILD_TESTING OFF)
        set(CURL_USE_SCHANNEL ON)
        set(CURL_USE_OPENSSL OFF)
        set(CURL_USE_LIBPSL OFF)
        set(CURL_USE_LIBSSH2 OFF)
        set(CURL_ZLIB OFF)
        set(CURL_BROTLI OFF)
        set(CURL_ZSTD OFF)
        foreach(feature ALTSVC COOKIES DICT FILE FTP GOPHER HSTS IMAP IPFS LDAP LDAPS MQTT
                        POP3 RTSP SMB SMTP TELNET TFTP WEBSOCKETS)
            set(CURL_DISABLE_${feature} ON)
        endforeach()
        set(CURL_DISABLE_INSTALL ON)
        FetchContent_Declare(gett1_curl
            URL https://github.com/curl/curl/releases/download/curl-8_24_0/curl-8.24.0.tar.xz
            URL_HASH SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(gett1_curl)
        target_compile_definitions(${target} PRIVATE CURL_STATICLIB)
    else()
        find_package(CURL REQUIRED)
    endif()

    target_sources(${target} PRIVATE
        "${update_directory}/UpdateChecker.cpp"
        "${update_directory}/UpdateTransport.cpp"
        "${update_directory}/UpdateNotificationComponent.cpp")
    target_link_libraries(${target} PRIVATE CURL::libcurl)
endfunction()
