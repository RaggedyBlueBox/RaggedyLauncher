#pragma once

#include "raggedy/runtime/launch_plan_builder.hpp"

#include <string>

namespace raggedy::runtime
{
    // Starts the Java main method in the current process using JNI. The caller
    // must run this off the UI thread and enforce account/ownership checks.
    // Only one JVM creation attempt is allowed per process.
    bool run_embedded_jvm(const std::string& jvm_library, const PlanInput& input, std::string& error);
    bool parse_java_command(const std::vector<std::string>& arguments, PlanInput& out, std::string& error);
}
