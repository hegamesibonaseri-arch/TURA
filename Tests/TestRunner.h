#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

// A deliberately tiny assertion framework: the test binary has to be trivial to
// build and run in CI, on any platform, without pulling in juce_gui or juce_audio.
namespace tura_test
{
struct Registry
{
    struct Case
    {
        juce::String name;
        std::function<void()> fn;
    };

    std::vector<Case> cases;
    juce::String current;
    int checks = 0;
    int failures = 0;

    static Registry& get()
    {
        static Registry instance;
        return instance;
    }

    void add (const char* name, std::function<void()> fn)
    {
        cases.push_back ({ juce::String (name), std::move (fn) });
    }

    void check (bool passed, const juce::String& expression, const char* file, int line)
    {
        ++checks;
        if (passed) return;

        ++failures;
        std::cout << "  FAIL  " << current << "\n        "
                  << expression << "\n        at " << file << ":" << line << std::endl;
    }

    int runAll()
    {
        std::cout << "Running " << (int) cases.size() << " Tura test" << (cases.size() == 1 ? "" : "s") << "...\n";

        for (auto& c : cases)
        {
            current = c.name;
            const int before = failures;
            try
            {
                c.fn();
            }
            catch (const std::exception& e)
            {
                ++failures;
                std::cout << "  FAIL  " << current << "\n        threw: " << e.what() << std::endl;
            }
            catch (...)
            {
                ++failures;
                std::cout << "  FAIL  " << current << "\n        threw an unknown exception" << std::endl;
            }

            std::cout << (failures == before ? "[ ok ] " : "[FAIL] ") << c.name << std::endl;
        }

        std::cout << "\n" << checks << " checks, " << failures << " failure"
                  << (failures == 1 ? "" : "s") << std::endl;
        return failures == 0 ? 0 : 1;
    }
};

struct Registrar
{
    Registrar (const char* name, std::function<void()> fn) { Registry::get().add (name, fn); }
};
} // namespace tura_test

/** Declares a test case: the body is an ordinary function. */
#define TURA_TEST(name)                                                  \
    static void name();                                                   \
    static ::tura_test::Registrar name##_registrar { #name, name };       \
    static void name()

// Variadic so that braced initialisers such as std::vector<int> { 0, 4, 7 }
// can be used directly inside the assertion.
#define CHECK(...)          ::tura_test::Registry::get().check ((__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)
#define CHECK_EQ(a, b)      CHECK ((a) == (b))
#define CHECK_NEAR(a, b, t) CHECK (std::abs ((double) (a) - (double) (b)) <= (double) (t))
