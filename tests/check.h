#pragma once

#include <exception>
#include <iostream>
#include <source_location>
#include <string>
#include <string_view>

namespace PartoTest {

inline int passedChecks = 0;
inline int failedChecks = 0;

inline void check(bool passed, std::string_view what, std::source_location where = std::source_location::current()) {
    if (passed) {
        ++passedChecks;
        return;
    }
    ++failedChecks;
    std::string_view file = where.file_name();
    file = file.substr(file.find_last_of("/\\") + 1);
    std::cout << "FAILED: " << what << " (" << file << ':' << where.line() << ")\n";
}

template <typename Exception, typename Function>
void checkThrows(Function function, std::string_view what, std::source_location where = std::source_location::current()) {
    bool threwIt = false;
    try {
        function();
    }
    catch (const Exception&) {
        threwIt = true;
    }
    catch (...) {
    }
    check(threwIt, what, where);
}

template <typename Function>
void run(std::string_view group, Function function) {
    try {
        function();
    }
    catch (const std::exception& error) {
        check(false, std::string{group} + " threw " + error.what());
    }
}

inline int finish() {
    std::cout << passedChecks << " checks passed, " << failedChecks << " failed\n";
    return failedChecks == 0 ? 0 : 1;
}

}
