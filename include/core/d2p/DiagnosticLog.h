#pragma once

#include <string>

namespace CoreLogic {

class DiagnosticLog {
public:
    static void reset();
    static void append(const std::string& component, const std::string& message);
};

} // namespace CoreLogic