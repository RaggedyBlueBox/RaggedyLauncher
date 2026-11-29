#include "raggedy/runtime/embedded_jvm.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

int main()
{
    raggedy::runtime::PlanInput input;
    raggedy::runtime::PlanInput parsed;
    std::string parse_error;
    assert(raggedy::runtime::parse_java_command({"java", "-Xmx1G", "-cp", "a.jar:b.jar", "example.Main", "--version", "26.3"}, parsed, parse_error));
    assert(parsed.class_path.size() == 2 && parsed.main_class == "example.Main" && parsed.game_args.size() == 2);
    assert(!raggedy::runtime::parse_java_command({"java", "-cp", "a.jar", "bad/Main"}, parsed, parse_error));
    input.main_class = "TestMain";
    input.class_path = {"."};
    std::string error;
    assert(!raggedy::runtime::run_embedded_jvm("/not/a/jvm.so", input, error));
    const char* library = std::getenv("RAGGEDY_TEST_JVM");
    if (!library || !*library) return 0;
    char dir[] = "/tmp/raggedy-jvm-test-XXXXXX";
    assert(mkdtemp(dir));
    input.class_path = {dir};
    input.game_args = {"hello", "caf\xc3\xa9", "test"};
    const unsigned char code[] = {202,254,186,190,0,0,0,52,0,8,1,0,8,84,101,115,116,77,97,105,110,7,0,1,1,0,16,106,97,118,97,47,108,97,110,103,47,79,98,106,101,99,116,7,0,3,1,0,4,109,97,105,110,1,0,22,40,91,76,106,97,118,97,47,108,97,110,103,47,83,116,114,105,110,103,59,41,86,1,0,4,67,111,100,101,0,33,0,2,0,4,0,0,0,0,0,1,0,9,0,5,0,6,0,1,0,7,0,0,0,13,0,0,0,1,0,0,0,1,177,0,0,0,0,0,0};
    std::ofstream out(std::string(dir) + "/TestMain.class", std::ios::binary);
    out.write(reinterpret_cast<const char*>(code), sizeof(code));
    out.close();
    assert(raggedy::runtime::run_embedded_jvm(library, input, error));
    assert(!raggedy::runtime::run_embedded_jvm(library, input, error));
    assert(error.find("Restart") != std::string::npos);
    std::filesystem::remove_all(dir);
}
