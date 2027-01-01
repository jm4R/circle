#include "git_history.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <string_view>
#include <utility>

namespace {

constexpr char field_end = '\x1f';
constexpr char commit_end = '\x1e';

// Newest first, and no parent before its children.
constexpr std::string_view log_arguments =
    " log --topo-order --max-count=20000 --date=short --branches --remotes "
    "--tags HEAD --pretty=format:%H%x1f%P%x1f%an%x1f%ad%x1f%D%x1f%s%x1f%b%x1e"
    " 2>&1";

#ifdef _WIN32
std::FILE* open_git(const std::string& repository)
{
    // A path cannot contain a quotation mark on Windows.
    const auto command =
        L"git -c log.showSignature=false -C \"" +
        std::filesystem::path{
            std::u8string{repository.begin(), repository.end()}}
            .wstring() +
        L"\"" + std::wstring{log_arguments.begin(), log_arguments.end()};
    return _wpopen(command.c_str(), L"rb");
}

int close_git(std::FILE* output)
{
    return _pclose(output);
}
#else
std::FILE* open_git(const std::string& repository)
{
    std::string quoted = "'";
    for (const char letter : repository)
    {
        quoted += letter == '\'' ? std::string{"'\\''"} : std::string{letter};
    }
    quoted += "'";
    const auto command = "git -c log.showSignature=false -C " + quoted +
                         std::string{log_arguments};
    return popen(command.c_str(), "r");
}

int close_git(std::FILE* output)
{
    return pclose(output);
}
#endif

std::vector<std::string> split(std::string_view text, std::string_view mark)
{
    std::vector<std::string> result;
    while (!text.empty())
    {
        const auto end = text.find(mark);
        result.emplace_back(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{}
                                             : text.substr(end + mark.size());
    }
    return result;
}

std::string trimmed(std::string_view text)
{
    const auto first = text.find_first_not_of(" \r\n");
    if (first == std::string_view::npos)
    {
        return {};
    }
    return std::string{
        text.substr(first, text.find_last_not_of(" \r\n") - first + 1)};
}

// Gives commits lanes from the newest to the oldest. Each lane waits for the
// commit that its last line leads to.
class lane_assigner
{
public:
    void place(commit& value)
    {
        value.lane = lane_waiting_for(value.hash);
        if (value.lane < 0)
        {
            value.lane = free_lane();
        }
        else
        {
            value.lines.push_back(
                {graph_line::part::above_commit, value.lane, value.lane});
        }
        const auto own = static_cast<std::size_t>(value.lane);
        for (std::size_t lane = 0; lane < awaited_.size(); ++lane)
        {
            if (lane != own && !awaited_[lane].empty())
            {
                const int index = static_cast<int>(lane);
                value.lines.push_back(
                    {graph_line::part::whole_row, index, index});
            }
        }
        awaited_[own].clear();
        for (const auto& parent : value.parents)
        {
            int lane = lane_waiting_for(parent);
            if (lane < 0)
            {
                // The first parent goes on in the lane of the commit.
                lane = awaited_[own].empty() ? value.lane : free_lane();
                awaited_[static_cast<std::size_t>(lane)] = parent;
            }
            value.lines.push_back(
                {graph_line::part::below_commit, value.lane, lane});
        }
    }

    int lanes() const { return static_cast<int>(awaited_.size()); }

private:
    int lane_waiting_for(const std::string& hash) const
    {
        const auto found = std::ranges::find(awaited_, hash);
        return found == awaited_.end()
                   ? -1
                   : static_cast<int>(found - awaited_.begin());
    }

    int free_lane()
    {
        if (const int lane = lane_waiting_for({}); lane >= 0)
        {
            return lane;
        }
        awaited_.emplace_back();
        return lanes() - 1;
    }

    // Empty for a free lane.
    std::vector<std::string> awaited_;
};

} // namespace

git_history parse_history(const std::string& log)
{
    git_history result;
    lane_assigner lanes;
    for (const auto& record : split(log, std::string_view{&commit_end, 1}))
    {
        auto fields = split(record, std::string_view{&field_end, 1});
        if (fields.size() < 6)
        {
            continue;
        }
        fields.resize(7);
        auto value = std::make_shared<commit>();
        value->hash = trimmed(fields[0]);
        value->parents = split(fields[1], " ");
        value->author = std::move(fields[2]);
        value->date = std::move(fields[3]);
        value->refs = split(fields[4], ", ");
        value->subject = std::move(fields[5]);
        value->body = trimmed(fields[6]);
        lanes.place(*value);
        result.commits.push_back(std::move(value));
    }
    result.lanes = lanes.lanes();
    return result;
}

git_history read_history(const std::string& repository)
{
    auto* output = open_git(repository);
    if (!output)
    {
        return {{}, 0, "Could not start git."};
    }
    std::string log;
    std::array<char, 1 << 16> buffer;
    while (const auto size =
               std::fread(buffer.data(), 1, buffer.size(), output))
    {
        log.append(buffer.data(), size);
    }
    if (close_git(output) != 0)
    {
        return {{}, 0, trimmed(log)};
    }
    return parse_history(log);
}
