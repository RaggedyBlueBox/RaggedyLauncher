#include "pch.h"
#include "App.xaml.h"

#if __has_include("Generated Files/App.g.cpp")
#include "Generated Files/App.g.cpp"
#elif __has_include("App.g.cpp")
#include "App.g.cpp"
#endif

#include <winrt/Windows.ApplicationModel.h>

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
        launcher_ = std::make_unique<raggedy::app::Launcher>(http_, files_, crypto_, runner_, clock_, logger_);
        launcher_->set_state_root("state");
        active_launcher_ = launcher_.get();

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

        Window::Current().Activate();
        if (!initialization_started_)
        {
            initialization_started_ = true;
            InitializeAsync(root);
        }
    }

    winrt::fire_and_forget App::InitializeAsync(Frame root)
    {
        auto lifetime = get_strong();
        auto dispatcher = root.Dispatcher();
        co_await winrt::resume_background();
        std::string error;
        bool ready = launcher_->load_settings(error);
        if (ready)
        {
            runner_.set_bridge_url(launcher_->settings().process_bridge_url);
            ready = launcher_->load_profiles(error);
        }
        co_await winrt::resume_foreground(dispatcher);
        if (ready && root.Navigate(winrt::xaml_typename<RaggedyLauncher::MainPage>())) co_return;
        TextBlock message;
        message.Text(L"Launcher initialization failed. Check the saved settings and profiles.");
        message.TextWrapping(TextWrapping::Wrap);
        root.Content(message);
    }
}
