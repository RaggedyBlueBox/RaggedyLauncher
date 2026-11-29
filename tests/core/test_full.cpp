#include "raggedy/app/launcher.hpp"
#include "raggedy/auth/device_code.hpp"
#include "raggedy/catalog/built_in.hpp"
#include "raggedy/controller/navigation.hpp"
#include "raggedy/core/json.hpp"
#include "raggedy/diagnostics/report.hpp"
#include "raggedy/download/queue.hpp"
#include "raggedy/graphics/layer.hpp"
#include "raggedy/mods/mod_pack.hpp"
#include "raggedy/mods/mod_plan.hpp"
#include "raggedy/mods/mod_source.hpp"
#include "raggedy/performance/options.hpp"
#include "raggedy/platform/interfaces.hpp"
#include "raggedy/remote/session.hpp"
#include "raggedy/runtime/launch_plan_builder.hpp"
#include "raggedy/mods/modrinth_pack.hpp"
#include "raggedy/mods/mrpack_index.hpp"
#include "raggedy/runtime/session.hpp"
#include "raggedy/storage/profile_store.hpp"
#include "raggedy/storage/settings.hpp"
#include "raggedy/ui/screen_models.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    std::vector<std::byte> bytes_from(std::string_view text)
    {
        std::vector<std::byte> result;
        result.reserve(text.size());
        for (const char c : text)
        {
            result.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
        }
        return result;
    }

    class FakeHttp : public raggedy::platform::IHttpClient
    {
    public:
        int status = 200;
        std::vector<std::byte> body;
        std::string error;

        raggedy::platform::HttpResponse send(const raggedy::platform::HttpRequest& request) override
        {
            last_method = request.method;
            last_url = request.url;
            return {status, body, error};
        }

        std::string last_method;
        std::string last_url;
    };

    class FakeFiles : public raggedy::platform::IFileSystem
    {
    public:
        bool result = true;
        std::string written_path;
        std::string written_text;
        std::vector<std::byte> written_bytes;
        std::map<std::string, std::string> texts;

        bool read_text(const std::string& path, std::string& out) override
        {
            const auto item = texts.find(path);
            if (item == texts.end())
            {
                return false;
            }
            out = item->second;
            return true;
        }

        bool write_text(const std::string& path, const std::string& text) override
        {
            written_path = path;
            written_text = text;
            return result;
        }

        bool write_bytes(const std::string& path, const std::vector<std::byte>& bytes) override
        {
            written_path = path;
            written_bytes = bytes;
            return result;
        }

        bool exists(const std::string&) override
        {
            return false;
        }

        bool create_directories(const std::string&) override
        {
            return true;
        }
    };

    class FakeCrypto : public raggedy::platform::ICrypto
    {
    public:
        std::string hash = "expected-hash";

        std::string sha256_hex(const std::vector<std::byte>&) override
        {
            return hash;
        }
        std::string sha512_hex(const std::vector<std::byte>&) override
        {
            return std::string(128, 'a');
        }
    };

    class FakeRunner : public raggedy::platform::IProcessRunner
    {
    public:
        int code = 0;
        std::vector<std::string> arguments;
        std::string output = "game output";

        int run(const std::vector<std::string>& args, std::string& out) override
        {
            arguments = args;
            out = output;
            return code;
        }
    };

    class FakeSequenceHttp : public raggedy::platform::IHttpClient
    {
    public:
        std::vector<raggedy::platform::HttpResponse> responses;
        std::vector<raggedy::platform::HttpRequest> requests;
        std::size_t index = 0;

        raggedy::platform::HttpResponse send(const raggedy::platform::HttpRequest& request) override
        {
            requests.push_back(request);
            if (index >= responses.size())
            {
                return {500, {}, "missing response"};
            }
            return responses[index++];
        }
    };

    class FakeClock : public raggedy::platform::IClock
    {
    public:
        std::chrono::steady_clock::time_point value = std::chrono::steady_clock::now();

        std::chrono::steady_clock::time_point now() override
        {
            return value;
        }
    };

    class FakeLogger : public raggedy::platform::ILogger
    {
    public:
        std::vector<std::string> messages;

        void log(std::string_view message) override
        {
            messages.emplace_back(message);
        }
    };
}

int main()
{
    raggedy::core::JsonValue parsed;
    assert(raggedy::core::parse_json(R"({"a":[1,true,"x"],"b":null})", parsed));
    assert(parsed.get("a") != nullptr);
    assert(parsed.get("a")->at(0).as_number() == 1.0);
    assert(parsed.get("a")->at(1).as_bool() == true);
    assert(parsed.get("a")->at(2).as_string() == "x");
    assert(parsed.get("b")->type == raggedy::core::JsonType::null_value);
    const std::string json_text = raggedy::core::write_json(parsed);
    raggedy::core::JsonValue reparsed;
    assert(raggedy::core::parse_json(json_text, reparsed));
    assert(reparsed.get("a")->size() == 3);

    auto settings = raggedy::storage::default_settings();
    assert(settings.microsoft_client_id == raggedy::storage::default_microsoft_client_id);
    settings.selected_profile_id = "simply-legacy";
    settings.microsoft_client_id = "65f4d123-aaaa-bbbb-cccc-3333cccc4444";
    settings.process_bridge_url = "http://127.0.0.1:4137/launch";
    settings.telemetry_enabled = true;
    settings.ui_fps_cap = 45;
    assert(raggedy::storage::valid_settings(settings));
    const auto reloaded_settings = raggedy::storage::settings_from_json(raggedy::storage::settings_to_json(settings));
    assert(reloaded_settings.selected_profile_id == "simply-legacy");
    assert(reloaded_settings.microsoft_client_id == settings.microsoft_client_id);
    assert(reloaded_settings.process_bridge_url == settings.process_bridge_url);
    assert(reloaded_settings.telemetry_enabled);
    assert(reloaded_settings.ui_fps_cap == 45);
    settings.ui_fps_cap = 15;
    assert(!raggedy::storage::valid_settings(settings));
    settings.ui_fps_cap = 45;
    settings.microsoft_client_id = "not a client id";
    assert(!raggedy::storage::valid_settings(settings));
    settings.microsoft_client_id = "65f4d123-aaaa-bbbb-cccc-3333cccc4444";
    settings.process_bridge_url = "http://example.invalid/launch";
    assert(!raggedy::storage::valid_settings(settings));

    auto profiles = raggedy::storage::default_profile_store();
    assert(raggedy::storage::valid_profile_store(profiles));
    assert(raggedy::storage::set_active_profile(profiles, "re-console"));
    assert(profiles.active_profile_id == "re-console");
    assert(raggedy::storage::find_profile(profiles, "re-console") != nullptr);
    assert(raggedy::storage::remove_profile(profiles, "re-console"));
    assert(profiles.active_profile_id.empty());
    const auto reloaded_profiles = raggedy::storage::profile_store_from_json(raggedy::storage::profile_store_to_json(raggedy::storage::default_profile_store()));
    assert(raggedy::storage::valid_profile_store(reloaded_profiles));
    assert(reloaded_profiles.profiles.size() == 2);

    const auto catalog = raggedy::catalog::make_built_in_catalog();
    assert(catalog.valid());
    assert(catalog.entries_for("simply-legacy", true).size() == 3);
    assert(catalog.entries_for("re-console", true).size() == 13);
    assert(catalog.find("sl-26-3") != nullptr);
    assert(catalog.find("rc-1-20-1")->java_major == 17);

    FakeHttp http;
    http.body = bytes_from("payload");
    FakeFiles files;
    FakeCrypto crypto;
    raggedy::download::DownloadQueue queue(http, files, crypto);
    queue.enqueue({"https://example.invalid/file", "file.txt", "expected-hash"});
    assert(queue.run_one());
    assert(queue.tasks().size() == 1);
    assert(queue.tasks()[0].status == raggedy::download::DownloadStatus::complete);
    assert(files.written_bytes == bytes_from("payload"));
    assert(http.last_method == "GET");
    queue.enqueue({"https://example.invalid/bad", "bad.txt", "wrong-hash"});
    assert(!queue.run_one());
    assert(queue.tasks()[1].status == raggedy::download::DownloadStatus::failed);
    queue.enqueue({"https://example.invalid/pack", "pack.mrpack", "", std::string(128, 'A')});
    assert(queue.run_one());
    queue.enqueue({"https://example.invalid/badpack", "bad.mrpack", "", std::string(128, 'b')});
    assert(!queue.run_one());
    assert(queue.tasks().back().status == raggedy::download::DownloadStatus::failed);

    raggedy::runtime::PlanInput plan_input;
    plan_input.java_executable = "java";
    plan_input.class_path = {"game.jar", "loader.jar"};
    plan_input.jvm_args = {"-Xmx2G"};
    plan_input.main_class = "net.example.Main";
    plan_input.game_args = {"--version", "26.3"};
    plan_input.native_directory = "natives";
    raggedy::core::LaunchPlan plan;
    std::string error;
    assert(raggedy::runtime::build_launch_plan(plan_input, plan, error));
    assert(plan.arguments.front() == "java");
    assert(plan.arguments[1] == "-Xmx2G");
    assert(plan.arguments[2] == "-Djava.library.path=natives");
    assert(plan.arguments[3] == "-cp");
    assert(plan.arguments.back() == "26.3");

    FakeRunner runner;
    raggedy::runtime::GameSession game(runner);
    raggedy::runtime::SessionRequest request;
    request.plan = plan;
    assert(!game.start(request, error));
    assert(game.state() == raggedy::runtime::SessionState::failed);
    request.authenticated = true;
    request.entitlement_verified = true;
    assert(game.start(request, error));
    assert(game.state() == raggedy::runtime::SessionState::exited);
    assert(runner.arguments == plan.arguments);
    assert(game.output() == "game output");

    const raggedy::mods::ModPlan mod_plan = raggedy::mods::build_managed_mod_plan(
        "simply-legacy", "26.3", "Fabric",
        {
            {"mod-one", "1.0", raggedy::mods::ModSource::modrinth, false},
            {"mod-two", "2.0", raggedy::mods::ModSource::curseforge, false}
        });
    assert(mod_plan.valid);
    assert(mod_plan.steps.size() == 2);
    assert(mod_plan.steps[0].action == "download");
    assert(mod_plan.steps[1].action == "needs-user-key");
    assert(raggedy::mods::source_name(raggedy::mods::ModSource::modrinth) == "Modrinth");

    raggedy::controller::NavigationState nav;
    auto moved = raggedy::controller::apply_input(nav, raggedy::controller::InputAction::right, false, 2, 5);
    assert(moved.changed && moved.state.pack_index == 1);
    moved = raggedy::controller::apply_input(moved.state, raggedy::controller::InputAction::down, false, 2, 5);
    assert(moved.state.region == raggedy::controller::FocusRegion::version_rows);
    moved = raggedy::controller::apply_input(moved.state, raggedy::controller::InputAction::down, true, 2, 5);
    assert(moved.state.row_index == 1);
    moved = raggedy::controller::apply_input(moved.state, raggedy::controller::InputAction::confirm, false, 2, 5);
    assert(moved.confirm);
    moved = raggedy::controller::apply_input(moved.state, raggedy::controller::InputAction::back, false, 2, 5);
    assert(moved.go_back && moved.state.region == raggedy::controller::FocusRegion::pack_tabs);
    assert(raggedy::controller::repeat_delay().count() == 300);
    assert(raggedy::controller::repeat_interval().count() == 100);

    const auto menu = raggedy::ui::make_main_menu_model(false, false, false);
    assert(menu.actions.front() == L"Sign in");
    const auto version_model = raggedy::ui::make_version_screen_model(
        catalog.entries_for("simply-legacy", true), "sl-26-3", 0, 0, true);
    assert(version_model.packs.front() == L"Simply Legacy");
    assert(!version_model.versions.empty());
    assert(version_model.status.find(L"Downloads") != std::wstring::npos);
    const auto credits_model = raggedy::ui::make_credits_screen_model();
    assert(!credits_model.lines.empty());

    const std::string redacted = raggedy::diagnostics::redact_message(
        "token=secret-12345 mail test@example.com host 192.168.1.4 code ABCD-1234");
    assert(redacted.find("secret-12345") == std::string::npos);
    assert(redacted.find("test@example.com") == std::string::npos);
    assert(redacted.find("192.168.1.4") == std::string::npos);
    assert(redacted.find("ABCD-1234") == std::string::npos);
    auto report = raggedy::diagnostics::make_report("build-7", true, {{"info", redacted}});
    assert(raggedy::diagnostics::safe_to_send(report));
    report.telemetry_opt_in = false;
    assert(!raggedy::diagnostics::safe_to_send(report));

    assert(raggedy::remote::valid_pin("123456"));
    assert(!raggedy::remote::valid_pin("abc123"));
    const auto now = std::chrono::steady_clock::now();
    const auto remote = raggedy::remote::create_session("123456", 8080, now);
    assert(remote.active);
    assert(raggedy::remote::session_active(remote, now, std::chrono::minutes{15}));
    assert(!raggedy::remote::session_active(remote, now + std::chrono::minutes{20}, std::chrono::minutes{15}));
    assert(raggedy::remote::allowed_lan_host("192.168.1.5"));
    assert(raggedy::remote::allowed_lan_host("xbox.local"));
    assert(!raggedy::remote::allowed_lan_host("8.8.8.8"));
    assert(raggedy::remote::allowed_operation(remote, raggedy::remote::RemoteOperationType::read_file, now));

    FakeSequenceHttp auth_http;
    auth_http.responses = {
        {200, bytes_from(R"({"device_code":"device","user_code":"abcd1234","verification_uri":"https://example.invalid/device","expires_in":600,"interval":1})"), {}},
        {400, bytes_from(R"({"error":"authorization_pending"})"), {}},
        {200, bytes_from(R"({"access_token":"ms-access","refresh_token":"ms-refresh"})"), {}},
        {200, bytes_from(R"({"Token":"xbl-token","DisplayClaims":{"xui":[{"uhs":"user-hash"}]}})"), {}},
        {200, bytes_from(R"({"Token":"xsts-token","DisplayClaims":{"xui":[{"xuid":"xuid-one"}]}})"), {}},
        {200, bytes_from(R"({"access_token":"mc-access"})"), {}},
        {200, bytes_from(R"({"items":[{"name":"game_minecraft"}]})"), {}},
        {200, bytes_from(R"({"id":"profile-id","name":"TestPlayer"})"), {}}
    };
    FakeClock auth_clock;
    raggedy::auth::DeviceCodeFlow flow;
    std::string auth_error;
    const raggedy::auth::AuthConfig default_auth;
    assert(default_auth.tenant == "consumers");
    const raggedy::auth::AuthConfig auth_config{"client-id", "common", "XboxLive.signin openid profile offline_access"};
    assert(raggedy::auth::request_device_code(auth_http, auth_clock, auth_config, flow, auth_error));
    assert(flow.session.stage == raggedy::auth::Stage::waiting);
    assert(flow.session.challenge.user_code == "abcd1234");
    auth_clock.value += std::chrono::seconds{2};
    assert(raggedy::auth::poll_device_code(auth_http, auth_clock, flow, auth_error) == raggedy::auth::PollResult::pending);
    auth_clock.value += std::chrono::seconds{2};
    assert(raggedy::auth::poll_device_code(auth_http, auth_clock, flow, auth_error) == raggedy::auth::PollResult::success);
    assert(flow.session.stage == raggedy::auth::Stage::verifying);
    assert(raggedy::auth::verify_entitlement(auth_http, flow, auth_error));
    assert(raggedy::auth::can_launch(flow));
    assert(flow.tokens.account_id == "profile-id");
    assert(flow.tokens.display_name == "TestPlayer");
    assert(flow.tokens.xuid == "xuid-one");
    assert(flow.session.detail.empty());
    assert(auth_http.requests[0].method == "POST");
    raggedy::core::JsonValue xbox_request;
    const auto& xbox_body = auth_http.requests[3].body;
    assert(raggedy::core::parse_json(std::string(reinterpret_cast<const char*>(xbox_body.data()), xbox_body.size()), xbox_request));
    assert(xbox_request.get("Properties")->get("AuthMethod")->string == "RPS");
    assert(xbox_request.get("Properties")->get("RpsTicket")->string == "d=ms-access");
    raggedy::core::JsonValue xsts_request;
    const auto& xsts_body = auth_http.requests[4].body;
    assert(raggedy::core::parse_json(std::string(reinterpret_cast<const char*>(xsts_body.data()), xsts_body.size()), xsts_request));
    assert(xsts_request.get("Properties")->get("SandboxId")->string == "RETAIL");
    assert(xsts_request.get("Properties")->get("UserTokens")->at(0).string == "xbl-token");
    assert(auth_http.requests[6].headers.at("Authorization") == "Bearer mc-access");
    raggedy::auth::sign_out(flow);
    assert(!raggedy::auth::can_launch(flow));
    assert(flow.session.stage == raggedy::auth::Stage::cancelled);
    assert(flow.tokens.minecraft_access_token.empty());

    FakeSequenceHttp bedrock_only_http;
    bedrock_only_http.responses = {
        {200, bytes_from(R"({"Token":"xbl-token","DisplayClaims":{"xui":[{"uhs":"user-hash"}]}})"), {}},
        {200, bytes_from(R"({"Token":"xsts-token","DisplayClaims":{"xui":[{"xuid":"xuid-one"}]}})"), {}},
        {200, bytes_from(R"({"access_token":"mc-access"})"), {}},
        {200, bytes_from(R"({"items":[{"name":"game_minecraft_bedrock"}]})"), {}}
    };
    raggedy::auth::DeviceCodeFlow bedrock_only_flow;
    bedrock_only_flow.tokens.microsoft_access_token = "ms-access";
    bedrock_only_flow.session.stage = raggedy::auth::Stage::verifying;
    assert(!raggedy::auth::verify_entitlement(bedrock_only_http, bedrock_only_flow, auth_error));
    assert(!raggedy::auth::can_launch(bedrock_only_flow));

    FakeSequenceHttp denied_http;
    denied_http.responses = {
        {200, bytes_from(R"({"device_code":"device","user_code":"abcd1234","verification_uri":"https://example.invalid/device","expires_in":600,"interval":1})"), {}},
        {400, bytes_from(R"({"error":"authorization_declined"})"), {}}
    };
    FakeClock denied_clock;
    raggedy::auth::DeviceCodeFlow denied_flow;
    assert(raggedy::auth::request_device_code(denied_http, denied_clock, auth_config, denied_flow, auth_error));
    denied_clock.value += std::chrono::seconds{2};
    assert(raggedy::auth::poll_device_code(denied_http, denied_clock, denied_flow, auth_error) == raggedy::auth::PollResult::denied);
    assert(denied_flow.session.stage == raggedy::auth::Stage::failed);
    assert(auth_error.find("declined") != std::string::npos);

    raggedy::core::JsonValue versions;
    const std::string release_json = R"([{"id":"v1","version_number":"release-1","version_type":"release","game_versions":["26.3"],"loaders":["fabric"],"files":[{"primary":true,"url":"https://cdn.modrinth.com/example.mrpack","filename":"example.mrpack","hashes":{"sha512":")" + std::string(128, 'a') + R"("}}]}])";
    assert(raggedy::core::parse_json(release_json, versions));
    raggedy::mods::ModrinthPackRelease release;
    std::string release_error;
    assert(raggedy::mods::select_modrinth_pack_release(versions, "26.3", "fabric", release, release_error));
    assert(release.id == "v1" && release.sha512 == std::string(128, 'a'));
    versions.array[0].object["files"].array[0].object["primary"] = raggedy::core::JsonValue::from_bool(false);
    assert(raggedy::mods::select_modrinth_pack_release(versions, "26.3", "fabric", release, release_error));
    assert(!raggedy::mods::select_modrinth_pack_release(versions, "26.2", "fabric", release, release_error));
    assert(release.id.empty());
    assert(!raggedy::mods::select_modrinth_pack_release(versions, "26.3", "quilt", release, release_error));

    assert(raggedy::mods::valid_mrpack_path("mods/Some Mod (1).jar"));
    assert(!raggedy::mods::valid_mrpack_path("mods/../escape.jar"));
    assert(!raggedy::mods::valid_mrpack_path("mods/CON.txt"));
    raggedy::core::JsonValue pack_index;
    const std::string mrpack_test_json = R"({"formatVersion":1,"game":"minecraft","name":"Test","versionId":"v1","dependencies":{"minecraft":"26.3","fabric-loader":"0.20.1"},"files":[{"path":"mods/Some Mod (1).jar","hashes":{"sha1":")" + std::string(40, 'a') + R"(","sha512":")" + std::string(128, 'b') + R"("},"downloads":["https://cdn.modrinth.com/mod.jar"]}]})";
    assert(raggedy::core::parse_json(mrpack_test_json, pack_index));
    raggedy::mods::MrpackIndex parsed_pack;
    std::string mrpack_test_error;
    assert(raggedy::mods::parse_mrpack_index(pack_index, parsed_pack, mrpack_test_error));
    assert(parsed_pack.client_files.size() == 1 && parsed_pack.fabric_loader_version == "0.20.1");
    std::vector<raggedy::download::DownloadRequest> pack_downloads;
    assert(raggedy::mods::make_mrpack_downloads(parsed_pack, "profiles/simply-legacy/game", false, pack_downloads, mrpack_test_error));
    assert(pack_downloads.size() == 1 && pack_downloads[0].destination == "profiles/simply-legacy/game/mods/Some Mod (1).jar");
    assert(pack_downloads[0].expected_sha512 == std::string(128, 'b'));
    assert(!raggedy::mods::make_mrpack_downloads(parsed_pack, "../escape", false, pack_downloads, mrpack_test_error));
    assert(pack_downloads.empty());
    pack_index.object["files"].array[0].object["path"] = raggedy::core::JsonValue::from_string("../escape");
    assert(!raggedy::mods::parse_mrpack_index(pack_index, parsed_pack, mrpack_test_error));
    assert(parsed_pack.client_files.empty());

    FakeSequenceHttp launcher_http;
    launcher_http.responses = {
        {200, bytes_from(R"({"device_code":"device","user_code":"abcd1234","verification_uri":"https://example.invalid/device","expires_in":600,"interval":1})"), {}},
        {200, bytes_from(R"({"access_token":"ms-access","refresh_token":"ms-refresh"})"), {}},
        {200, bytes_from(R"({"Token":"xbl-token","DisplayClaims":{"xui":[{"uhs":"user-hash"}]}})"), {}},
        {200, bytes_from(R"({"Token":"xsts-token","DisplayClaims":{"xui":[{"xuid":"xuid-one"}]}})"), {}},
        {200, bytes_from(R"({"access_token":"mc-access"})"), {}},
        {200, bytes_from(R"({"items":[{"name":"game_minecraft"}]})"), {}},
        {200, bytes_from(R"({"id":"profile-id","name":"TestPlayer"})"), {}},
        {200, bytes_from("payload"), {}}
    };
    FakeFiles launcher_files;
    launcher_files.texts["state/manifests/sl-26-3.json"] = R"({"id":"sl-26-3","java_executable":"java","class_path":["game.jar"],"jvm_args":["-Xmx2G"],"main_class":"net.minecraft.client.main.Main","game_args":["--version","26.3","--username","${auth_player_name}","--uuid","${auth_uuid}","--accessToken","${auth_access_token}"],"native_directory":"natives","required_directories":["versions/sl-26-3"],"downloads":[{"url":"https://example.invalid/game.jar","destination":"versions/sl-26-3/game.jar","expected_sha256":"0000000000000000000000000000000000000000000000000000000000000000"}]})";
    raggedy::core::JsonValue unsafe_manifest;
    raggedy::app::TargetManifest target_manifest;
    std::string manifest_error;
    assert(raggedy::core::parse_json(R"({"id":"sl-26-3","java_executable":"java","class_path":["game.jar"],"main_class":"Main","required_directories":["../escape"],"downloads":[]})", unsafe_manifest));
    assert(!raggedy::app::manifest_from_json(unsafe_manifest, target_manifest, manifest_error));
    assert(raggedy::core::parse_json(R"({"id":"sl-26-3","java_executable":"java","class_path":["game.jar"],"main_class":"Main","downloads":[{"url":"https://example.invalid/a","destination":"../escape","expected_sha256":"0000000000000000000000000000000000000000000000000000000000000000"}]})", unsafe_manifest));
    assert(!raggedy::app::manifest_from_json(unsafe_manifest, target_manifest, manifest_error));
    FakeCrypto launcher_crypto;
    launcher_crypto.hash = "0000000000000000000000000000000000000000000000000000000000000000";
    FakeRunner launcher_runner;
    FakeClock launcher_clock;
    FakeLogger logger;
    raggedy::app::Launcher launcher(launcher_http, launcher_files, launcher_crypto, launcher_runner, launcher_clock, logger);
    assert(launcher.set_state_root("state"));
    launcher.settings().microsoft_client_id = "client-id";
    assert(launcher.begin_sign_in(auth_error));
    launcher_clock.value += std::chrono::seconds{2};
    assert(launcher.poll_sign_in(auth_error) == raggedy::auth::PollResult::success);
    assert(launcher.play(raggedy::storage::default_profile_store(), catalog, "sl-26-3", auth_error));
    assert(launcher_runner.arguments.front() == "java");
    assert(std::find(launcher_runner.arguments.begin(), launcher_runner.arguments.end(), "TestPlayer") != launcher_runner.arguments.end());
    assert(std::find(launcher_runner.arguments.begin(), launcher_runner.arguments.end(), "profile-id") != launcher_runner.arguments.end());
    assert(std::find(launcher_runner.arguments.begin(), launcher_runner.arguments.end(), "mc-access") != launcher_runner.arguments.end());
    assert(launcher.session_state() == raggedy::runtime::SessionState::exited);
    assert(launcher_files.written_bytes == bytes_from("payload"));
    assert(launcher.downloads().tasks().size() == 1);
    assert(launcher.downloads().tasks().front().status == raggedy::download::DownloadStatus::complete);
    for (const std::string& message : logger.messages)
    {
        assert(message.find("ms-access") == std::string::npos);
        assert(message.find("mc-access") == std::string::npos);
    }

    raggedy::graphics::WindowConfig window;
    window.width = 1920;
    window.height = 1080;
    window.mode = raggedy::graphics::WindowMode::fullscreen;
    raggedy::graphics::ContextConfig context;
    context.source = raggedy::graphics::ApiFamily::opengl;
    context.target = raggedy::graphics::ApiFamily::direct3d12;
    context.major = 4;
    context.minor = 5;
    context.extensions = {"GL_TEST_extension"};
    raggedy::graphics::ResourcePaths paths;
    raggedy::graphics::GraphicsLayerPlan graphics_plan;
    std::string graphics_error;
    assert(raggedy::graphics::build_graphics_layer_plan(window, context, paths, graphics_plan, graphics_error));
    assert(graphics_plan.translation.size() == 8);
    assert(graphics_plan.validation_steps.size() == 6);
    const auto graphics_report = raggedy::graphics::graphics_layer_report(graphics_plan);
    assert(graphics_report.back() == "Native backend validation is still required.");

    raggedy::graphics::CapabilitySet capabilities;
    capabilities.max_texture_size = 8192;
    capabilities.max_render_target_size = 8192;
    capabilities.can_present = true;
    capabilities.extensions = {"GL_TEST_extension"};
    assert(raggedy::graphics::valid_capabilities(capabilities, context, graphics_error));
    capabilities.extensions.clear();
    assert(!raggedy::graphics::valid_capabilities(capabilities, context, graphics_error));
    assert(raggedy::graphics::unsupported_extensions(context, capabilities).size() == 1);

    window.width = 100;
    assert(!raggedy::graphics::build_graphics_layer_plan(window, context, paths, graphics_plan, graphics_error));
    window.width = 1920;
    paths.root = "../escape";
    assert(!raggedy::graphics::build_graphics_layer_plan(window, context, paths, graphics_plan, graphics_error));
    paths.root = "state/graphics";
    context.source = raggedy::graphics::ApiFamily::direct3d12;
    assert(!raggedy::graphics::build_graphics_layer_plan(window, context, paths, graphics_plan, graphics_error));
    context.source = raggedy::graphics::ApiFamily::opengl;
    context.extensions.push_back("GL_TEST_extension");
    assert(!raggedy::graphics::valid_context_config(context, graphics_error));

    const std::string mod_hash = "1111111111111111111111111111111111111111111111111111111111111111";
    const std::string mod_json = R"({"hits":[{"id":"mod-one","name":"<Example> Mod","summary":"A test mod","icon_url":"https://example.invalid/icon.png","file_name":"mod-one.jar","version_id":"1.0","game_version":"1.21","loader":"fabric","download_url":"https://example.invalid/mod.jar","sha256":")" + mod_hash + R"(","optional":false,"manual_download":false},{"id":"unsafe","name":"Unsafe","file_name":"../escape.jar","version_id":"1.0","game_version":"1.21","loader":"fabric"}]})";
    raggedy::core::JsonValue mod_payload;
    std::string mod_error;
    assert(raggedy::core::parse_json(mod_json, mod_payload));
    const auto mod_results = raggedy::mods::parse_source_results(mod_payload, mod_error);
    assert(mod_results.size() == 1);
    assert(mod_results.front().name.find("Example") != std::string::npos);
    assert(raggedy::mods::filter_results(mod_results, "1.21", "fabric").size() == 1);
    assert(raggedy::mods::filter_results(mod_results, "1.21", "forge").empty());
    assert(raggedy::mods::result_labels(mod_results).front().find(L"fabric") != std::wstring::npos);
    assert(raggedy::mods::to_selections(mod_results).front().source == raggedy::mods::ModSource::modrinth);
    raggedy::mods::ModResult unsafe_result;
    unsafe_result.id = "unsafe";
    unsafe_result.name = "Unsafe";
    unsafe_result.version_id = "1";
    unsafe_result.file_name = "../escape.jar";
    assert(!raggedy::mods::valid_result(unsafe_result, mod_error));

    const std::string pack_hash = "2222222222222222222222222222222222222222222222222222222222222222";
    const std::string pack_json = R"({"name":"Test Pack","version_id":"1","summary":"A test pack","files":[{"path":"mods/mod-one.jar","url":"https://example.invalid/mod.jar","sha256":")" + pack_hash + R"(","size":12,"optional":false},{"path":"config/settings.txt","url":"https://example.invalid/settings.txt","sha256":")" + mod_hash + R"(","size":3,"optional":true}]})";
    raggedy::mods::ModPack mod_pack;
    std::string pack_error;
    assert(raggedy::mods::parse_mod_pack(pack_json, mod_pack, pack_error));
    assert(mod_pack.files.size() == 2);
    assert(raggedy::mods::valid_mod_pack(mod_pack, pack_error));
    assert(raggedy::mods::mod_pack_paths(mod_pack).size() == 2);
    assert(raggedy::mods::required_mod_pack_files(mod_pack).size() == 1);
    const std::string pack_text = raggedy::mods::write_mod_pack(mod_pack);
    raggedy::mods::ModPack roundtrip_pack;
    assert(raggedy::mods::parse_mod_pack(pack_text, roundtrip_pack, pack_error));
    assert(roundtrip_pack.name == "Test Pack");
    mod_pack.files.front().path = "../escape.jar";
    assert(!raggedy::mods::valid_mod_pack(mod_pack, pack_error));

    const auto current_options = raggedy::performance::parse_options("maxFps:30\nrenderDistance:4\nvsync:true\n");
    assert(current_options.size() == 3);
    const auto kept_plan = raggedy::performance::apply_performance_options(current_options, "balanced", false);
    assert(kept_plan.valid);
    const auto kept_max_fps = std::find_if(kept_plan.entries.begin(), kept_plan.entries.end(), [](const auto& entry)
    {
        return entry.key == "maxFps";
    });
    assert(kept_max_fps != kept_plan.entries.end() && kept_max_fps->value == "30");

    const auto overwrite_plan = raggedy::performance::apply_performance_options(current_options, "balanced", true);
    assert(overwrite_plan.valid);
    const auto overwritten_max_fps = std::find_if(overwrite_plan.entries.begin(), overwrite_plan.entries.end(), [](const auto& entry)
    {
        return entry.key == "maxFps";
    });
    assert(overwritten_max_fps != overwrite_plan.entries.end() && overwritten_max_fps->value == "120");
    assert(overwritten_max_fps->owner == raggedy::performance::feature_owner());
    assert(raggedy::performance::render_options(overwrite_plan.entries).find("maxFps:120") != std::string::npos);

    std::vector<raggedy::performance::OptionEntry> foreign_options;
    foreign_options.push_back({"maxFps", "30", "other"});
    assert(!raggedy::performance::apply_performance_options(foreign_options, "balanced", true).valid);
    assert(!raggedy::performance::apply_performance_options(current_options, "unknown", true).valid);

    const std::vector<raggedy::performance::ManagedFile> managed_files{
        {"options.txt", std::string{raggedy::performance::feature_owner()}},
        {"shaders/owned.txt", std::string{raggedy::performance::feature_owner()}},
        {"foreign.txt", "other"}
    };
    std::vector<std::string> restore_paths;
    std::string performance_error;
    assert(raggedy::performance::restore_defaults(managed_files, raggedy::performance::feature_owner(), restore_paths, performance_error));
    assert(restore_paths.size() == 2);
    std::vector<raggedy::performance::ManagedFile> unsafe_files = managed_files;
    unsafe_files.push_back({"../escape.txt", std::string{raggedy::performance::feature_owner()}});
    assert(!raggedy::performance::restore_defaults(unsafe_files, raggedy::performance::feature_owner(), restore_paths, performance_error));

    return 0;
}
