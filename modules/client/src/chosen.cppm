// osal.client.chosen: what a person chose for a program (opensal §8.7): a name and a handle, and nothing that says where it lies.
export module osal.client.chosen;

import std;
export import osal.client;

export namespace osal::client {

// The most `read` takes, where it is not told another.
inline constexpr std::size_t kMostRead = 256 << 20;

// A file or a directory. It is there for as long as somebody has this.
class Chosen {
public:
    Chosen(std::string name, link::Held held) : name_{std::move(name)}, held_{std::make_shared<link::Held>(std::move(held))} {}
    const std::string& name() const { return name_; }
    bool directory() const;
    // All that a file holds, if that is no more than `most` bytes.
    std::expected<std::string, std::string> read(std::size_t most = kMostRead) const;
    // This, in the place of what it held.
    std::expected<void, std::string> write(std::string_view bytes) const;
    // The files and the directories in a directory, by name; a link is what it leads to. None of them is open yet: there may
    // be more than a program may have open.
    struct Entry { std::string name; bool directory { false }; };
    std::expected<std::vector<Entry>, std::string> entries() const;
    // One of them, by its name.
    std::expected<Chosen, std::string> open(const std::string& name) const;

private:
    std::string                 name_;
    std::shared_ptr<link::Held> held_;
};

// What is asked of a person, and their answers, each put together from the messages it comes in.
class Picks {
public:
    // The number it has; 0 where the provider is gone, or does not do this.
    std::uint64_t ask(Surfaces& to, surface::Pick pick);
    struct Answer { std::uint64_t number { 0 }; std::vector<Chosen> files; };
    std::optional<Answer> hear(const surface::Files& files, std::span<link::Held> handles);

private:
    std::uint64_t                                last_ { surface::kPicked };
    std::map<std::uint64_t, std::vector<Chosen>> asked_;
};

}  // namespace osal::client

module :private;

import openkal.fs;
import openkal.types;

namespace osal::client {
namespace {

std::string words_of(std::string_view what, const std::string& name) { return std::format("{} {}", name, what); }

// What a name of a directory finally refers to. Nothing is opened: a pipe is opened only once somebody writes into it.
int kind_of(kal_dir within, std::string_view name) {
    kal_node_info info{};
    info.self_size = sizeof info;
    return kal_fs_info(within, name.data(), name.size(), 0, 0, &info) == kal_ok ? info.kind : int{kal_node_absent};
}

}  // namespace

bool Chosen::directory() const { return held_->directory() != 0; }

std::expected<std::string, std::string> Chosen::read(std::size_t most) const {
    const kal_file file{held_->file()};
    kal_node_info  info{};
    info.self_size = sizeof info;
    if (!file.h || kal_fs_file_info(file, kal::fs::field::size, &info) != kal_ok) return std::unexpected(words_of("is no file that can be read", name_));
    if (info.size > most) return std::unexpected(words_of(std::format("holds {} bytes, and no more than {} are read", info.size, most), name_));
    std::string out(static_cast<std::size_t>(info.size), '\0');
    for (std::size_t at = 0; at < out.size();) {
        const auto n = kal_fs_read_at(file, out.data() + at, out.size() - at, at);
        if (n < 0) return std::unexpected(words_of("could not be read to its end", name_));
        if (n == 0) out.resize(at);    // it is shorter than it was
        at += static_cast<std::size_t>(n);
    }
    return out;
}

std::expected<void, std::string> Chosen::write(std::string_view bytes) const {
    const kal_file file{held_->file()};
    for (std::size_t at = 0; at < bytes.size();) {
        const auto n = kal_fs_write_at(file, bytes.data() + at, bytes.size() - at, at);
        if (n <= 0) return std::unexpected(words_of("could not be written", name_));
        at += static_cast<std::size_t>(n);
    }
    if (kal_fs_truncate(file, bytes.size()) != kal_ok) return std::unexpected(words_of("could not be given its length", name_));
    return {};
}

std::expected<std::vector<Chosen::Entry>, std::string> Chosen::entries() const {
    if (!directory()) return std::unexpected(words_of("is no directory", name_));
    const kal_dir      dir{held_->directory()};
    kal_uintptr        next{};
    std::vector<Entry> all;
    if (kal_fs_list_begin(dir, &next) != kal_ok) return std::unexpected(words_of("could not be looked into", name_));
    for (;;) {
        std::array<char, 1024> name{};
        kal_uintptr            size{};
        int                    kind{};
        if (kal_fs_list_next(dir, &next, name.data(), name.size(), &size, &kind) != kal_ok) return std::unexpected(words_of("could not be looked into", name_));
        if (size == 0) break;
        if (size > name.size()) continue;
        const std::string_view text{name.data(), static_cast<std::size_t>(size)};
        if (kind != kal_node_file && kind != kal_node_directory) kind = kind_of(dir, text);
        if (kind == kal_node_file || kind == kal_node_directory) all.push_back({std::string(text), kind == kal_node_directory});
    }
    std::ranges::sort(all, {}, &Entry::name);
    return all;
}

std::expected<Chosen, std::string> Chosen::open(const std::string& name) const {
    if (!directory()) return std::unexpected(words_of("is no directory", name_));
    const kal_dir dir{held_->directory()};
    kal_dir       within{};
    kal_file      file{};
    const int     kind = kind_of(dir, name);
    if (kind == kal_node_directory && kal_fs_open_dir(dir, name.data(), name.size(), &within) == kal_ok) return Chosen{name, link::Held{kal_handle{kal::kind::dir, within.h}}};
    if (kind == kal_node_file && kal_fs_open(dir, name.data(), name.size(), kal::fs::open::read.bits, &file) == kal_ok)
        return Chosen{name, link::Held{kal_handle{kal::kind::file, file.h}}};
    return std::unexpected(words_of("could not be opened", name));
}

std::uint64_t Picks::ask(Surfaces& to, surface::Pick pick) {
    const auto place = pick.what == surface::What::directory || pick.what == surface::What::save;
    if (!std::ranges::contains(to.hello().parts, place ? opensal::part::save : opensal::part::pick)) return 0;
    pick.number = ++last_;
    asked_[pick.number];
    if (to.say(pick)) return pick.number;
    asked_.erase(pick.number);
    return 0;
}

std::optional<Picks::Answer> Picks::hear(const surface::Files& files, std::span<link::Held> handles) {
    const auto asked = asked_.find(files.number);
    if (asked == asked_.end()) return std::nullopt;
    for (auto&& [name, held] : std::views::zip(files.names, handles)) asked->second.emplace_back(name, std::move(held));
    if (files.more) return std::nullopt;
    Answer answer{files.number, std::move(asked->second)};
    asked_.erase(asked);
    return answer;
}

}  // namespace osal::client
