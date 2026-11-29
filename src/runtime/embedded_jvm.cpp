#include "raggedy/runtime/embedded_jvm.hpp"

#include "raggedy/core/paths.hpp"
#include <jni.h>

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace raggedy::runtime
{
    namespace
    {
        std::mutex vm_mutex;
        bool vm_attempted = false;
        using CreateVm = jint (JNICALL*)(JavaVM**, void**, void*);

        bool decode_utf8(const std::string& text, std::vector<jchar>& out)
        {
            out.clear();
            for (std::size_t i = 0; i < text.size();)
            {
                const auto first = static_cast<unsigned char>(text[i++]);
                std::uint32_t cp = 0;
                int continuation = 0;
                if (first < 0x80) cp = first;
                else if (first >= 0xc2 && first <= 0xdf) { cp = first & 0x1f; continuation = 1; }
                else if (first >= 0xe0 && first <= 0xef) { cp = first & 0x0f; continuation = 2; }
                else if (first >= 0xf0 && first <= 0xf4) { cp = first & 0x07; continuation = 3; }
                else return false;
                if (i + continuation > text.size()) return false;
                for (int j = 0; j < continuation; ++j)
                {
                    const auto next = static_cast<unsigned char>(text[i++]);
                    if ((next & 0xc0) != 0x80) return false;
                    cp = (cp << 6) | (next & 0x3f);
                }
                if ((continuation == 1 && cp < 0x80) || (continuation == 2 && cp < 0x800)
                    || (continuation == 3 && cp < 0x10000) || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return false;
                if (cp < 0x10000) out.push_back(static_cast<jchar>(cp));
                else { cp -= 0x10000; out.push_back(static_cast<jchar>(0xd800 + (cp >> 10))); out.push_back(static_cast<jchar>(0xdc00 + (cp & 0x3ff))); }
            }
            return true;
        }

        bool valid_class_name(const std::string& name)
        {
            if (name.empty()) return false;
            bool segment = false;
            for (unsigned char c : name)
            {
                if (c == '.') { if (!segment) return false; segment = false; continue; }
                if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '$')) return false;
                segment = true;
            }
            return segment;
        }
    }

    bool parse_java_command(const std::vector<std::string>& arguments, PlanInput& out, std::string& error)
    {
        out = {};
        error.clear();
        if (arguments.size() < 4 || arguments.front().empty())
        {
            error = "The Java launch command is incomplete.";
            return false;
        }
        PlanInput result;
        result.java_executable = arguments.front();
        std::size_t i = 1;
        while (i < arguments.size() && arguments[i] != "-cp" && arguments[i] != "-classpath" && arguments[i] != "--class-path")
        {
            if (arguments[i].empty() || arguments[i][0] != '-')
            {
                error = "A Java VM option is invalid.";
                return false;
            }
            result.jvm_args.push_back(arguments[i++]);
        }
        if (i + 2 >= arguments.size())
        {
            error = "The Java class path or main class is missing.";
            return false;
        }
        const auto& class_path = arguments[++i];
#ifdef _WIN32
        constexpr char separator = ';';
#else
        constexpr char separator = ':';
#endif
        std::size_t start = 0;
        while (start <= class_path.size())
        {
            const auto end = class_path.find(separator, start);
            auto path = class_path.substr(start, end == std::string::npos ? end : end - start);
            if (path.empty()) { error = "The Java class path is invalid."; return false; }
            result.class_path.push_back(std::move(path));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        result.main_class = arguments[++i];
        if (!valid_class_name(result.main_class)) { error = "The Java main class is invalid."; return false; }
        result.game_args.assign(arguments.begin() + static_cast<std::ptrdiff_t>(i + 1), arguments.end());
        out = std::move(result);
        return true;
    }

    bool run_embedded_jvm(const std::string& jvm_library, const PlanInput& input, std::string& error)
    {
        error.clear();
        if (jvm_library.empty() || input.class_path.empty() || !valid_class_name(input.main_class))
        {
            error = "The Java runtime, class path, or main class is missing or invalid.";
            return false;
        }
        if (input.game_args.size() > 65535 || input.jvm_args.size() > 65535)
        {
            error = "Too many Java arguments.";
            return false;
        }
        std::vector<std::vector<jchar>> arguments;
        arguments.reserve(input.game_args.size());
        for (const auto& arg : input.game_args)
        {
            std::vector<jchar> utf16;
            if (!decode_utf8(arg, utf16)) { error = "A game argument is not valid UTF-8."; return false; }
            arguments.push_back(std::move(utf16));
        }
        std::string class_path;
        for (const auto& path : input.class_path)
        {
            if (path.empty() || path.find('\0') != std::string::npos) { error = "The class path is invalid."; return false; }
            if (!class_path.empty())
            {
#ifdef _WIN32
                class_path += ';';
#else
                class_path += ':';
#endif
            }
            class_path += path;
        }
        std::vector<std::string> options = input.jvm_args;
        options.push_back("-Djava.class.path=" + class_path);
        if (!input.native_directory.empty()) options.push_back("-Djava.library.path=" + input.native_directory);
        std::vector<JavaVMOption> vm_options;
        vm_options.reserve(options.size());
        for (auto& option : options)
        {
            if (option.empty() || option.find('\0') != std::string::npos) { error = "A Java VM option is invalid."; return false; }
            vm_options.push_back(JavaVMOption{option.data(), nullptr});
        }
        std::lock_guard<std::mutex> lock(vm_mutex);
        if (vm_attempted) { error = "Restart the launcher before starting Java again."; return false; }
#ifdef _WIN32
        if (!core::valid_relative_path(jvm_library)) { error = "The packaged Java runtime path is invalid."; return false; }
        std::wstring library_name(jvm_library.begin(), jvm_library.end());
        std::replace(library_name.begin(), library_name.end(), L'/', L'\\');
        HMODULE library = LoadPackagedLibrary(library_name.c_str(), 0);
        auto create = library ? reinterpret_cast<CreateVm>(GetProcAddress(library, "JNI_CreateJavaVM")) : nullptr;
#else
        void* library = dlopen(jvm_library.c_str(), RTLD_NOW | RTLD_LOCAL);
        auto create = library ? reinterpret_cast<CreateVm>(dlsym(library, "JNI_CreateJavaVM")) : nullptr;
#endif
        if (!create) { error = "The packaged Java runtime could not be loaded."; return false; }
        vm_attempted = true;
        JavaVMInitArgs init{};
        init.version = JNI_VERSION_1_8;
        init.nOptions = static_cast<jint>(vm_options.size());
        init.options = vm_options.data();
        init.ignoreUnrecognized = JNI_FALSE;
        JavaVM* vm = nullptr;
        JNIEnv* env = nullptr;
        if (create(&vm, reinterpret_cast<void**>(&env), &init) != JNI_OK || !vm || !env)
        {
            error = "The Java runtime failed to initialize.";
            return false;
        }
        bool success = false;
        std::string class_name = input.main_class;
        std::replace(class_name.begin(), class_name.end(), '.', '/');
        jclass main_class = env->FindClass(class_name.c_str());
        jclass string_class = main_class && !env->ExceptionCheck() ? env->FindClass("java/lang/String") : nullptr;
        jmethodID main = main_class && string_class && !env->ExceptionCheck() ? env->GetStaticMethodID(main_class, "main", "([Ljava/lang/String;)V") : nullptr;
        jobjectArray array = main && !env->ExceptionCheck() ? env->NewObjectArray(static_cast<jsize>(arguments.size()), string_class, nullptr) : nullptr;
        if (main && array && !env->ExceptionCheck())
        {
            bool arguments_ready = true;
            for (jsize i = 0; i < static_cast<jsize>(arguments.size()); ++i)
            {
                const auto& value = arguments[static_cast<std::size_t>(i)];
                const jchar empty = 0;
                jstring item = env->NewString(value.empty() ? &empty : value.data(), static_cast<jsize>(value.size()));
                if (!item) { arguments_ready = false; break; }
                env->SetObjectArrayElement(array, i, item);
                env->DeleteLocalRef(item);
                if (env->ExceptionCheck()) { arguments_ready = false; break; }
            }
            if (arguments_ready && !env->ExceptionCheck())
            {
                env->CallStaticVoidMethod(main_class, main, array);
                success = !env->ExceptionCheck();
            }
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (array) env->DeleteLocalRef(array);
        if (string_class) env->DeleteLocalRef(string_class);
        if (main_class) env->DeleteLocalRef(main_class);
        if (vm->DestroyJavaVM() != JNI_OK) success = false;
        if (!success) error = "The Java main method could not complete.";
        return success;
    }
}
