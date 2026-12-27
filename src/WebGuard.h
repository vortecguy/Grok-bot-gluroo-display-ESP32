// Tells Grok Bot's own pages apart from other web pages, and slows down password guessing. No
// Arduino dependencies, so the host tests use it as is. Adapted from David Cintron's GlucoCube fork
// (loudestnoise/glucocube, MIT).
#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace webguard {

// Case-insensitive: is `s` (of length n) exactly `want`?
inline bool sameName(const char* s, size_t n, const char* want) {
    const size_t a = strlen(want);
    if (a == 0 || n != a) return false;
    for (size_t i = 0; i < n; i++) {
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)want[i])) return false;
    }
    return true;
}

// Is the Host header this device's IP address or its name (grokbot-kitchen), alone or followed by a
// home network's domain? A page using DNS rebinding sends a name under its own site's domain instead,
// which may start with this device's name, so only domains nobody can register are accepted. On a
// network with another domain, the IP address and .local still work.
inline bool hostIsDevice(const char* host, const char* ip, const char* name) {
    if (host == nullptr || host[0] == '\0') return false;
    const char* colon = strchr(host, ':');
    if (colon != nullptr && strcmp(colon, ":80") != 0) return false;
    const size_t n = colon != nullptr ? (size_t)(colon - host) : strlen(host);
    if (ip != nullptr && sameName(host, n, ip)) return true;
    if (name == nullptr || name[0] == '\0') return false;
    const size_t a = strlen(name);
    if (n < a || !sameName(host, a, name)) return false;
    if (n == a) return true;
    for (const char* domain : {".local", ".lan", ".home", ".home.arpa", ".internal", ".localdomain"}) {
        if (sameName(host + a, n - a, domain)) return true;
    }
    return false;
}

// Browsers name the page that sent a request in Origin (always for a POST from another site);
// scripts such as curl send none. Our own page's origin is http:// plus the Host it was opened at.
inline bool originIsOwnPage(const char* origin, const char* host) {
    if (origin == nullptr || origin[0] == '\0') return true;
    if (host == nullptr || strncmp(origin, "http://", 7) != 0) return false;
    return sameName(origin + 7, strlen(origin + 7), host);
}

// Printable ASCII (spaces allowed) of minLen to maxLen characters. Keeps control characters out of
// stored passwords.
inline bool plainText(const char* s, size_t minLen, size_t maxLen) {
    if (s == nullptr) return false;
    size_t n = 0;
    for (; s[n] != '\0'; n++) {
        if (n >= maxLen || s[n] < 32 || s[n] > 126) return false;
    }
    return n >= minLen;
}

constexpr size_t ADMIN_PASSWORD_MIN = 8;
constexpr size_t ADMIN_PASSWORD_MAX = 64;
constexpr size_t WIFI_PASSWORD_MAX = 64;

// How long no settings password is checked after `failures` wrong ones in a row: 2 s for the first
// three (a typing mistake), then doubling up to about a minute.
inline uint32_t wrongPasswordWaitMs(unsigned failures) {
    if (failures == 0) return 0;
    if (failures <= 3) return 2000;
    const unsigned doublings = failures - 3 < 5 ? failures - 3 : 5;
    return 2000u << doublings;
}

}  // namespace webguard
