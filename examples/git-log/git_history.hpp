#pragma once

#include <memory>
#include <string>
#include <vector>

// A line of the graph inside a row, between two lanes. A lane that only passes
// the row has one line from the top to the bottom.
struct graph_line
{
    enum class part
    {
        whole_row,
        above_commit,
        below_commit
    };

    part where{};
    int from{};
    int to{};
};

struct commit
{
    std::string hash;
    std::vector<std::string> parents;
    std::string author;
    std::string date;
    // Branches and tags that point at the commit.
    std::vector<std::string> refs;
    std::string subject;
    std::string body;

    int lane{};
    std::vector<graph_line> lines;
};

using commit_ptr = std::shared_ptr<const commit>;

struct git_history
{
    std::vector<commit_ptr> commits;
    // Number of lanes next to each other at the widest place.
    int lanes{};
    // Why there are no commits.
    std::string error;
};

// Runs git and waits for it, so call it on a background thread.
git_history read_history(const std::string& repository);

// Turns the output of git into commits and gives them lanes.
git_history parse_history(const std::string& log);
