#pragma once
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <cstdlib>
#include <ctime>
#include <string>
#include <string_view>
#include <memory>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

// A company workstation may coordinate its LAN transfers through a forwarded
// local bridge port. Never send printer credentials, device IDs or the shared
// key on the wire. Both sides must know the same printer ID and per-site key.
namespace OmenDesktop {
class Transfer {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    std::string device, key, id;
    INTERNET_PORT port = 0;
    bool held = false;

    static std::string hex(const unsigned char* bytes, size_t len) {
        constexpr char digits[] = "0123456789abcdef";
        std::string output;
        output.reserve(len * 2);
        for (size_t i = 0; i < len; ++i) {
            output += digits[bytes[i] >> 4];
            output += digits[bytes[i] & 15];
        }
        return output;
    }

    std::string sign(const std::string& data) {
        BCRYPT_ALG_HANDLE alg = nullptr;
        BCRYPT_HASH_HANDLE hash = nullptr;
        unsigned char mac[32]{};
        auto input = device + "\n" + data;
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
            return {};
        const bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, reinterpret_cast<PUCHAR>(key.data()), ULONG(key.size()), 0) >= 0
            && BCryptHashData(hash, reinterpret_cast<PUCHAR>(input.data()), ULONG(input.size()), 0) >= 0
            && BCryptFinishHash(hash, mac, sizeof(mac), 0) >= 0;
        if (hash) BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(alg, 0);
        return ok ? hex(mac, sizeof(mac)) : std::string{};
    }

    bool post(const char* action) {
        const std::string text = std::string(action) + " " + std::to_string(std::time(nullptr)) + " " + id;
        const auto proof = sign(text), expected = sign("ok " + text);
        if (proof.empty() || expected.empty()) return false;
        auto body = text + " " + proof;
        Handle session(WinHttpOpen(L"OmenStudio/1", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
        if (!session || !WinHttpSetTimeouts(session.get(), 1500, 1500, 2500, 9000)) return false;
        Handle connection(WinHttpConnect(session.get(), L"127.0.0.1", port, 0), WinHttpCloseHandle);
        if (!connection) return false;
        Handle req(WinHttpOpenRequest(connection.get(), L"POST", L"/omen/desktop", nullptr, nullptr, nullptr, 0), WinHttpCloseHandle);
        DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
        if (!req || !WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable))
            || !WinHttpSendRequest(req.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, body.data(), DWORD(body.size()), DWORD(body.size()), 0)
            || !WinHttpReceiveResponse(req.get(), nullptr)) return false;
        DWORD status{}, len = sizeof(status);
        if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &len, nullptr)
            || status != 200) return false;
        wchar_t ack[65]{};
        len = sizeof(ack);
        if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_CUSTOM, L"X-Omen-Ack", ack, &len, nullptr)
            || len != 64 * sizeof(wchar_t)) return false;
        unsigned diff = 0;
        for (size_t i = 0; i < 64; ++i) diff |= unsigned(ack[i]) ^ unsigned(expected[i]);
        return diff == 0;
    }

public:
    Transfer() = default;
    Transfer(const Transfer&) = delete;
    Transfer& operator=(const Transfer&) = delete;
    bool claim(const std::string& serial) {
        const char* raw_port = std::getenv("OMEN_BRIDGE_PORT");
        const char* raw_key = std::getenv("OMEN_BRIDGE_TOKEN");
        if (!raw_port && !raw_key) return true; // ordinary standalone LAN usage
        if (held || !raw_port || !raw_key || serial.empty()) return false;
        const std::string_view p(raw_port);
        key = raw_key;
        if (p.empty() || p.size() > 5 || p.find_first_not_of("0123456789") != p.npos ||
            key.size() != 64 || key.find_first_not_of("0123456789abcdef") != key.npos) return false;
        const auto n = std::strtoul(raw_port, nullptr, 10);
        if (n == 0 || n > 65535) return false;
        port = INTERNET_PORT(n);
        device = serial;
        unsigned char nonce[16]{};
        if (BCryptGenRandom(nullptr, nonce, sizeof(nonce), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
        id = hex(nonce, sizeof(nonce));
        held = post("claim");
        return held;
    }
    bool finish() {
        if (!held) return true;
        held = false;
        return post("finish");
    }
    ~Transfer() {
        // If the response is lost the bridge continues to block other sends.
        try { finish(); } catch (...) {}
        if (!key.empty()) SecureZeroMemory(key.data(), key.size());
    }
};
} // namespace OmenDesktop
#endif
