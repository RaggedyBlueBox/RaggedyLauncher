#include "pch.h"
#include "App.xaml.h"

#if __has_include("Generated Files/App.g.cpp")
#include "Generated Files/App.g.cpp"
#elif __has_include("App.g.cpp")
#include "App.g.cpp"
#endif

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.UI.Xaml.Media.h>

using namespace winrt;
using namespace Windows::ApplicationModel;
using namespace Windows::ApplicationModel::Activation;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;

namespace winrt::RaggedyLauncher::implementation
{
    raggedy::app::Launcher* App::active_launcher_ = nullptr;

    App::App()
    {
        InitializeComponent();
        // Some C++/WinRT XAML build configurations generate an empty app
        // initializer. Ensure the page's app-level brushes exist in that case.
        const auto resources = Resources();
        const auto ensure_brush = [&resources](wchar_t const* name, uint8_t r, uint8_t g, uint8_t b)
        {
            auto key = box_value(name);
            if (!resources.HasKey(key))
            {
                resources.Insert(key, Windows::UI::Xaml::Media::SolidColorBrush{Windows::UI::Color{255, r, g, b}});
            }
        };
        ensure_brush(L"AppBackgroundBrush", 0x0B, 0x10, 0x20);
        ensure_brush(L"PanelBrush", 0x14, 0x1B, 0x36);
        ensure_brush(L"PanelAltBrush", 0x1B, 0x24, 0x44);
        ensure_brush(L"TextBrush", 0xF2, 0xF6, 0xFF);
        ensure_brush(L"MutedBrush", 0xA8, 0xB6, 0xD8);
        ensure_brush(L"AccentBlueBrush", 0x3E, 0x85, 0xFF);
        ensure_brush(L"AccentMintBrush", 0x4F, 0xE2, 0xC1);
        ensure_brush(L"FocusBrush", 0xFF, 0xCD, 0x52);
        ensure_brush(L"DangerBrush", 0xFF, 0x64, 0x64);
        launcher_ = std::make_unique<raggedy::app::Launcher>(http_, files_, crypto_, runner_, clock_, logger_);
        launcher_->set_state_root("state");
        active_launcher_ = launcher_.get();

        std::string error;
        launcher_->load_settings(error);
        runner_.set_bridge_url(launcher_->settings().process_bridge_url);
        launcher_->load_profiles(error);

        Suspending([this](auto const&, auto const&)
        {
            if (launcher_ != nullptr)
            {
                launcher_->cancel();
            }
        });
    }

    raggedy::app::Launcher* App::launcher()
    {
        return active_launcher_;
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        auto root = Window::Current().Content().try_as<Frame>();
        if (root == nullptr)
        {
            root = Frame();
            Window::Current().Content(root);
        }

        if (!root.Navigate(winrt::xaml_typename<RaggedyLauncher::MainPage>()))
        {
            root.Navigate(winrt::xaml_typename<RaggedyLauncher::MainPage>());
        }

        Window::Current().Activate();
    }
}
