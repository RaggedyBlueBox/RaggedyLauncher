#include "pch.h"
#include "App.xaml.h"
#include "MainPage.xaml.h"

#if __has_include("Generated Files/MainPage.g.cpp")
#include "Generated Files/MainPage.g.cpp"
#elif __has_include("MainPage.g.cpp")
#include "MainPage.g.cpp"
#endif

#include "raggedy/storage/profile_store.hpp"
#include "raggedy/ui/device_code_view.hpp"
#include "raggedy/ui/screen_models.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

using namespace winrt;
using namespace Windows::ApplicationModel::DataTransfer;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media::Imaging;

namespace winrt::RaggedyLauncher::implementation
{
    namespace
    {
        std::wstring widen(std::string_view text)
        {
            return std::wstring{text.begin(), text.end()};
        }

        winrt::hstring to_hstring(std::string_view text)
        {
            return winrt::hstring{widen(text)};
        }

        winrt::hstring to_hstring(const std::wstring& text)
        {
            return winrt::hstring{text};
        }

        winrt::hstring to_hstring(const std::string& text)
        {
            return winrt::hstring{widen(text)};
        }


    }

    MainPage::MainPage()
    {
        try
        {
            InitializeComponent();
        }
        catch (winrt::hresult_error const& error)
        {
            TextBlock message;
            message.Text(hstring{L"Launcher interface could not load: "} + error.message());
            message.TextWrapping(TextWrapping::Wrap);
            message.Margin(Thickness{48, 48, 48, 48});
            Content(message);
            return;
        }
        launcher_ = App::launcher();
        if (launcher_ != nullptr)
        {
            settings_ = launcher_->settings();
            profiles_ = launcher_->profiles();
        }
        catalog_ = raggedy::catalog::make_built_in_catalog();

        poll_timer_.Interval(std::chrono::seconds{1});
        poll_timer_.Tick([this](auto const&, auto const&)
        {
            if (launcher_ == nullptr || auth_busy_)
            {
                return;
            }

            const auto stage = launcher_->auth_flow().session.stage;
            if (stage != raggedy::auth::Stage::waiting && stage != raggedy::auth::Stage::verifying)
            {
                return;
            }

            PollSignInAsync();
        });
        poll_timer_.Start();

        CopyButton().Click([this](auto const&, auto const&)
        {
            DataPackage package;
            package.SetText(to_hstring(raggedy::auth::format_user_code(launcher_->auth_flow().session.challenge.user_code)));
            Clipboard::SetContent(package);
            StatusText().Text(L"Code copied.");
        });

        RetryButton().Click([this](auto const&, auto const&)
        {
            BeginSignInAsync();
        });

        Loaded([this](auto const&, auto const&)
        {
            if (launcher_ && !launcher_->settings().microsoft_client_id.empty() &&
                launcher_->auth_flow().session.stage == raggedy::auth::Stage::idle)
            {
                BeginSignInAsync();
            }
        });

        SaveClientIdButton().Click([this](auto const&, auto const&)
        {
            SaveClientIdAsync();
        });

        BackButton().Click([this](auto const&, auto const&)
        {
            std::string error;
            if (launcher_ != nullptr)
            {
                launcher_->sign_out(error);
            }
            Refresh();
        });

        MenuList().SelectionChanged([this](auto const&, auto const& args)
        {
            if (args.AddedItems().Size() == 0)
            {
                return;
            }

            const auto item = unbox_value<hstring>(args.AddedItems().First().Current());
            if (item == hstring{L"Versions"})
            {
                mode_ = PageMode::versions;
                RefreshShell();
                return;
            }
            if (item == hstring{L"Play"})
            {
                StartPlay();
                return;
            }
            if (item == hstring{L"Sign out"})
            {
                std::string error;
                if (launcher_ != nullptr)
                {
                    launcher_->sign_out(error);
                }
                Refresh();
                return;
            }
            ContentStatusText().Text(hstring{L"Selected: "} + item);
        });

        PackList().SelectionChanged([this](auto const&, auto const& args)
        {
            if (updating_packs_ || args.AddedItems().Size() == 0) return;
            const auto item = unbox_value<hstring>(args.AddedItems().First().Current());
            selected_pack_id_ = item == L"Re-Console" ? "re-console" : "simply-legacy";
            selected_target_id_.clear();
            auto& store = launcher_->profiles();
            for (const auto& profile : store.profiles)
            {
                if (profile.pack_id == selected_pack_id_)
                {
                    store.active_profile_id = profile.id;
                    selected_target_id_ = profile.target_id;
                    std::string error;
                    if (!launcher_->save_profiles(error)) ContentStatusText().Text(to_hstring(error));
                    break;
                }
            }
            profiles_ = store;
            PopulateVersions();
        });

        VersionList().SelectionChanged([this](auto const&, auto const& args)
        {
            if (args.AddedItems().Size() == 0)
            {
                return;
            }
            SelectVersionItem(unbox_value<hstring>(args.AddedItems().First().Current()));
        });

        MenuButton().Click([this](auto const&, auto const&)
        {
            mode_ = PageMode::menu;
            RefreshShell();
        });

        SignOutButton().Click([this](auto const&, auto const&)
        {
            std::string error;
            if (launcher_ != nullptr)
            {
                launcher_->sign_out(error);
            }
            Refresh();
        });

        PlayButton().Click([this](auto const&, auto const&)
        {
            StartPlay();
        });

        Refresh();
        if (SetupPanel().Visibility() == Visibility::Visible)
        {
            ClientIdInput().Focus(FocusState::Programmatic);
        }
        else if (RetryButton().Visibility() == Visibility::Visible)
        {
            RetryButton().Focus(FocusState::Programmatic);
        }
    }

    WriteableBitmap MainPage::MakeQrBitmap(raggedy::qr::Matrix const& matrix)
    {
        constexpr int quiet = 4;
        constexpr int scale = 6;
        const int side = (matrix.size + quiet * 2) * scale;
        WriteableBitmap bitmap(side, side);
        auto access = bitmap.PixelBuffer().as<IBufferByteAccess>();
        std::uint8_t* pixels = nullptr;
        check_hresult(access->Buffer(&pixels));
        for (int y = 0; y < side; ++y)
        {
            for (int x = 0; x < side; ++x)
            {
                const bool dark = matrix.dark(x / scale - quiet, y / scale - quiet);
                const std::uint8_t color = dark ? 0 : 255;
                const auto offset = static_cast<std::size_t>(y * side + x) * 4;
                pixels[offset] = color;
                pixels[offset + 1] = color;
                pixels[offset + 2] = color;
                pixels[offset + 3] = 255;
            }
        }
        bitmap.Invalidate();
        return bitmap;
    }

    winrt::fire_and_forget MainPage::SaveClientIdAsync()
    {
        auto lifetime = get_strong();
        if (!launcher_ || auth_busy_) co_return;
        auto settings = launcher_->settings();
        const auto old_id = settings.microsoft_client_id;
        settings.microsoft_client_id = winrt::to_string(ClientIdInput().Text());
        if (settings.microsoft_client_id.empty() || !raggedy::storage::valid_settings(settings))
        {
            SetupStatusText().Text(L"Enter a valid 36-character application ID.");
            co_return;
        }
        launcher_->settings() = settings;
        auth_busy_ = true;
        SaveClientIdButton().IsEnabled(false);
        auto dispatcher = Dispatcher();
        co_await winrt::resume_background();
        std::string error;
        const bool saved = launcher_->save_settings(error);
        co_await winrt::resume_foreground(dispatcher);
        auth_busy_ = false;
        SaveClientIdButton().IsEnabled(true);
        if (!saved)
        {
            launcher_->settings().microsoft_client_id = old_id;
            SetupStatusText().Text(to_hstring(error));
            co_return;
        }
        settings_ = launcher_->settings();
        Refresh();
        BeginSignInAsync();
    }

    winrt::fire_and_forget MainPage::BeginSignInAsync()
    {
        auto lifetime = get_strong();
        if (!launcher_ || auth_busy_) co_return;
        auth_busy_ = true;
        RetryButton().IsEnabled(false);
        BackButton().IsEnabled(false);
        StatusText().Text(L"Requesting a sign-in code...");
        auto dispatcher = Dispatcher();
        co_await winrt::resume_background();
        std::string error;
        const bool started = launcher_->begin_sign_in(error);
        co_await winrt::resume_foreground(dispatcher);
        auth_busy_ = false;
        if (started) poll_timer_.Start();
        Refresh();
    }

    winrt::fire_and_forget MainPage::PollSignInAsync()
    {
        auto lifetime = get_strong();
        if (!launcher_ || auth_busy_) co_return;
        auth_busy_ = true;
        BackButton().IsEnabled(false);
        auto dispatcher = Dispatcher();
        co_await winrt::resume_background();
        std::string error;
        const auto result = launcher_->poll_sign_in(error);
        co_await winrt::resume_foreground(dispatcher);
        auth_busy_ = false;
        if (result != raggedy::auth::PollResult::pending) poll_timer_.Stop();
        Refresh();
    }

    void MainPage::Refresh()
    {
        if (launcher_ == nullptr)
        {
            return;
        }

        const auto session = launcher_->auth_flow().session;
        const auto view = raggedy::ui::make_device_code_view(session);
        session_ = session;
        const bool authenticated = session.stage == raggedy::auth::Stage::signed_in && session.entitlement_verified;
        SignInPanel().Visibility(authenticated ? Visibility::Collapsed : Visibility::Visible);
        ShellPanel().Visibility(authenticated ? Visibility::Visible : Visibility::Collapsed);
        if (authenticated && mode_ == PageMode::sign_in)
        {
            mode_ = PageMode::menu;
            RefreshShell();
        }
        if (!authenticated) mode_ = PageMode::sign_in;
        const bool configured = !launcher_->settings().microsoft_client_id.empty();
        SetupPanel().Visibility(configured ? Visibility::Collapsed : Visibility::Visible);
        GuidePanel().Visibility(configured ? Visibility::Visible : Visibility::Collapsed);
        RetryButton().IsEnabled(configured && !auth_busy_);
        BackButton().IsEnabled(!auth_busy_);
        CodeText().Text(to_hstring(view.formatted_code));
        LinkText().Text(to_hstring(view.link_label));
        InstructionsText().Text(to_hstring(view.instructions));
        StatusText().Text(to_hstring(view.status));
        CodeCard().Visibility(view.show_copy ? Visibility::Visible : Visibility::Collapsed);
        bool qr_ready = false;
        if (view.show_qr)
        {
            const auto qr_key = session.challenge.verification_uri + "\n" + session.challenge.user_code;
            if (displayed_qr_uri_ != qr_key)
            {
                raggedy::qr::Matrix matrix;
                if (raggedy::qr::verification_qr(session.challenge.verification_uri, session.challenge.user_code, matrix))
                {
                    QrImage().Source(MakeQrBitmap(matrix));
                    displayed_qr_uri_ = qr_key;
                }
            }
            qr_ready = displayed_qr_uri_ == qr_key && !displayed_qr_uri_.empty();
        }
        else displayed_qr_uri_.clear();
        QrCard().Visibility(qr_ready ? Visibility::Visible : Visibility::Collapsed);
        CopyButton().Visibility(view.show_copy ? Visibility::Visible : Visibility::Collapsed);
        RetryButton().Visibility(view.show_retry ? Visibility::Visible : Visibility::Collapsed);
        BackButton().Visibility(view.show_back ? Visibility::Visible : Visibility::Collapsed);
        SignInProgress().IsActive(view.show_progress);
        SignInProgress().Visibility(view.show_progress ? Visibility::Visible : Visibility::Collapsed);
    }

    void MainPage::RefreshShell()
    {
        const auto menu = raggedy::ui::make_main_menu_model(true, true, catalog_.valid());
        MenuList().Items().Clear();
        for (const std::wstring& action : menu.actions)
        {
            MenuList().Items().Append(box_value(action));
        }
        MenuStatusText().Text(to_hstring(menu.status));

        const bool versions = mode_ == PageMode::versions;
        ContentTitleText().Text(versions ? L"Versions" : L"Main menu");
        MenuContentPanel().Visibility(versions ? Visibility::Collapsed : Visibility::Visible);
        VersionsContentPanel().Visibility(versions ? Visibility::Visible : Visibility::Collapsed);

        if (versions)
        {
            PopulateVersions();
        }
        else
        {
            ContentStatusText().Text(to_hstring(menu.status));
        }
    }

    void MainPage::PopulateVersions()
    {
        const std::string pack_id = selected_pack_id_;
        const raggedy::core::Profile* profile = raggedy::storage::find_profile(profiles_, profiles_.active_profile_id);
        if (selected_target_id_.empty() && profile != nullptr && !profile->target_id.empty() && profile->target_id.rfind(pack_id == "re-console" ? "rc-" : "sl-", 0) == 0)
        {
            selected_target_id_ = profile->target_id;
        }

        const auto entries = catalog_.entries_for(pack_id, true);
        const auto model = raggedy::ui::make_version_screen_model(entries, selected_target_id_, 0, 0, true);

        updating_packs_ = true;
        PackList().Items().Clear();
        VersionList().Items().Clear();
        version_options_.clear();

        PackList().Items().Append(box_value(hstring{L"Simply Legacy"}));
        PackList().Items().Append(box_value(hstring{L"Re-Console"}));
        PackList().SelectedIndex(selected_pack_id_ == "re-console" ? 1 : 0);
        updating_packs_ = false;

        for (const raggedy::catalog::Entry& entry : entries)
        {
            const std::wstring label = widen(entry.minecraft_version.empty() ? entry.id : entry.minecraft_version)
                + L" + " + widen(entry.loader);
            if (std::find_if(version_options_.begin(), version_options_.end(), [&label](const auto& option)
                {
                    return option.first == label;
                }) != version_options_.end())
            {
                continue;
            }
            version_options_.push_back({label, entry.id});
        }

        for (const std::wstring& version : model.versions)
        {
            VersionList().Items().Append(box_value(version));
        }

        for (const auto& option : version_options_)
        {
            if (option.second == selected_target_id_)
            {
                selected_target_id_ = option.second;
                break;
            }
        }

        ContentStatusText().Text(to_hstring(model.status));
    }

    void MainPage::SelectVersionItem(hstring const& item)
    {
        const std::wstring selected{item.c_str(), item.size()};
        for (const auto& option : version_options_)
        {
            if (option.first != selected)
            {
                continue;
            }

            selected_target_id_ = option.second;
            if (launcher_ != nullptr)
            {
                auto& store = launcher_->profiles();
                raggedy::core::Profile* profile = nullptr;
                for (auto& candidate : store.profiles)
                {
                    if (candidate.id == store.active_profile_id)
                    {
                        profile = &candidate;
                        break;
                    }
                }
                if (profile != nullptr)
                {
                    profile->target_id = selected_target_id_;
                }
                else if (!store.profiles.empty())
                {
                    store.active_profile_id = store.profiles.front().id;
                    store.profiles.front().target_id = selected_target_id_;
                }
                std::string error;
                if (!launcher_->save_profiles(error))
                {
                    ContentStatusText().Text(to_hstring(error));
                    return;
                }
                profiles_ = store;
            }
            ContentStatusText().Text(L"Selected " + item + L". Downloads start when you press Play.");
            return;
        }
    }

    void MainPage::StartPlay()
    {
        if (launcher_ == nullptr)
        {
            ContentStatusText().Text(L"Launcher services are not available.");
            return;
        }

        std::string error;
        const bool started = launcher_->play(launcher_->profiles(), catalog_, selected_target_id_, error);
        if (started)
        {
            ContentStatusText().Text(L"Game session finished.");
        }
        else
        {
            ContentStatusText().Text(L"Play failed: " + to_hstring(error));
        }
    }

    void MainPage::Update(raggedy::auth::DeviceCodeSession const& session)
    {
        session_ = session;
        Refresh();
    }
}
