// A port of libalpm's version.c (GPL-2.0-or-later, the pacman developers).
#include "vercmp.h"

#include <cctype>
#include <cstring>
#include <string>

namespace {

int rpmvercmp(const std::string &a, const std::string &b) {
    if (a == b)
        return 0;
    std::string s1 = a, s2 = b;
    char *str1 = s1.data(), *str2 = s2.data();
    char *one = str1, *two = str2, *ptr1 = str1, *ptr2 = str2;

    while (*one && *two) {
        while (*one && !std::isalnum(static_cast<unsigned char>(*one)))
            ++one;
        while (*two && !std::isalnum(static_cast<unsigned char>(*two)))
            ++two;
        if (!*one || !*two)
            break;
        // Different separator lengths settle it, as in pacman.
        if ((one - ptr1) != (two - ptr2))
            return (one - ptr1) < (two - ptr2) ? -1 : 1;

        ptr1 = one;
        ptr2 = two;
        bool isnum;
        if (std::isdigit(static_cast<unsigned char>(*ptr1))) {
            while (*ptr1 && std::isdigit(static_cast<unsigned char>(*ptr1)))
                ++ptr1;
            while (*ptr2 && std::isdigit(static_cast<unsigned char>(*ptr2)))
                ++ptr2;
            isnum = true;
        } else {
            while (*ptr1 && std::isalpha(static_cast<unsigned char>(*ptr1)))
                ++ptr1;
            while (*ptr2 && std::isalpha(static_cast<unsigned char>(*ptr2)))
                ++ptr2;
            isnum = false;
        }
        const char old1 = *ptr1, old2 = *ptr2;
        *ptr1 = '\0';
        *ptr2 = '\0';

        // A numeric segment beats an alpha one.
        if (two == ptr2)
            return isnum ? 1 : -1;

        if (isnum) {
            while (*one == '0')
                ++one;
            while (*two == '0')
                ++two;
            const size_t l1 = std::strlen(one), l2 = std::strlen(two);
            if (l1 != l2)
                return l1 > l2 ? 1 : -1;
        }
        const int rc = std::strcmp(one, two);
        if (rc)
            return rc < 1 ? -1 : 1;

        *ptr1 = old1;
        one = ptr1;
        *ptr2 = old2;
        two = ptr2;
    }

    if (!*one && !*two)
        return 0;
    // A remaining alpha string never beats an empty one.
    if ((!*one && !std::isalpha(static_cast<unsigned char>(*two))) || std::isalpha(static_cast<unsigned char>(*one)))
        return -1;
    return 1;
}

struct Evr {
    std::string epoch, version, release;
    bool hasRelease = false;
};

Evr parse(const std::string &evr) {
    Evr result;
    size_t s = 0;
    while (s < evr.size() && std::isdigit(static_cast<unsigned char>(evr[s])))
        ++s;
    const size_t dash = evr.rfind('-');
    const bool dashAfter = dash != std::string::npos && dash >= s;
    size_t versionStart = 0;
    if (s < evr.size() && evr[s] == ':') {
        result.epoch = evr.substr(0, s);
        if (result.epoch.empty())
            result.epoch = "0";
        versionStart = s + 1;
    } else {
        result.epoch = "0";
    }
    if (dashAfter && dash >= versionStart) {
        result.version = evr.substr(versionStart, dash - versionStart);
        result.release = evr.substr(dash + 1);
        result.hasRelease = true;
    } else {
        result.version = evr.substr(versionStart);
    }
    return result;
}

} // namespace

int vercmp(const QString &a, const QString &b) {
    if (a == b)
        return 0;
    if (a.isEmpty())
        return -1;
    if (b.isEmpty())
        return 1;
    const Evr x = parse(a.toStdString()), y = parse(b.toStdString());
    int result = rpmvercmp(x.epoch, y.epoch);
    if (result == 0) {
        result = rpmvercmp(x.version, y.version);
        if (result == 0 && x.hasRelease && y.hasRelease)
            result = rpmvercmp(x.release, y.release);
    }
    return result;
}
