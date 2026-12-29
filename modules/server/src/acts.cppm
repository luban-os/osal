// osal.acts: what a person pressed, by the number its program shows for what §5 of opensal names.
export module osal.acts;

import std;

export namespace osal {

class Acts {
public:
    // One is given: to this surface, for `what` of a device (a key, a button, a finger). `down`: it is held from now on.
    std::uint64_t given(std::uint32_t surface, std::uint64_t what, bool down, bool pastes, std::uint64_t now) {
        for (auto& a : all_)
            if (a.held && a.what == what) a.held = false;
        std::erase_if(all_, [&](const Act& a) { return !a.held && now - a.when > kLasts; });
        all_.push_back({++last_, now, what, surface, down, pastes});
        return last_;
    }
    // None of those given so far counts any more.
    void end() { all_.clear(); }
    // Whether it is one of a person's that still counts (opensal §5.2).
    bool counts(std::uint64_t act, std::uint64_t now) const {
        const auto* a = at(act);
        return a && (a->held || now - a->when <= kLasts);
    }
    bool pastes(std::uint64_t act) const {
        const auto* a = at(act);
        return a && a->pastes;
    }

private:
    static constexpr std::uint64_t kLasts = 5'000'000'000;
    struct Act {
        std::uint64_t number { 0 }, when { 0 }, what { 0 };
        std::uint32_t surface { 0 };
        bool          held { false }, pastes { false };
    };
    const Act* at(std::uint64_t act) const {
        const auto found = std::ranges::find(all_, act, &Act::number);
        return act == 0 || found == all_.end() ? nullptr : &*found;
    }
    std::vector<Act> all_;
    std::uint64_t    last_ { 0 };
};

}  // namespace osal
