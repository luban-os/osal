// osal.vulkan: a surface that Vulkan draws in. The card writes each picture into memory the provider of the surfaces is given once,
// and from then on it is told where the next one lies: nothing is copied here.
module;
#include <vulkan/vulkan_core.h>
export module osal.vulkan;

import std;
export import luban.mvulkan;
export import osal.client;

export namespace osal::vulkan {

// What `luban::mvulkan::surface_of` takes. Its pictures are shown by the driver's thread, whatever the program does meanwhile. The
// program hears what is said of it as of any other surface, and may ask here how it is.
class Window final : public luban::mvulkan::Window {
public:
    Window(std::shared_ptr<client::Surfaces> of, opensal::surface::Open open);
    Window(std::shared_ptr<client::Surfaces> of, opensal::surface::Pop pop);
    // A surface that is there: `now` answers it as whoever opened it has it by now, everything heard that has come. It shows no
    // more there, and stays until this is gone.
    Window(std::shared_ptr<client::Surfaces> of, std::uint32_t surface, const std::function<const client::Window&()>& now);
    ~Window() override;

    std::uint32_t number() const { return number_; }
    // As it was last said to be; a size of the number 0 while nothing was.
    opensal::surface::State state() const;
    // Why it is no more, once it is.
    std::optional<std::string> gone() const;
    // Waits until it has a size, which a swapchain asks for; false when it does not come.
    bool comes(std::chrono::nanoseconds most) const;
    // How many of its pictures a person could see.
    std::uint64_t shown() const;

    VkExtent2D size() override;
    bool       opaque() override;
    bool       show(const luban::mvulkan::Picture& picture) override;
    void       forget(std::uint64_t memory) override;

private:
    void hear(const opensal::surface::Message& message);
    bool until(std::unique_lock<std::mutex>& held, const std::function<bool()>& is) const;

    std::shared_ptr<client::Surfaces>                         of_;
    std::uint32_t                                             number_;
    mutable std::mutex                                        mutex_;
    mutable std::condition_variable                           changed_;
    std::optional<client::Window>                             window_;
    std::map<std::uint64_t, std::shared_ptr<client::Memory>> memories_;    // by the driver's number
    std::uint64_t                                             when_ { 0 }, shown_ { 0 };    // of the last that was answered; how many were seen
};

}  // namespace osal::vulkan

module :private;

import openkal.types;

namespace osal::vulkan {

namespace surface = opensal::surface;
namespace is = opensal::is;

Window::Window(std::shared_ptr<client::Surfaces> of, surface::Open open) : of_{std::move(of)}, number_{open.surface = of_->number()} {
    const std::lock_guard held{mutex_};
    of_->watch(number_, [this](const surface::Message& m) { hear(m); });
    window_.emplace(of_, std::move(open));
}
Window::Window(std::shared_ptr<client::Surfaces> of, surface::Pop pop) : of_{std::move(of)}, number_{pop.surface = of_->number()} {
    const std::lock_guard held{mutex_};
    of_->watch(number_, [this](const surface::Message& m) { hear(m); });
    window_.emplace(of_, pop);
}
Window::Window(std::shared_ptr<client::Surfaces> of, std::uint32_t surface, const std::function<const client::Window&()>& now) : of_{std::move(of)}, number_{surface} {
    // What is said meanwhile waits until this holds nothing: it is heard after what `now` answers, once more perhaps.
    const std::lock_guard held{mutex_};
    of_->watch(number_, [this](const surface::Message& m) { hear(m); });
    window_.emplace(now(), client::Window::Same{});
}
Window::~Window() { of_->watch(number_, {}); }

void Window::hear(const surface::Message& message) {
    {
        const std::lock_guard held{mutex_};
        window_->hear(message);
        if (const auto* s = std::get_if<surface::Shown>(&message); s && !window_->waits()) when_ = s->when, shown_ += s->when != 0;
    }
    changed_.notify_all();
}

surface::State Window::state() const {
    const std::lock_guard held{mutex_};
    return window_->state();
}
std::optional<std::string> Window::gone() const {
    const std::lock_guard held{mutex_};
    return window_->gone();
}
std::uint64_t Window::shown() const {
    const std::lock_guard held{mutex_};
    return shown_;
}
bool Window::comes(std::chrono::nanoseconds most) const {
    std::unique_lock held{mutex_};
    changed_.wait_for(held, most, [&] { return window_->state().size != 0 || window_->gone(); });
    return window_->state().size != 0 && !window_->gone();
}

VkExtent2D Window::size() {
    const auto s = state();
    return {s.wide, s.high};
}
bool Window::opaque() { return (state().flags & is::bordered) != 0; }

// Waits for it; false when the surface or the provider is gone, or nobody has seen the surface for a second: a program that draws
// goes on then, slowly.
bool Window::until(std::unique_lock<std::mutex>& held, const std::function<bool()>& is) const {
    auto seen = std::chrono::steady_clock::now();
    while (!is()) {
        if (window_->gone() || of_->ended()) return false;
        const auto now = std::chrono::steady_clock::now();
        if (window_->state().flags & opensal::is::seen) seen = now;
        else if (now - seen > std::chrono::seconds{1}) return false;
        changed_.wait_for(held, std::chrono::milliseconds{100});
    }
    return true;
}

bool Window::show(const luban::mvulkan::Picture& picture) {
    std::unique_lock held{mutex_};
    if (!until(held, [&] { return window_->ready(); })) return false;
    if (picture.size.width != window_->state().wide || picture.size.height != window_->state().high) return false;
    auto& memory = memories_[picture.memory];
    if (!memory) {
        openhal::link::Held file{kal_handle{kal::kind::file, picture.file}};
        auto given = client::Memory::give(of_, file, picture.bytes);
        file.release();    // the driver's
        if (!given) return false;
        memory = *std::move(given);
    }
    when_ = 0;
    if (!window_->show(*memory, picture.offset, picture.stride)) return false;
    // One that nobody sees is answered when somebody does, and is what they see then: until that the one before is seen no more.
    const bool answered = until(held, [&] { return !window_->waits(); });
    return answered ? when_ != 0 : !window_->gone() && !of_->ended();
}

void Window::forget(std::uint64_t memory) {
    const std::lock_guard held{mutex_};
    memories_.erase(memory);
}

}  // namespace osal::vulkan
