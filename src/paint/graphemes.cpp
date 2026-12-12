// Use the Windows ICU character iterator. UText reports native UTF-8
// offsets, so a rich-text selection never needs a UTF-16 round trip.
module;
#include <icu.h>

module aurora.ui;
import std;
import :editing;

namespace aurora {
namespace {
struct Boundaries {
    UErrorCode status = U_ZERO_ERROR;
    UText utf8 = UTEXT_INITIALIZER;
    UBreakIterator* iter = nullptr;
    explicit Boundaries(std::wstring_view text) {
        static_assert(sizeof(UChar) == sizeof(wchar_t));
        iter = ubrk_open(UBRK_CHARACTER, "root", reinterpret_cast<const UChar*>(text.data()),
                         static_cast<int>(text.size()), &status);
        check();
    }
    explicit Boundaries(std::string_view text) {
        utext_openUTF8(&utf8, text.empty() ? "" : text.data(), static_cast<int64_t>(text.size()), &status);
        iter = ubrk_open(UBRK_CHARACTER, "root", nullptr, 0, &status);
        if (iter) ubrk_setUText(iter, &utf8, &status);
        check();
    }
    Boundaries(const Boundaries&) = delete;
    Boundaries& operator=(const Boundaries&) = delete;
    void check() {
        if (!iter || U_FAILURE(status)) {
            if (iter) ubrk_close(iter);
            utext_close(&utf8);
            throw std::runtime_error("ICU character break iterator unavailable");
        }
    }
    ~Boundaries() {
        ubrk_close(iter);
        utext_close(&utf8);
    }
    int floor(int position) const {
        // preceding() can normalize an interior surrogate to its leading
        // unit *before* moving. Walk back from the next boundary instead.
        (void)ubrk_following(iter, position);
        return std::max(0, ubrk_previous(iter));
    }
};
}  // namespace

std::vector<int> graphemeBoundaries(std::string_view text) {
    Boundaries cursor(text);
    std::vector<int> result;
    for (int i = ubrk_first(cursor.iter); i != UBRK_DONE; i = ubrk_next(cursor.iter))
        result.push_back(i);
    return result;
}

namespace detail {

std::vector<int> clusterStops(std::wstring_view text) {
    Boundaries cursor(text);
    std::vector<int> stops;
    for (int i = ubrk_first(cursor.iter); i != UBRK_DONE; i = ubrk_next(cursor.iter)) stops.push_back(i);
    return stops;
}

int clusterStart(std::wstring_view text, int offset) {
    const auto size = static_cast<int>(text.size());
    if (offset <= 0 || offset >= size) return std::clamp(offset, 0, size);
    return Boundaries(text).floor(offset);
}
int previousGrapheme(std::wstring_view text, int offset) {
    if (offset <= 0) return 0;
    return std::max(0, ubrk_preceding(Boundaries(text).iter, std::min(offset, static_cast<int>(text.size()))));
}
int nextGrapheme(std::wstring_view text, int offset) {
    if (offset >= static_cast<int>(text.size())) return static_cast<int>(text.size());
    const int result = ubrk_following(Boundaries(text).iter, std::max(0, offset));
    return result == UBRK_DONE ? static_cast<int>(text.size()) : result;
}
int utf8ClusterStart(std::string_view text, int offset) {
    const auto size = static_cast<int>(text.size());
    if (offset <= 0 || offset >= size) return std::clamp(offset, 0, size);
    return Boundaries(text).floor(offset);
}
std::size_t previousUtf8Offset(std::string_view text, std::size_t offset) {
    if (offset == 0) return 0;
    return static_cast<std::size_t>(std::max(0, ubrk_preceding(
        Boundaries(text).iter, static_cast<int>(std::min(offset, text.size())))));
}
std::size_t nextUtf8Offset(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) return text.size();
    const int result = ubrk_following(Boundaries(text).iter, static_cast<int>(offset));
    return result == UBRK_DONE ? text.size() : static_cast<std::size_t>(result);
}

}  // namespace detail
}  // namespace aurora
