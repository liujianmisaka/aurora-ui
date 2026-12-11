// Aurora UI - minimal self-contained test framework.
//
// No third-party dependencies. A test executable links every test translation
// unit; each TEST_CASE registers itself in a process-wide registry before main()
// runs. The runner (aurora::test::run) is expected to be called from main after
// the single aurora::Application instance has been constructed, because window,
// text and theme tests rely on GDI+ being initialized.
//
// Usage:
//   TEST_CASE("core.point_arithmetic") {
//       CHECK(Point{1, 2} + Point{3, 4} == Point{4, 6});
//       CHECK_EQ(value, 42);
//       REQUIRE(pointer != nullptr);   // aborts the current test case on failure
//   }
//
// Output intentionally uses std::cout + std::format: std::print/println are
// unavailable with the MinGW GCC 15.2 toolchain used by this project.
#pragma once


namespace aurora::test {

// ---------------------------------------------------------------------------
// Registry
// ---------------------------------------------------------------------------

struct TestCase {
    std::string name;
    void (*function)() = nullptr;
};

// Function-local static so the registry is initialized on first use regardless
// of static initialization order across translation units.
inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

// Registers a test case during static initialization.
class Registrar {
public:
    Registrar(std::string name, void (*function)()) {
        registry().push_back(TestCase{std::move(name), function});
    }
};

namespace detail {

// Thrown by REQUIRE to abort only the current test case.
struct RequirementFailed {};

// Thrown by SKIP_TEST when an optional environment dependency is unavailable.
struct TestSkipped {
    std::string reason;
};

[[noreturn]] inline void skip(std::string reason) {
    throw TestSkipped{std::move(reason)};
}

struct RunState {
    std::size_t checks = 0;
    std::size_t failures = 0;
    std::string current_test;
};

inline RunState& state() {
    static RunState current;
    return current;
}

inline void reportFailure(const char* file, int line, std::string message) {
    ++state().failures;
    std::cout << std::format("  FAILED  {}:{}: {}\n", file, line, message);
}

// Best-effort value rendering for failure messages. Types without a std::formatter
// (Color, custom structs, ...) fall back to a placeholder instead of failing to
// compile: checking is more important than pretty-printing.
template <typename T>
[[nodiscard]] std::string describe(const T& value) {
    using Value = std::remove_cvref_t<T>;
    if constexpr (std::formattable<Value, char>) {
        return std::format("{}", value);
    } else {
        return "<value>";
    }
}

// std::cmp_equal only accepts the standard integer types; bool/wchar_t and the
// character types are handled by the plain operator== fallback below.
template <typename Type>
concept StandardInteger = std::is_integral_v<std::remove_cv_t<Type>> &&
                          !std::is_same_v<std::remove_cv_t<Type>, bool> &&
                          !std::is_same_v<std::remove_cv_t<Type>, wchar_t> &&
                          !std::is_same_v<std::remove_cv_t<Type>, char16_t> &&
                          !std::is_same_v<std::remove_cv_t<Type>, char32_t>;

// Sign-correct equality for mixed integer types (avoids -Wsign-compare warnings
// in the assertion template when tests compare int and std::size_t).
template <typename Actual, typename Expected>
[[nodiscard]] constexpr bool valuesEqual(const Actual& actual, const Expected& expected) {
    using Left = std::remove_cvref_t<Actual>;
    using Right = std::remove_cvref_t<Expected>;
    if constexpr (StandardInteger<Left> && StandardInteger<Right>) {
        return std::cmp_equal(actual, expected);
    } else if constexpr (requires { static_cast<bool>(actual == expected); }) {
        return static_cast<bool>(actual == expected);
    } else {
        return false;
    }
}

inline void check(bool passed, const char* file, int line, const char* expression) {
    ++state().checks;
    if (!passed) {
        reportFailure(file, line, std::format("CHECK({})", expression));
    }
}

inline void require(bool passed, const char* file, int line, const char* expression) {
    ++state().checks;
    if (!passed) {
        reportFailure(file, line, std::format("REQUIRE({})", expression));
        throw RequirementFailed{};
    }
}

template <typename Actual, typename Expected>
void checkEqual(const Actual& actual, const Expected& expected, const char* file, int line,
                const char* actual_expression, const char* expected_expression) {
    ++state().checks;
    if (valuesEqual(actual, expected)) {
        return;
    }
    reportFailure(file, line,
                  std::format("CHECK_EQ({}, {}) failed: actual = {}, expected = {}", actual_expression,
                              expected_expression, describe(actual), describe(expected)));
}

template <typename Actual, typename Expected, typename Tolerance>
void checkNear(const Actual& actual, const Expected& expected, const Tolerance& tolerance, const char* file, int line,
               const char* actual_expression, const char* expected_expression) {
    static_assert(std::is_arithmetic_v<std::remove_cvref_t<Actual>>,
                  "CHECK_NEAR requires an arithmetic actual value");
    static_assert(std::is_arithmetic_v<std::remove_cvref_t<Expected>>,
                  "CHECK_NEAR requires an arithmetic expected value");
    static_assert(std::is_arithmetic_v<std::remove_cvref_t<Tolerance>>,
                  "CHECK_NEAR requires an arithmetic tolerance");
    ++state().checks;
    const long double difference =
        static_cast<long double>(actual) - static_cast<long double>(expected);
    const long double magnitude = difference < 0.0L ? -difference : difference;
    if (magnitude <= static_cast<long double>(tolerance)) {
        return;
    }
    reportFailure(file, line,
                  std::format("CHECK_NEAR({}, {}, {}) failed: actual = {}, expected = {}, delta = {}",
                              actual_expression, expected_expression, describe(tolerance), describe(actual),
                              describe(expected), describe(static_cast<double>(magnitude))));
}

}  // namespace detail

// ---------------------------------------------------------------------------
// Runner
// ---------------------------------------------------------------------------

// Runs every registered test whose name contains `filter` (empty = all).
// Supported arguments: positional substring filter, --filter=<substring>,
// --list (prints test names and exits 0). Returns a non-zero process exit code
// when a test failed or when the filter matched nothing.
inline int run(int argc, char** argv) {
    std::string filter;
    bool list_only = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--list") {
            list_only = true;
        } else if (argument.starts_with("--filter=")) {
            filter = std::string(argument.substr(std::string_view("--filter=").size()));
        } else if (!argument.empty() && filter.empty()) {
            filter = std::string(argument);
        }
    }

    const std::vector<TestCase>& cases = registry();
    if (list_only) {
        for (const TestCase& test : cases) {
            std::cout << test.name << '\n';
        }
        return 0;
    }

    std::vector<const TestCase*> selected;
    selected.reserve(cases.size());
    for (const TestCase& test : cases) {
        if (filter.empty() || test.name.find(filter) != std::string::npos) {
            selected.push_back(&test);
        }
    }

    std::cout << std::format("Aurora UI tests: {} of {} cases selected", selected.size(), cases.size());
    if (!filter.empty()) {
        std::cout << std::format(" (filter: \"{}\")", filter);
    }
    std::cout << '\n';

    if (selected.empty()) {
        std::cout << "No test matched the filter.\n";
        return 1;
    }

    std::size_t failed_tests = 0;
    std::size_t skipped_tests = 0;
    std::size_t total_checks = 0;
    std::vector<std::string> failed_names;

    for (const TestCase* test : selected) {
        detail::RunState& current = detail::state();
        current.current_test = test->name;
        current.checks = 0;
        current.failures = 0;

        std::cout << std::format("[ RUN      ] {}\n", test->name);
        bool skipped = false;
        try {
            test->function();
        } catch (const detail::TestSkipped& skipped_case) {
            skipped = true;
            std::cout << std::format("[  SKIPPED ] {} ({})\n", test->name,
                                     skipped_case.reason);
        } catch (const detail::RequirementFailed&) {
            // REQUIRE already reported the failure; the rest of the case is skipped.
        } catch (const std::exception& error) {
            detail::reportFailure("<exception>", 0, std::format("unexpected exception: {}", error.what()));
        } catch (...) {
            detail::reportFailure("<exception>", 0, "unexpected non-standard exception");
        }

        total_checks += current.checks;
        if (skipped) {
            ++skipped_tests;
        } else if (current.failures == 0) {
            std::cout << std::format("[       OK ] {} ({} checks)\n", test->name, current.checks);
        } else {
            std::cout << std::format("[  FAILED  ] {} ({} checks, {} failures)\n", test->name, current.checks,
                                     current.failures);
            ++failed_tests;
            failed_names.push_back(test->name);
        }
    }

    std::cout << std::format("[==========] {} test cases ran, {} checks, {} skipped\n", selected.size(),
                             total_checks, skipped_tests);
    if (failed_tests == 0) {
        const std::string skipped_suffix =
            skipped_tests == 0 ? std::string{} : std::format(" ({} skipped)", skipped_tests);
        std::cout << std::format("[  PASSED  ] all {} test cases{}\n", selected.size(),
                                 skipped_suffix);
        return 0;
    }
    std::cout << std::format("[  FAILED  ] {} of {} test cases:\n", failed_tests, selected.size());
    for (const std::string& name : failed_names) {
        std::cout << std::format("[  FAILED  ] {}\n", name);
    }
    return 1;
}

}  // namespace aurora::test

// ---------------------------------------------------------------------------
// Macros
// ---------------------------------------------------------------------------

#define AURORA_TEST_DETAIL_CONCAT_IMPL(left, right) left##right
#define AURORA_TEST_DETAIL_CONCAT(left, right) AURORA_TEST_DETAIL_CONCAT_IMPL(left, right)

// Defines and registers one test case. `name` should be a string literal, e.g.
// TEST_CASE("signal.order").
#define TEST_CASE(name)                                                                                          \
    static void AURORA_TEST_DETAIL_CONCAT(aurora_test_case_, __LINE__)();                                        \
    [[maybe_unused]] static const ::aurora::test::Registrar AURORA_TEST_DETAIL_CONCAT(                            \
        aurora_test_registrar_, __LINE__)(name, &AURORA_TEST_DETAIL_CONCAT(aurora_test_case_, __LINE__));         \
    static void AURORA_TEST_DETAIL_CONCAT(aurora_test_case_, __LINE__)()

// Records a failure and continues the current test case.
#define CHECK(expression)                                                                                        \
    ::aurora::test::detail::check(static_cast<bool>(expression), __FILE__, __LINE__, #expression)
// Records a failure and aborts the current test case (via an internal exception).
#define REQUIRE(expression)                                                                                      \
    ::aurora::test::detail::require(static_cast<bool>(expression), __FILE__, __LINE__, #expression)
// Records a failure with the rendered actual/expected values.
#define CHECK_EQ(actual, expected)                                                                               \
    ::aurora::test::detail::checkEqual((actual), (expected), __FILE__, __LINE__, #actual, #expected)
// Records a failure when |actual - expected| > tolerance (arithmetic types only).
#define CHECK_NEAR(actual, expected, tolerance)                                                                  \
    ::aurora::test::detail::checkNear((actual), (expected), (tolerance), __FILE__, __LINE__, #actual, #expected)
// Marks the current test as skipped instead of passing vacuously.
#define SKIP_TEST(message) ::aurora::test::detail::skip(std::string(message))
